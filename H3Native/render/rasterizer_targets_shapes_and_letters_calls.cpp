// Setting up the pictures into which is drawn, the shapes that are drawn while a map loads, the letters, the lens of the camera and the
// limits for how much is drawn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

// The bits of a fraction as a whole number, as it lies in memory
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D200, drawing_kind_get_number);
H3_GAME_FUNCTION(8214D2D0, device_set_vertex_declaration);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(8215EC70, geometry_get_index_buffer);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168A58, device_set_slope_scaled_depth_bias);
H3_GAME_FUNCTION(82168B00, device_set_depth_bias);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82170020, render_globals_reset);
H3_GAME_FUNCTION(82170C98, object_set_ambient_light);
H3_GAME_FUNCTION(821711D0, models_set_object);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82174D38, draw_listed_corners);
H3_GAME_FUNCTION(821761E8, light_find_main_direction);
H3_GAME_FUNCTION(82177748, surface_copy_to_memory);
H3_GAME_FUNCTION(82186058, screen_draw_two_steps);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821B9C70, calendar_get_special_day);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82211CF8, latched_value_get_real);
H3_GAME_FUNCTION(822A6DF0, function_kind_is_plain);
H3_GAME_FUNCTION(822A6F68, heap_piece_free);
H3_GAME_FUNCTION(82321420, shared_list_add_8);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8244D958, camera_effects_set_usual);
H3_GAME_FUNCTION(8244DD68, camera_effects_begin);
H3_GAME_FUNCTION(8244DF30, render_game_globals_memory_make);
H3_GAME_FUNCTION(82450168, target_make_texture);
H3_GAME_FUNCTION(824506B0, corner_pack_direction);
H3_GAME_FUNCTION(824542E0, curve_get_value);
H3_GAME_FUNCTION(82454C38, letters_forget_all);
H3_GAME_FUNCTION(82454D98, letters_clear);
H3_GAME_FUNCTION(824555F0, letter_forget);
H3_GAME_FUNCTION(82456368, picture_blur);
H3_GAME_FUNCTION(82457040, corner_lists_empty);
H3_GAME_FUNCTION(82459A50, frame_shaders_choose);
H3_GAME_FUNCTION(82459B48, frame_line_draw);
H3_GAME_FUNCTION(8245A380, corner_description_join);
H3_GAME_FUNCTION(8245EE28, picture_format_to_system);
H3_GAME_FUNCTION(824683C8, device_make_pixel_program);
H3_GAME_FUNCTION(82468450, device_make_corner_program);
H3_GAME_FUNCTION(82468548, device_make_texture);
H3_GAME_FUNCTION(82468660, picture_make_from_pixels);
H3_GAME_FUNCTION(82468750, device_make_surface);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(82589D50, XQueryMemoryProtect);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A34C8, D3DDevice_CreateVertexDeclaration);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A4B28, texture_get_level_description);
H3_GAME_FUNCTION(825A4C60, D3DDevice_CreateSurface);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A8620, Direct3D_CheckDeviceFormat);
H3_GAME_FUNCTION(825AAB00, D3DDevice_CreateCommandBuffer);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kCornersPerShape = 0x82001D00;
    constexpr uint32_t kCornersMore = 0x82001D04;
    constexpr uint32_t kLinearFormats = 0x82024A48;
    constexpr uint32_t kSystemFormats = 0x8204DBC0;  // the graphics chip's number for each kind of picture
    constexpr uint32_t kLetterStores = 0x82730E38;
    constexpr uint32_t kCornerKind = 0x827372E4;
    constexpr uint32_t kLoadingPictures = 0x82738CB8;  // 20 bytes each
    constexpr uint32_t kLoadingPictureHeights = 0x82738CBC;
    constexpr uint32_t kLoadingPictureLow = 0x82738CC9;
    constexpr uint32_t kLoadingPictureHigh = 0x82738CCA;
    constexpr uint32_t kEarlier = 0x8273A1C0;
    constexpr uint32_t kChudObjectCount = 0x827807FA;
    constexpr uint32_t kChudObject = 0x827807FC;
    constexpr uint32_t kLensCurve3 = 0x827C61E8;
    constexpr uint32_t kLensCurve4 = 0x827C6208;
    constexpr uint32_t kLensCurve5 = 0x827C6230;
    constexpr uint32_t kLensCurve6 = 0x827C6258;
    constexpr uint32_t kLensCurve7 = 0x827C6270;
    constexpr uint32_t kLensCurve8 = 0x827C6298;
    constexpr uint32_t kLensCurve9 = 0x827C62C8;
    constexpr uint32_t kScreenTargets = 0x828293EC;  // 172 bytes each
    constexpr uint32_t kLoadingPictureTime = 0x82833FD8;
    constexpr uint32_t kLoadingFullTime = 0x82833FE4;
    constexpr uint32_t kLoadingShare = 0x82833FE8;
    constexpr uint32_t kTargetCount = 0x828C4714;  // how many pictures there are into which is drawn
    constexpr uint32_t kAreSimpleShadersReady = 0x828C482C;
    constexpr uint32_t kLensCurve = 0x8319A4B0;
    constexpr uint32_t kLensCurve2 = 0x8319A4D0;
    constexpr uint32_t kLensFlags = 0x8319A568;

    // The limits for how much is drawn, with the names by which they are asked for. There is a set of 56 bytes for each number of players at
    // one screen; the first set (for 0 players) holds the factors for kinds of objects, which are the same for any number of players
    struct Throttle
    {
        uint32_t name;
        uint32_t place;
        bool isForPlayers;
        bool isWhole;  // a whole number instead of a fraction
    };
    constexpr Throttle kThrottles[] = {
        {0x8204AEF0, 0x82737514, true, false},   // water
        {0x8204AEF8, 0x82737518, true, false},   // decorators: grass and the like
        {0x8203E770, 0x8273751C, true, false},   // effects
        {0x8204AF04, 0x82737520, true, false},   // instances: things that belong to the map
        {0x8204AF10, 0x82737524, true, false},   // object fade: how far away objects vanish
        {0x8204AF1C, 0x82737510, false, false},  // the factors: for characters
        {0x8204AF2C, 0x82737514, false, false},  // vehicles
        {0x8204AF40, 0x82737518, false, false},  // weapons
        {0x8204AF50, 0x8273751C, false, false},  // equipment
        {0x8204AF64, 0x82737528, false, false},  // scenery
        {0x8204AF78, 0x8273752C, false, false},  // machines
        {0x8204AF8C, 0x82737538, false, false},  // crates
        {0x8204AF9C, 0x82737528, true, false},   // object lod: how detailed objects are
        {0x8203E72C, 0x8273752C, true, false},   // decals: holes, stains and other marks
        {0x8204AFA8, 0x82737530, true, true},    // how many lights the processor works out
        {0x8204AFB8, 0x82737538, true, true},    // and the graphics chip
        {0x8204AFC8, 0x82737540, true, true},    // how many shadows there are
        {0x8204AFD8, 0x82737544, true, false},   // and how good they look
    };
}

// Gives back the part of the memory that a saved game keeps for the brightness that scripts give to the picture.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8244DD48, scripted_exposure_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kScriptedExposure + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})

// Sets the present state of how the camera sees the world to the usual settings.
//   In:  r3 state: filled in here, 340 bytes
//        r4 settings
// (name unconfirmed)
H3_REPLACE_INT(8244DD68, camera_effects_begin, {
    const uint32_t state = ctx.r3.u32, settings = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double exposure = Real(settings + 4);
    const double zero = Real(kZero);
    // The brightness begins at the usual value
    StoreFloat(state + 16, zero);
    StoreFloat(state + 12, exposure);
    StoreFloat(state + 20, exposure);
    const uint32_t historyRest = state + 24;
    const uint32_t history = state + 20;
    // The brightness of the last 60 pictures: all the same
    Call(ctx, base, memory_copy_words, historyRest, history, 236u);
    StoreFloat(state + 8, zero);
    // No picture has been drawn yet
    Store32(state, kNone);
    Store32(state + 4, kNone);
    // All other settings are taken over as they are: numbers, then how the bright parts shine
    StoreFloat(state + 268, Real(settings + 36));
    StoreFloat(state + 272, Real(settings + 44));
    StoreFloat(state + 276, Real(settings + 52));
    StoreFloat(state + 280, Real(settings + 68));
    StoreFloat(state + 284, Real(settings + 84));
    Store32(state + 304, Load32(settings + 100));
    Store32(state + 308, Load32(settings + 104));
    Store32(state + 312, Load32(settings + 108));
    Store32(state + 316, Load32(settings + 116));
    Store32(state + 320, Load32(settings + 120));
    Store32(state + 324, Load32(settings + 124));
    Store32(state + 328, Load32(settings + 132));
    Store32(state + 332, Load32(settings + 136));
    Store32(state + 336, Load32(settings + 140));
    StoreFloat(state + 288, Real(settings + 148));
    StoreFloat(state + 296, Real(settings + 180));
    Store16(state + 300, Load16(settings + 194));
    return historyRest;
})

// Sets up what the four views keep about brightness and glow.
H3_REPLACE_INT(8244DE90, render_game_globals_initialize, {
    constexpr uint32_t kTextRenderGameGlobals = 0x82001388, kPlace = 0x827BBA8C;
    GuestFrame frame(ctx, base, 16);
    const uint32_t settings = Call(ctx, base, render_game_globals_memory_make, kPlace, kTextRenderGameGlobals, 0u, 2320u);
    Store32(tls::kRenderGameGlobals + Load32(ctx.r13.u32), settings);
    return settings;
})

// Sets brightness and glow of the four views back to the usual values for a new map.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8244DED8, render_game_globals_initialize_for_new_map, {
    constexpr uint32_t kMostViews = 4, kViewBytes = 580, kState = 228;  // for each view: the settings, then how they are changing
    GuestFrame frame(ctx, base, 32);
    const uint32_t views = TlsSlot(ctx, tls::kRenderGameGlobals);
    for (uint32_t i = 0; i < kMostViews; ++i)
    {
        const uint32_t settings = views + i * kViewBytes;
        Call(ctx, base, camera_effects_set_usual, settings);
        Call(ctx, base, camera_effects_begin, settings + kState, settings);
    }
    return ctx.r3.u32;
})

// Makes the part of the memory that a saved game keeps for the brightness and glow of the four views.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244DF30, render_game_globals_memory_make, {
    constexpr uint32_t kGameStateSetRenderGameGlobals = 0x8244DE80;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDrawBlock, owner, name, secondName, bytes, tls::kRenderGameGlobals, kGameStateSetRenderGameGlobals);
})

// Makes the part of the memory that a saved game keeps for the brightness and glow of the four views, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
// (name unconfirmed)
H3_REPLACE_INT(8244DFD0, render_game_globals_memory_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, render_game_globals_memory_make, part, kind, kPlace, size);
})

// Gives back the part of the memory that a saved game keeps for the brightness and glow of the four views.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(8244DFE8, render_game_globals_memory_clear, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kRenderGameGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, partNumber);
})

// Empties the lists of corners when a map goes away.
H3_REPLACE_INT(8244EB70, corner_lists_empty_for_map, {
    return Call(ctx, base, corner_lists_empty);
})

// Forgets how an object is lit, because it was moved: works it out anew at the next picture.
//   In:  r3 object
// (name unconfirmed)
H3_REPLACE_INT(8244F740, object_light_forget, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Nothing may be changed now: puts it on a list for later
    if (TlsSlot(ctx, tls::kObjectRenderStates) == 0)
    {
        Store32(frame.Address(0), object);
        Store16(frame.Address(4), 1);
        Store16(frame.Address(6), 0);
        return Call(ctx, base, shared_list_add_8, TlsSlot(ctx, tls::kObjectMessages), frame.Address(0));
    }
    // 1228 bytes for each object that is drawn; +2 says that the light in it is valid
    const uint32_t lightEntry = Call(ctx, base, object_get_render_state, object);
    if (lightEntry == kNone)
        return lightEntry;
    Store8(TlsElement(ctx, tls::kObjectRenderStates, lightEntry, 1228) + 2, 0);
    return lightEntry;
})

// Connects the list that says how each object is lit with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8244F7D0, object_lights_connect_memory, {
    constexpr uint32_t kGameStateConnectCachedObjectRenderStates = 0x8244EB80;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kObjectRenderStates, kGameStateConnectCachedObjectRenderStates);
})

// Finds out which of the pictures into which is drawn use the same memory, because only one of them can be used at a time.
//   In:  r3 firstGiven: only given back if there are no pictures
//   Out: r3 = a leftover: the bit of the last picture that shares its memory with another one
// (name unconfirmed)
H3_REPLACE_INT(8244F870, targets_find_overlaps, {
    const uint32_t firstGiven = ctx.r3.u32;
    // A picture {its texture, .., +132 where its memory begins, +136 its last byte, +140 one bit for each other one that uses the same}
    constexpr uint32_t kBegin = 132, kEnd = 136, kShared = 140, kSize = 172;
    const auto Target = [](int32_t i) { return kScreenTargets + uint32_t(i) * kSize; };
    const auto NoteShared = [](uint32_t target, int32_t other) {
        const uint32_t word = target + kShared + uint32_t(other / 32) * 4, bit = ShiftBit(uint32_t(other) & 31);
        Store32(word, Load32(word) | bit);
        return bit;
    };
    GuestFrame frame(ctx, base, 128);
    uint32_t answer = firstGiven;
    for (int32_t i = 0; i < int32_t(Load32(kTargetCount)); ++i)
    {
        const uint32_t target = Target(i), texture = Load32(target);
        Store32(target + kBegin, 0);
        Store32(target + kEnd, 0);
        SetToZero(target + kShared, 28);
        answer = texture;
        if (texture == 0)
            continue;
        // Where does its memory begin and end? {bytes in each row, +4 the memory}, {.., +28 how many rows}
        const uint32_t opened = frame.Address(0), level = frame.Address(16);
        Call(ctx, base, texture_get_level_description, texture, 0u, level);
        Call(ctx, base, picture_open_for_writing, Load32(target), 0u, opened, 0u, 0u);
        answer = Call(ctx, base, texture_unlock_memory, Load32(target));
        const uint32_t memory = Load32(opened + 4);
        Store32(target + kBegin, memory);
        Store32(target + kEnd, Load32(level + 28) * Load32(opened) + memory - 1);
        // Compare it with all before it, and note each pair at both
        for (int32_t k = 0; k < i; ++k)
        {
            const uint32_t other = Target(k);
            if (Load32(other + kEnd) < Load32(target + kBegin) || Load32(other + kBegin) > Load32(target + kEnd))
                continue;
            NoteShared(target, k);
            answer = NoteShared(other, i);
        }
    }
    return answer;
})

// Makes for a picture into which is drawn what is needed to use it as a texture.
//   In:  r3 target
//        r4 description: +4 width, +8 height, +12 the kind of picture, +24, +28 and +32 the same for the surface, +36 whether its
//          brightness is linear
// (name unconfirmed)
H3_REPLACE_INT(82450168, target_make_texture, {
    const uint32_t target = ctx.r3.u32, description = ctx.r4.u32;
    constexpr uint32_t kIsLinear = 0x7E00, kIsAddress = 0xFFFFF000;  // bits of the kind of a picture; an address without the bits behind it
    constexpr uint32_t kNeedsSecond = 0x1A2201BF, kHighPrecision = 0x28280136, kSecondOfThose = 0x1A2001B6;  // kinds of pictures and surfaces
    GuestFrame frame(ctx, base, 80);
    const auto KindAt = [&](uint32_t at) { return Load32(description + at) | (Load8(description + 36) != 0 ? kIsLinear : 0); };
    // How the graphics chip shall read it as a texture: 52 bytes
    const uint32_t texture = Load32(target + 4), described = target + 8;
    uint32_t last = described;
    if (texture != 0 && (Load32(texture + 32) & kIsAddress) != 0)
    {
        Store32(frame.Address(28), 0);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), described);
        last = Call(ctx, base, texture_describe_flat, Load32(description + 4), Load32(description + 8), 1u, 1u, KindAt(12), 0u, 0u, 0u);
        // It lies where the texture lies; only the address is taken over
        const uint32_t from = Load32(target + 4), word = Load32(target + 36);
        Store32(target + 40, (Load32(from + 32) & kIsAddress) | (Load32(target + 40) & ~kIsAddress));
        Store32(target + 36, (word & 0xFFFFFCFF) | (word << 6 & 0x300));
        Store32(target + 56, (Load32(from + 48) & kIsAddress) | (Load32(target + 56) & ~kIsAddress));
    }
    else
        Call(ctx, base, memory_fill, described, 0u, 52u);
    // Only one kind of surface needs a second one, which lies in the same place; all others are read through themselves
    const uint32_t surface = Load32(target);
    if (surface == 0 || KindAt(32) != kNeedsSecond)
    {
        Store32(target + 60, surface);
        return last;
    }
    const uint32_t place = frame.Address(32);
    Copy(place, description + 60, 8);
    Store32(place + 8, 0);
    return Call(ctx, base, device_make_surface, Load32(description + 24), Load32(description + 28),
        Load32(description + 12) == kHighPrecision ? kSecondOfThose : kNeedsSecond, Load32(description + 48), 0u, 0u, target + 60, place);
})

// Makes a picture into which is drawn: its texture, and its surface in the fast memory of the graphics chip.
//   In:  r3 target: filled in here: {the surface, +4 the texture, .., +60, +64 the description, +132 its number}
//        r4 description: {(byte) 1 if the game itself says where in the fast memory it lies, +4 width, +8 height, +12 the kind of picture,
//          +16 (byte) 1 if its brightness is linear, +20 a setting for negative numbers, +24 to +36 the same for the surface, +40 .., .., +48
//          how many samples for each point, +52 whose memory it shares, +56 where in there, +60, +64 where in the fast memory}
//   Out: r3 = 0 or a number of an error
H3_REPLACE_INT(824502D0, target_make, {
    const uint32_t target = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLinearKind = 0x7E00, kSharesMemory = 3, kTargetSize = 80, kNoMemory = 0x8007000E;
    Store32(target, 0);
    Store32(target + 4, 0);
    Store32(target + 60, 0);
    Store32(target + 132, Load32(kTargetCount));
    Call(ctx, base, memory_copy, target + 64, description, 68u);
    const uint32_t made = frame.Address(16), place = frame.Address(24);
    const auto IsError = [](uint32_t answer) { return int32_t(answer) < 0; };
    uint32_t error = 0;

    // The texture
    if (int32_t(Load32(description + 4)) > 0 && int32_t(Load32(description + 8)) > 0)
    {
        // For linear brightness the chip has another number for the same kind
        uint32_t pictureKind = Load32(description + 12);
        if (Load8(description + 16) != 0)
            pictureKind = Load32(kLinearFormats + (pictureKind & 63) * 4) | (pictureKind & ~63u) | kLinearKind;
        // Does it share the memory of another one? (The last two arguments go on the stack)
        uint32_t sharedMemory = 0, sharedMode = 0;
        if (const uint32_t other = Load32(description + 52); other != 0)
        {
            sharedMemory = (Load32(Load32(Load32(kDrawTargetSurfaces + other * kTargetSize) + 4) + 32) & ~0xFFFu) + Load32(description + 56);
            sharedMode = kSharesMemory;
        }
        Store32(frame.Address(12), sharedMode);
        Store32(frame.Address(4), sharedMemory);
        Store32(made, 0);
        error = Call(ctx, base, device_make_texture, Load32(description + 4), Load32(description + 8), 1u, 1u, pictureKind, 0u, made);
        if (IsError(error))
        {
            Store32(target + 4, 0);
            return error;
        }
        // Put the setting for negative numbers into the description of the texture
        const uint32_t texture = Load32(made);
        Store32(texture + 40, (Load32(texture + 40) & 0xFFF81FFF) | ((Load32(description + 20) << 13) & 0x7E000));
        Store32(target + 4, texture);
    }

    // The surface
    const uint32_t width = Load32(description + 24), height = Load32(description + 28);
    if (int32_t(width) > 0 && int32_t(height) > 0)
    {
        const uint32_t surfaceKind = Load32(description + 32) | (Load8(description + 36) != 0 ? kLinearKind : 0);
        const uint32_t samples = Load32(description + 48);
        // {where in the fast memory, +4, +8}
        Copy(place, description + 60, 8);
        Store32(place + 8, Load32(description + 40));
        uint32_t surface = 0, surfaceError = 0;
        if (Load8(description) == 0)
        {
            // The usual way: the graphics library looks for a place
            Store32(made, 0);
            surfaceError = Call(ctx, base, device_make_surface, width, height, surfaceKind, samples, 0u, 0u, made, place);
            Store32(target, IsError(surfaceError) ? 0 : Load32(made));
        }
        else
        {
            // The game itself says where it lies
            if (Load32(kGraphicsDeviceMade) != 0)
            {
                surface = Call(ctx, base, D3DDevice_CreateSurface, width, height, surfaceKind, samples, place);
                surfaceError = surface == 0 ? kNoMemory : 0;
            }
            Store32(target, surface);
            if (IsError(surfaceError))
                return surfaceError | error;
        }
        error |= surfaceError;
    }
    // At last what is needed to use it as a texture
    Call(ctx, base, target_make_texture, target, description);
    return error;
})

// Lets the graphics chip draw into the picture for the whole screen.
H3_REPLACE_INT(82450558, target_choose_whole_screen, {
    GuestFrame frame(ctx, base, 16);
    Store32(kColorTargets, 1);
    const uint32_t entry = Call(ctx, base, drawing_table_find_entry, kDrawTargetTable, 1u);
    const uint32_t surface = Load32(entry + 60);
    if (surface == 0)
        return entry;
    return Call(ctx, base, device_set_render_target_entrance, Load32(kGraphicsDevice), 0u, surface);
})

// Packs a place on a grid and the direction of an axis into two words, for the graphics chip.
//   In:  r3 corner: filled in here, 8 bytes {one byte each: 1 or 0, z, y, x, then the same for the direction}
//        r4 x, r5 y, r6 z: the place
//        r7 axis: which direction: 0, 1, 2, or 3 = from the origin to the place
//        r8 isFirst, r9 isSecond: (bytes) the first byte of each word
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824506B0, corner_pack_direction, {
    const uint32_t corner = ctx.r3.u32, x = ctx.r4.u32, y = ctx.r5.u32, z = ctx.r6.u32, axis = ctx.r7.u32, isFirst = ctx.r8.u32,
        isSecond = ctx.r9.u32;
    constexpr uint32_t kNoAxis = 3;
    // Four numbers of one byte each in one word, the first one at the top
    const auto Pack = [](uint32_t isSet, uint32_t bytes0, uint32_t bytes1, uint32_t bytes2) {
        return (True(isSet) ? 1u << 24 : 0) | (bytes2 & 0xFF) << 16 | (bytes1 & 0xFF) << 8 | (bytes0 & 0xFF);
    };
    // The first word is the place
    Store32(corner, Pack(isFirst, x, y, z));
    // The second one is the direction: 1 for the axis that it goes along, or the place itself
    if (axis >= kNoAxis)
        Store32(corner + 4, Pack(isSecond, x, y, z));
    else
        Store32(corner + 4, Pack(isSecond, axis == 0 ? 1 : 0, axis == 1 ? 1 : 0, axis == 2 ? 1 : 0));
    return corner;
})

// Unpacks a picture for the loading screen: each byte says how many dots of the same brightness follow.
//   In:  r3 dots: a picture of 256 * 122 dots, one byte each; the unpacked one is written into it
//        r4 packed: {how wide, .., +8 how many bytes, +12 the bytes, +16 (byte) how many bits of a byte are the number of dots, +17 and +18
//          (bytes) where in the large picture it begins}
H3_REPLACE_INT(82450768, loading_picture_unpack, {
    const uint32_t dots = ctx.r3.u32, packed = ctx.r4.u32;
    constexpr uint32_t kWidth = 256, kHeight = 122;
    uint32_t row = 0, column = 0;
    const uint32_t byteCount = Load32(packed + 8);
    for (uint32_t i = 0; int32_t(i) < int32_t(byteCount); ++i)
    {
        // The upper bits say how many dots (less 1), the lower ones how bright they are
        const uint32_t countBits = Load8(packed + 16), value = Load8(Load32(packed + 12) + i), brightnessBits = 8 - countBits;
        const uint32_t count = ((ShiftRight(value, brightnessBits & 0xFF) & (ShiftBit(countBits) - 1)) + 1) & 0xFF;
        const uint32_t brightness = ShiftLeft(value & (ShiftBit(brightnessBits) - 1), countBits);
        // Set them. What lies outside of the large picture is left out
        for (uint32_t dot = 0; dot < count; ++dot, ++column)
        {
            const uint32_t x = Load8(packed + 17) + column, y = Load8(packed + 18) + row;
            if (x < kWidth && y < kHeight)
                Store8(dots + y * kWidth + x, brightness);
        }
        // The row is full: go on with the next one
        if (column == Load32(packed))
        {
            ++row;
            column = 0;
        }
    }
    return ctx.r3.u32;
})

// Makes the texture for one of the pictures of the loading screen.
//   In:  r3 memory
//        r4 which
//        r5 textureAt: goes here
// (name unconfirmed)
H3_REPLACE_INT(82450858, loading_picture_make_texture, {
    const uint32_t memory = ctx.r3.u32, which = ctx.r4.u32, textureAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(12), 1);
    const uint32_t entryOffset = which * 20;
    const uint32_t width = Load32(kLoadingPictures + entryOffset);
    const uint32_t height = Load32(kLoadingPictureHeights + entryOffset);
    // The place of the picture, in two bytes
    Store32(frame.Address(4), std::rotl(uint32_t(Load8(kLoadingPictureHigh + entryOffset)),
        8) + uint32_t(Load8(kLoadingPictureLow + entryOffset)) + memory);
    return Call(ctx, base, device_make_texture, width, height, 1u, 0u, 0x4900002u, 2u, textureAt);
})

// Tells whether the loading screen may end: three seconds after its ring is full, or if it wasn't drawn for five.
//   Out: r3 = 1 if it may
// (name unconfirmed)
H3_REPLACE_INT(82450AC8, loading_picture_may_end, {
    constexpr uint32_t k3 = 0x820242D4, k0_9 = 0x820265BC, k0_001 = 0x8203AA78;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t time = Call(ctx, base, system_milliseconds);
    if ((time - Load32(kLoadingPictureTime)) > 5000 || Load8(kLoadingPicture) == 0)
        return 1;
    // Is the ring nearly full?
    if (Real(kLoadingShare) < Real(k0_9))
        return 0;
    const uint32_t fullTime = Load32(kLoadingFullTime);
    if (fullTime != kNone)
        return !(Single(Single(double(time - fullTime)) * Real(k0_001)) > Real(k3)) ? 0 : 1;
    Store32(kLoadingFullTime, time);
    Store8(kMenuFadeIsOn, 1);
    return 0;
})

// Writes the lines of the ring on the loading screen, as a list of the corners between which they go: 31 pieces with 40 corners each.
//   In:  r4 corners: filled in here
// (name unconfirmed)
H3_REPLACE_INT(82452DD8, loading_ring_fill_lines, {
    constexpr uint32_t kBright = 140, kDark = 100, kEnd = 214, kLinesOfPiece = 40;
    // A corner: which ring (counted from the first one of the piece), and which point of it
    struct Corner
    {
        uint8_t ring, point;
    };
    // The way that the lines take through a piece, always from one corner to the next. The first 16 corners are bright, the others dark
    static constexpr Corner kWay[kLinesOfPiece] = {{2, 0}, {4, 1}, {4, 1}, {4, 5}, {4, 5}, {6, 6}, {6, 2}, {2, 4}, {6, 0}, {6, 2}, {6, 2}, {8, 3},
        {2, 4}, {2, 6}, {0, 3}, {2, 4}, {0, 1}, {0, 5}, {2, 0}, {0, 1}, {2, 6}, {0, 5}, {2, 6}, {4, 5}, {2, 2}, {0, 3}, {2, 2}, {2, 0}, {2, 2},
        {6, 4}, {6, 4}, {6, 6}, {6, 4}, {8, 3}, {6, 6}, {8, 5}, {6, 0}, {8, 1}, {6, 0}, {4, 1}};
    uint32_t to = ctx.r4.u32;
    // An entry is {the ring in the high byte and the point in the low one, the brightness}
    const auto Add = [&](uint32_t ring, uint32_t point, uint32_t brightness) {
        Store32(to, ring << 8 | point);
        Store32(to + 4, brightness);
        to = to + 8;
    };
    for (uint32_t piece = 0; piece < 31; ++piece)
    {
        for (uint32_t index = 0; index < kLinesOfPiece; ++index)
            Add(piece * 8 + kWay[index].ring, kWay[index].point, index < 16 ? kBright : kDark);
    }
    // The two last corners close the ring
    Add(248, 1, kEnd);
    Add(248, 5, kEnd);
    return 0xF801;  // (only a leftover, nobody uses it)
})

// Writes the round lines of the ring on the loading screen: 64 steps with six lines each.
//   In:  r4 corners: filled in here, 8 bytes each {which step, and in the upper bits how far from the middle, +4 which line}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82453060, loading_ring_fill_strips, {
    const uint32_t corners = ctx.r4.u32;
    constexpr uint32_t kSteps = 64, kLines = 6, kLineBytes = 16;
    constexpr uint32_t kFar[kLines] = { 0, 0x2000, 0x30200, 0x31E00, 0x40500, 0x41B00 };
    for (uint32_t step = 0; step < kSteps; ++step)
        for (uint32_t line = 0; line < kLines; ++line)
        {
            // A piece of the line goes from this step to the next one
            const uint32_t piece = corners + (step * kLines + line) * kLineBytes;
            Store32(piece, kFar[line] + step);
            Store32(piece + 4, line);
            Store32(piece + 8, kFar[line] + step + 1);
            Store32(piece + 12, line);
        }
    return kSteps;
})

// Writes the corners of the blocks that the ring on the loading screen consists of. The ring is a grid of 64 steps around, 32 in depth and
// 4 in height; for each plane of the grid that lies across one of the three directions there is a face with four corners.
//   In:  r4 corners: filled in here, 8 bytes each
H3_REPLACE_INT(82453178, loading_ring_fill_faces, {
    const uint32_t corners = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kSteps = 64, kDepth = 32, kHeight = 4, kCornerSize = 8;
    enum : uint32_t { kAround = 0, kThrough = 1, kUp = 2 };  // the direction that a face looks to
    uint32_t corner = corners;
    // Writes one corner: its place in the grid. The first and the last plane have nothing before or behind them
    const auto Add = [&](uint32_t step, uint32_t depth, uint32_t height, uint32_t direction, uint32_t plane, uint32_t lastPlane) {
        Call(ctx, base, corner_pack_direction, corner, step, depth, height, direction, plane != lastPlane ? 1u : 0u, plane != 0 ? 1u : 0u);
        corner += kCornerSize;
    };
    for (uint32_t height = 0; height <= kHeight; ++height)
        for (uint32_t step = 0; step < kSteps; ++step)
        {
            Add(step, 0, height, kUp, height, kHeight);
            Add(step + 1, 0, height, kUp, height, kHeight);
            Add(step + 1, kDepth, height, kUp, height, kHeight);
            Add(step, kDepth, height, kUp, height, kHeight);
        }
    for (uint32_t step = 0; step <= kSteps; ++step)
    {
        Add(step, 0, 0, kAround, step, kSteps);
        Add(step, kDepth, 0, kAround, step, kSteps);
        Add(step, kDepth, kHeight, kAround, step, kSteps);
        Add(step, 0, kHeight, kAround, step, kSteps);
    }
    for (uint32_t depth = 0; depth <= kDepth; ++depth)
        for (uint32_t step = 0; step < kSteps; ++step)
        {
            Add(step, depth, 0, kThrough, depth, kDepth);
            Add(step + 1, depth, 0, kThrough, depth, kDepth);
            Add(step + 1, depth, kHeight, kThrough, depth, kDepth);
            Add(step, depth, kHeight, kThrough, depth, kDepth);
        }
    return ctx.r3.u32;
})

// Reads a value from a curve that is given by some points.
//   In:  r3 curve: the points {when, +4 the value}, 8 bytes each. The last one must lie behind every time that is asked for
//        f1: when
//   Out: f1 = the value
// (name unconfirmed)
H3_REPLACE_DOUBLE(824542E0, curve_get_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t curve = ctx.r3.u32;
    // Nothing is known before 0
    const double time = ctx.f1.f64 < Real(kZero) ? Real(kZero) : ctx.f1.f64;
    // Between which two points?
    uint32_t after = curve + 8;
    while (Real(after) < time)
        after += 8;
    const uint32_t before = after - 8;
    // A straight line between the two
    const double part = Single(Single(time - Real(before)) / Single(Real(after) - Real(before)));
    return Single(part * Single(Real(after + 4) - Real(before + 4)) + Real(before + 4));
})

// Sets up the curves that say how the colors behave with the size of the picture that the camera takes.
//   In:  r3 curves: the addresses of nine curves go here
// (name unconfirmed)
H3_REPLACE_INT(82454350, lens_curves_initialize, {
    constexpr uint32_t kPi = 0x82024F00, k1000 = 0x820336F0, k3141_5925 = 0x820585F8, k2443_461 = 0x820585FC, k2_7925267 = 0x82058600,
        k1_4835298 = 0x82058604, k0_34906584 = 0x82058608, kSmallCurve0 = 0x8319A4B4, kSmallCurve1 = 0x8319A4B8, kSmallCurve2 = 0x8319A4BC,
            kSmallCurve3 = 0x8319A4C0,
        kSmallCurve4 = 0x8319A4C4, kSmallCurve5 = 0x8319A4C8, kSmallCurve6 = 0x8319A4CC, kStraightCurve0 = 0x8319A4D4, kStraightCurve1 = 0x8319A4D8,
        kStraightCurve2 = 0x8319A4DC, kStraightCurve3 = 0x8319A4E0, kStraightCurve4 = 0x8319A4E4;
    const uint32_t curves = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t flags = Load32(kLensFlags);
    const double thousand = Real(k1000);
    const double wholeOne = Real(kOne);
    uint32_t flagsNow = flags;
    // Two of them are filled in here, only the first time
    if ((flags & 1) == 0)
    {
        // The one curve: seven numbers, then the note that it is ready (1)
        StoreFloat(kSmallCurve0, Real(k0_34906584));
        Store32(kLensFlags, flags | 1);
        StoreFloat(kSmallCurve1, Real(kHalf));
        StoreFloat(kSmallCurve2, Real(k1_4835298));
        StoreFloat(kSmallCurve3, wholeOne);
        StoreFloat(kSmallCurve4, Real(k2_7925267));
        StoreFloat(kSmallCurve5, thousand);
        StoreFloat(kSmallCurve6, Real(k2443_461));
        flagsNow = flags | 1;
    }
    if ((flagsNow & 2) == 0)
    {
        // The other one in the same way (2)
        StoreFloat(kStraightCurve0, Real(kZero));
        const double pi = Real(kPi);
        StoreFloat(kStraightCurve1, wholeOne);
        StoreFloat(kStraightCurve2, pi);
        Store32(kLensFlags, flagsNow | 2);
        StoreFloat(kStraightCurve3, thousand);
        StoreFloat(kStraightCurve4, Real(k3141_5925));
    }
    // The nine curves in the order in which lens_make_frame needs them: the first three give the place, the next three the angles
    Store32(curves, kLensCurve);
    Store32(curves + 12, kLensCurve2);
    Store32(curves + 4, kLensCurve3);
    Store32(curves + 8, kLensCurve4);
    Store32(curves + 16, kLensCurve5);
    Store32(curves + 20, kLensCurve6);
    Store32(curves + 24, kLensCurve7);
    Store32(curves + 28, kLensCurve8);
    Store32(curves + 32, kLensCurve9);
    return ctx.r3.u32;
})

// Tells whether the picture is changed today, because it is a special day and the settings want that.
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(82454470, is_special_day_picture, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t specialDay = Call(ctx, base, calendar_get_special_day);
    // Only this day
    if (specialDay == 9)
    {
        Call(ctx, base, latched_value_get_real, kLeftStickPress);
        const double first = ctx.f1.f64;
        const double zero = Real(kZero);
        if (first > zero)
        {
            Call(ctx, base, latched_value_get_real, kRightStickPress);
            const double second = ctx.f1.f64;
            if (second > zero)
                return 1;
        }
    }
    return 0;
})

// Works out what a camera that moves on curves sees: where the four corners of its picture lie in the world, at the distance 1 in front
// of it. The camera and the point it looks at both go around the middle of the world. For each, three curves say how: the angle, the
// distance from the middle, and the height.
//   In:  r3 curves: the addresses of the curves: three for the camera, three for the point; the rest isn't used here
//        r4 corner1, r5 corner2, r6 corner3, r7 corner4: filled in here
// (name unconfirmed)
H3_REPLACE_INT(824544F0, lens_make_frame, {
    constexpr uint32_t k0_1 = 0x82022DBC, kNormalScreen = 0x82025888, kWideScreen = 0x8202588C, kHalfAngle = 0x820588E0;
    const uint32_t curves = ctx.r3.u32, corner1 = ctx.r4.u32, corner2 = ctx.r5.u32, corner3 = ctx.r6.u32, corner4 = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const double earlier = Real(kEarlier), later = Real(k0_1), half = Real(kHalf), zero = Real(kZero);

    // The mean of a curve a little before the beginning (-0.1) and a little after it (0.1)
    const auto meanOf = [&](uint32_t which)
    {
        const uint32_t curve = Load32(curves + which * 4);
        ctx.f1.f64 = earlier;
        Call(ctx, base, curve_get_value, curve);
        const double before = ctx.f1.f64;
        ctx.f1.f64 = later;
        Call(ctx, base, curve_get_value, curve);
        return Single(Single(before + ctx.f1.f64) * half);
    };
    const auto sine = [&](double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    const auto cosine = [&](double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };

    // The camera: x and z from the angle and the distance, y is the height
    const double angle = meanOf(0), distance = meanOf(1), height = meanOf(2);
    const double eyeZ = Single(sine(angle) * distance);
    const double eyeX = Single(cosine(angle) * distance);
    // The point it looks at, in the same way
    const double pointAngle = meanOf(3), pointDistance = meanOf(4), pointHeight = meanOf(5);
    const double pointZ = Single(sine(pointAngle) * pointDistance);
    const double pointX = Single(cosine(pointAngle) * pointDistance);

    // The direction in which it looks, with the length 1
    const uint32_t direction = frame.Address(0);
    StoreFloat(direction, Single(pointX - eyeX));
    StoreFloat(direction + 4, Single(pointHeight - height));
    StoreFloat(direction + 8, Single(pointZ - eyeZ));
    Call(ctx, base, vector3d_normalize, direction);
    const double lookX = Real(direction), lookY = Real(direction + 4), lookZ = Real(direction + 8);

    // The direction to the side: at right angles to it and to the direction up (0, 1, 0)
    StoreFloat(direction, Single(Single(lookY * zero) - lookZ));
    StoreFloat(direction + 4, Single(lookZ * zero - Single(lookX * zero)));
    StoreFloat(direction + 8, Single(lookX - Single(lookY * zero)));
    Call(ctx, base, vector3d_normalize, direction);
    const double sideX = Real(direction), sideY = Real(direction + 4), sideZ = Real(direction + 8);

    // The picture covers 60 degrees from the lowest to the highest line: the tangent of half of that is half its height. How much wider
    // it is depends on the screen: 16:9 or 4:3
    ctx.f1.f64 = std::bit_cast<double>(Load64(kHalfAngle));
    Call(ctx, base, game_tan);
    const double halfHeight = Single(ctx.f1.f64);
    const uint32_t videoMode = Call(ctx, base, video_mode_get);
    const double halfWidth = Single(Real(Load32(videoMode + 12) != 0 ? kWideScreen : kNormalScreen) * halfHeight);

    // Works out one of the three numbers of all four corners: from the camera a step of 1 in the direction in which it looks, then up or
    // down by half the height, then to the side by half the width
    const auto storeCorners = [&](uint32_t offset, double eye, double look, double side, double up)
    {
        const double middle = Single(look + eye);
        const double low = Single(up * -halfHeight + middle);
        const double high = Single(up * halfHeight + middle);
        const double left = Single(side * -halfWidth);
        StoreFloat(corner1 + offset, Single(side * halfWidth + low));
        StoreFloat(corner2 + offset, Single(left + low));
        StoreFloat(corner3 + offset, Single(left + high));
        StoreFloat(corner4 + offset, Single(side * halfWidth + high));
    };
    // The direction up in the picture is at right angles to the other two
    storeCorners(0, eyeX, lookX, sideX, Single(sideY * lookZ - Single(sideZ * lookY)));
    storeCorners(4, height, lookY, sideY, Single(sideZ * lookX - Single(lookZ * sideX)));
    storeCorners(8, eyeZ, lookZ, sideZ, Single(lookY * sideX - Single(sideY * lookX)));
    return videoMode;
})

// Forgets all letters that were drawn into the store of letters.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82454C38, letters_forget_all, {
    constexpr uint32_t kLockHolderFunctions = 0x820010B0, kLettersEnd = 0x827BE700, kLetterBytes = 20;
    GuestFrame frame(ctx, base, 48);
    // No other thread may draw letters meanwhile
    const uint32_t lock = frame.Address(0);
    Call(ctx, base, font_lock_holder_create, lock);
    if (Load8(kLetterStore) != 0)
        for (uint32_t letter = 0; letter < (kLettersEnd - kLetters) / kLetterBytes; ++letter)
            if (Load32(kLetters + letter * kLetterBytes) != kNone)
                Call(ctx, base, letter_forget, lock, letter);
    Call(ctx, base, letters_clear);
    // Give the lock back
    Store32(lock, kLockHolderFunctions);
    return Call(ctx, base, font_lock_release, lock + 4);
})

// Gives the stores of letters and their textures back, when the game ends.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82454CB8, letters_dispose, {
    GuestFrame frame(ctx, base, 48);
    // A store's picture is only forgotten
    const auto ForgetPicture = [](uint32_t pictureAt) {
        if (const uint32_t picture = Load32(pictureAt); picture != 0 && picture != kNone)
            Store32(pictureAt, kNone);
    };
    // The store that all texts use {(byte) in use, .., +24 its memory, +28 its picture}
    if (Load8(kLetterStore) != 0)
    {
        Call(ctx, base, letters_forget_all);
        Call(ctx, base, heap_piece_free, Load32(kLetterMemory));
        Store8(kLetterStore, 0);
        ForgetPicture(kLetterPicture);
    }
    // Two more stores {(byte) in use, .., +36 its memory, +40 its picture}
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t store = Load32(kLetterStores + i * 4);
        if (Load8(store) == 0)
            continue;
        Call(ctx, base, heap_piece_free, Load32(store + 36));
        ForgetPicture(store + 40);
        Store32(store + 36, 0);
        Store8(store, 0);
    }
    return ctx.r3.u32;
})

// Empties the store of letters.
// (name unconfirmed)
H3_REPLACE_INT(82454D98, letters_clear, {
    constexpr uint32_t kNextLetter = 0x827BBAE0, kLetterX = 0x827BBAE4, kLetterY = 0x827BBAE8, kLineHeight = 0x827BBAEC;
    GuestFrame frame(ctx, base, 32);
    uint32_t letterEntry = kLetterBefore;
    // One letter after the other
    do
    {
        // 20 bytes for each: +0 the letter, +4 where, +8 its size, +12 the one before and +14 the one after in its list
        Store32(letterEntry - 12, 0);
        Store32(letterEntry - 8, 0);
        Store32(letterEntry - 4, 0);
        Store32(letterEntry, 0);
        Store32(letterEntry + 4, 0);
        Store32(letterEntry - 12, kNone);
        Store32(letterEntry - 8, kNone);
        Store16(letterEntry, kNone);
        Store16(letterEntry + 2, kNone);
        letterEntry = letterEntry + 20;
    } while (letterEntry < 0x827BE70Cu);
    // 512 lists, all empty
    Call(ctx, base, memory_fill, kLetterTable, kNone, 1024u);
    Store32(kOldestLetter, 0);
    Store32(kNextLetter, 0);
    // The next letter goes to the upper left corner of the picture
    Store32(kLetterX, 1);
    Store32(kLetterY, 1);
    Store32(kLineHeight, 0);
    return kLetterTable;
})

// Takes a letter out of the store, so that its place can be used again.
//   In:  r3 drawer: who draws the letters
//        r4 which: which place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824555F0, letter_forget, {
    const uint32_t drawer = ctx.r3.u32, which = ctx.r4.u32;
    constexpr uint32_t kWaitFor = 4, kLetterBytes = 20, kGroups = 512;  // (the first one: a function of the drawer)
    GuestFrame frame(ctx, base, 32);
    const auto Of = [](uint32_t table, uint32_t letter) { return table + letter * kLetterBytes; };
    // Wait until it isn't needed for the present picture
    uint32_t last = drawer;
    if (Load8(kUsesEmergencyFont) == 0)
        last = CallMethod(ctx, base, drawer, kWaitFor, Load32(Of(kLetterPlaces, which)), kNone);
    // Each letter belongs to a group, and knows the one before and the one after it there. Join these two
    const uint32_t before = SignedShort(Of(kLetterBefore, which)), letter = Load32(Of(kLetters, which));
    const uint32_t group = ((letter >> 16) + letter * 59) % kGroups;
    Store16(before == kNone ? kLetterTable + group * 2 : Of(kLetterAfter, before), Load16(Of(kLetterAfter, which)));
    if (const uint32_t after = SignedShort(Of(kLetterAfter, which)); after != kNone)
        Store16(Of(kLetterBefore, after), Load16(Of(kLetterBefore, which)));
    // The place is free now
    Store16(Of(kLetterBefore, which), kNone);
    Store16(Of(kLetterAfter, which), kNone);
    Store32(Of(kLetters, which), kNone);
    Store32(Of(kLetterPlaces, which), kNone);
    Store32(Of(kLetterSizes, which), 0);
    return last;
})

// Draws all letters of a text.
//   In:  r3 drawer
//        r4 text
//        r5 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824556F0, text_drawer_draw_all, {
    const uint32_t drawer = ctx.r3.u32, text = ctx.r4.u32, third = ctx.r5.u32;
    return Call(ctx, base, text_draw_all, drawer, text, third);
})

// Makes the picture unsharp by a certain amount in both directions, in as many steps as it takes.
//   In:  f1 amountX, f2 amountY: how much
H3_REPLACE_INT(82456548, picture_blur_by, {
    const double amountY = ctx.f2.f64;
    const double amountX = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kPicture = 50, kLargestStep = 0x82022C0C;  // 2.5
    // The strength of several steps adds up as squares
    const double wantedX = Single(amountX * amountX), wantedY = Single(amountY * amountY), step = Real(kLargestStep);
    double doneX = Real(kZero), doneY = doneX;
    // After each step, the result is the picture that the next one begins with
    const auto UseResult = [&] { Call(ctx, base, surface_copy_to_memory, kPicture, 0u, 0u, 0u, 0u); };
    // Large steps, as long as both directions need them
    while (Single(doneX + step) < wantedX && Single(doneY + step) < wantedY)
    {
        ctx.f1.f64 = Real(kOne);
        ctx.f2.f64 = Real(kOne);
        ctx.f3.f64 = Real(kOne);
        Call(ctx, base, screen_draw_two_steps, kPicture, kPicture);
        UseResult();
        doneX = Single(doneX + step);
        doneY = Single(doneY + step);
    }
    // Then what is still missing in each direction, not more than one step at a time
    while (doneX < wantedX || doneY < wantedY)
    {
        const double leftX = Single(wantedX - doneX), leftY = Single(wantedY - doneY);
        const double partX = leftX < step ? leftX : step, partY = leftY < step ? leftY : step;
        ctx.f1.f64 = Single(std::sqrt(partX));
        ctx.f2.f64 = Single(std::sqrt(partY));
        Call(ctx, base, picture_blur, kPicture, kPicture);
        UseResult();
        doneX = Single(partX + doneX);
        doneY = Single(partY + doneY);
    }
    return ctx.r3.u32;
})

// Gets the memory that the graphics chip needs.
//   Out: r3 = 1 if there was enough
// (name unconfirmed)
H3_REPLACE_INT(82456E20, device_make_memory, {
    constexpr uint32_t kNoName = 0x820009C0;
    GuestFrame frame(ctx, base, 32);
    // 768 KB of a kind of its own, and 1.75 MB that the chip can read directly
    const uint32_t heap = Call(ctx, base, sound_memory_take, kNoName, 0u, 0xC0000u);
    Store32(kDeviceHeap, heap);
    const uint32_t memory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x1C0000u, 0u);
    Store32(kDeviceMemory, memory);
    // Get it ready
    if (memory != 0)
    {
        Call(ctx, base, XPhysicalProtect, memory, 0x1C0000u, 1028u);
        Call(ctx, base, XQueryMemoryProtect, memory);
    }
    // Room for the notes of the graphics library
    const uint32_t block = Call(ctx, base, D3DDevice_CreateCommandBuffer, 0x4000u);
    Store32(kDeviceBlock, block);
    return block == 0 || Load32(kDeviceMemory) == 0 ? 0 : 1;
})

// Sets one of the limits for how much is drawn, by its name.
//   In:  r3 name: such as "water" or "decals"
//        r4 playerCount: for how many players at one screen: 1 to 4
//        f1 limit
H3_REPLACE_INT(82458828, set_performance_throttle, {
    const double limit = ctx.f1.f64;
    const uint32_t playerCount = ctx.r4.u32, name = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (playerCount < 1 || playerCount > 4)
        return name;
    // Compare the name with one after the other: 0 means that they are the same
    uint32_t difference = 0;
    for (const Throttle& throttle : kThrottles)
    {
        difference = Call(ctx, base, csstricmp, name, throttle.name);
        if (difference != 0)
            continue;
        // Some limits are for all, others exist once for each number of players (56 bytes)
        const uint32_t place = throttle.place + (throttle.isForPlayers ? playerCount * 56 : 0);
        if (throttle.isWhole)
            Store32(place, ToWhole(limit));
        else
            StoreFloat(place, limit);
        break;
    }
    return difference;
})

// Gives one of the limits for how much is drawn, by its name.
//   In:  r3 name: such as "water" or "decals"
//        r4 playerCount: for how many players at one screen: 1 to 4
//   Out: f1 = the limit, or -1 if there is none with this name
H3_REPLACE_DOUBLE(82458B80, get_performance_throttle, {
    constexpr uint32_t kMinus1 = 0x82032938;
    const uint32_t playerCount = ctx.r4.u32, name = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (playerCount >= 1 && playerCount <= 4)
    {
        for (const Throttle& throttle : kThrottles)
        {
            // Not this name?
            if (Call(ctx, base, csstricmp, name, throttle.name) != 0)
                continue;
            const uint32_t place = throttle.place + (throttle.isForPlayers ? playerCount * 56 : 0);
            return throttle.isWhole ? ToReal(Load32(place)) : Real(place);
        }
    }
    return Real(kMinus1);
})

// Makes the simple shaders with which the loading screen and messages are drawn.
H3_REPLACE_INT(82458F50, simple_shaders_make, {
    // The programs of the eight shaders: one for the corners and one for the points of the picture
    static constexpr uint32_t kVertexPrograms[8] = {0x827C72C8, 0x827C7400, 0x827C7670, 0x827C7B48, 0x827C7D98, 0x827C7F50, 0x827C8350, 0x827C85A0};
    static constexpr uint32_t kPixelPrograms[8] = {0x827C62E8, 0x827C62E8, 0x827C6400, 0x827C66F8, 0x827C6AF8, 0x827C6F98, 0x827C7088, 0x827C71D8};
    GuestFrame frame(ctx, base, 208);
    const uint32_t made = frame.Address(0);
    for (uint32_t shader = 0; shader < 8; ++shader)
    {
        // Give both to the graphics chip, and keep what it makes of them (unless there was an error: below 0)
        Store32(made, 0);
        if (int32_t(Call(ctx, base, device_make_corner_program, kVertexPrograms[shader], made)) >= 0)
            Store32(kMenuPixelShaders + shader * 4, Load32(made));
        Store32(made, 0);
        if (int32_t(Call(ctx, base, device_make_pixel_program, kPixelPrograms[shader], made)) >= 0)
            Store32(kMenuVertexShaders + shader * 4, Load32(made));
    }
    Store8(kAreSimpleShadersReady, 1);
    return ctx.r3.u32;
})

// Chooses the shaders with which the lines around the parts of a split screen are drawn.
//   Out: r3 = 1 if they are there
// (name unconfirmed)
H3_REPLACE_INT(82459A50, frame_shaders_choose, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t globals = Load32(kGameGlobalsTag);
    // The settings of the game name them
    if (globals == 0)
        return 0;
    // +1272: the tag for all that is drawn; its list of shaders (+44 for the corners, +60 for the dots)
    const uint32_t rasterizerTag = Load32(globals + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t shaders = Load32(rasterizerData + 60);
    if (Load32(shaders + 60) == kNone || Load32(shaders + 44) == kNone)
        return 0;
    // Both sides are drawn (0), later again only the front (2)
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
    const uint32_t cornerKind = Call(ctx, base, drawing_kind_get_number, 8u, 0u, 0u);
    Call(ctx, base, device_set_vertex_declaration, Load32(kGraphicsDevice), cornerKind);
    Call(ctx, base, device_choose_vertex_shader, TagData(Load32(shaders + 44)), 8u, 0u, 0u);
    Call(ctx, base, device_choose_pixel_shader, TagData(Load32(shaders + 60)), 0u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 2u);
    return 1;
})

// Draws a line on the screen between two points, each with its color.
//   In:  r3 from: the first point, in dots
//        r4 to: the second one
//        r5 fromColor
//        r6 toColor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82459B48, frame_line_draw, {
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, fromColor = ctx.r5.u32, toColor = ctx.r6.u32;
    constexpr uint32_t kTwo = 0x820242D8, kMinusOne = 0x82032938, kLines = 2, kCornerBytes = 16, kNearer = 2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo);
    // The points come in dots of the picture, and the graphics chip wants -1 (left) to 1 (right), and up instead of down
    // The part of the picture that is drawn: {top, left, bottom, right}, 2 bytes each
    const uint32_t top = SignedShort(kDrawnWindow), left = SignedShort(kDrawnWindow + 2);
    const uint32_t height = SignedShort(kDrawnWindow + 4) - top, width = SignedShort(kDrawnWindow + 6) - left;
    const double perWidth = Single(one / ToReal(width)), perHeight = Single(one / ToReal(height));
    const double moveX = Single(Single(ToReal(left) * perWidth) * two), moveY = Single(Single(ToReal(top) * perHeight) * two);
    // A corner: {x, y, how far away, the color}
    const uint32_t corners = frame.Address(32);
    const auto PutCorner = [&](uint32_t corner, uint32_t point, uint32_t color) {
        StoreFloat(corner, Single(Single(Single(perWidth * Real(point)) * two - one) - moveX));
        StoreFloat(corner + 4, Single(moveY - Single(Single(perHeight * Real(point + 4)) * two - one)));
        StoreFloat(corner + 8, zero);
        Store32(corner + 12, color);
    };
    PutCorner(corners, from, fromColor);
    PutCorner(corners + kCornerBytes, to, toColor);
    const uint32_t hasShader = Call(ctx, base, frame_shaders_choose);
    if (!True(hasShader))
        return hasShader;
    // Both sides are drawn, and the line lies a little nearer than the rest, so that it can be seen
    const auto Device = [] { return Load32(kGraphicsDevice); };
    Call(ctx, base, D3D_SetRenderState3bit, Device(), 0u);
    if (const uint32_t isReversed = Load8(kDepthIsReversed); Load32(kDepthWay) != kNearer || isReversed != Load8(kDepthWasReversed))
    {
        const uint32_t bias = RealAsWord(Single(Real(kDepthBias) * (isReversed != 0 ? Real(kMinusOne) : one)));
        Store8(kDepthWasReversed, isReversed);
        Store32(kDepthWay, kNearer);
        Call(ctx, base, device_set_depth_test_enable, Device(), 0u);
        Call(ctx, base, device_set_slope_scaled_depth_bias, Device(), bias);
        Call(ctx, base, device_set_depth_bias, Device(), bias);
    }
    Call(ctx, base, device_change_block, Device(), 0u);
    Call(ctx, base, device_draw_corners_now, Device(), kLines, 2u, corners, kCornerBytes);
    const uint32_t last = Device();
    Call(ctx, base, D3D_SetRenderState3bit, last, 2u);
    return last;
})

// Draws four lines from point to point on the screen, all in one color.
//   In:  r3 points: five points {(2 bytes) x, (2 bytes) y}
//        r5 color
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82459D70, frame_lines_draw, {
    const uint32_t points = ctx.r3.u32, color = ctx.r5.u32;
    constexpr uint32_t kLines = 4, kPointBytes = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t begin = frame.Address(32), end = frame.Address(44);
    // All of it lies right at the front (z = 0)
    const auto PutPoint = [&](uint32_t to, uint32_t point) {
        StoreFloat(to + 8, Real(kZero));
        StoreFloat(to, ToReal(SignedShort(point)));
        StoreFloat(to + 4, ToReal(SignedShort(point + 2)));
    };
    // Each line ends where the next one begins
    for (uint32_t i = 0; i < kLines; ++i)
    {
        PutPoint(begin, points + i * kPointBytes);
        PutPoint(end, points + (i + 1) * kPointBytes);
        Call(ctx, base, frame_line_draw, begin, end, color, color);
    }
    return ctx.r3.u32;
})

// Draws some corners with a material, lit like an object if one is given.
//   In:  r3 corners: 32 bytes each
//        r4 count: how many shapes
//        r5 material: its tag, or -1 to leave it as it is
//        r6 whichSides: which sides are left out
//        r7 pass: which of the passes of the picture
//        r8 light: how it is lit, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82459F78, corners_draw_with_material, {
    const uint32_t corners = ctx.r3.u32, count = ctx.r4.u32, material = ctx.r5.u32, whichSides = ctx.r6.u32, pass = ctx.r7.u32, light = ctx.r8.u32;
    constexpr uint32_t kCornerBytes = 32;
    GuestFrame frame(ctx, base, 64);
    // Tell the shaders which light falls on it. Which part of their memory is free is the lowest bit that is set
    if (light != 0)
    {
        const uint32_t parts = Load32(kActiveParts), lowest = (0 - parts) & parts;
        Call(ctx, base, models_set_object, 31 - uint32_t(std::countl_zero(lowest)), light);
        if (int32_t(pass) >= 5)
            Call(ctx, base, object_set_ambient_light, light + 16, 0u, pass);
    }
    const uint32_t device = Load32(kGraphicsDevice);
    Call(ctx, base, D3D_SetRenderState3bit, device, whichSides);
    uint32_t last = device;
    bool mayDraw = true;
    if (material != kNone)
    {
        last = Call(ctx, base, material_choose, material, TagData(material), 0u, 0u, pass, 0u);
        mayDraw = True(last);
    }
    if (mayDraw)
    {
        // How many corners has this kind of shape? (a triangle: 3 for each; a strip: 1 for each and 2 more)
        const uint32_t shape = Load32(kCornerKind), cornerCount = Load32(kCornersPerShape + shape * 8) * count + Load32(kCornersMore + shape * 8);
        last = Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), shape, cornerCount, corners, kCornerBytes);
    }
    if (light == 0)
        return last;
    // Whatever is drawn next has another light
    Store8(kShaderObjectIsKnown, 0);
    Call(ctx, base, render_globals_reset);
    return last;
})

// Draws a part of a model, or only the pieces of it that are visible.
//   In:  r3 geometry
//        r4 mesh: which of its parts
//        r5 part: which material of that
//        r6 visible: one bit for each piece, or 0 for all
// (name unconfirmed)
H3_REPLACE_INT(8245A090, geometry_draw_part, {
    const uint32_t geometry = ctx.r3.u32, mesh = ctx.r4.u32, part = ctx.r5.u32, visible = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // A mesh {.., +4 its parts, .., +16 its pieces, .., +24 and +40 (2 bytes) its buffers}, and a part {.., +4 first corner, +6 how many,
    // +8 first piece, +10 how many}, 2 bytes each
    const uint32_t meshAt = Load32(geometry + 8) + mesh * 76, partAt = Load32(meshAt + 4) + part * 16;
    const uint32_t indexBuffer = Call(ctx, base, geometry_get_index_buffer, geometry, uint32_t(Load16(meshAt + 40)));
    const uint32_t vertexBuffer = Call(ctx, base, geometry_get_vertex_buffer, geometry, uint32_t(Load16(meshAt + 24)));
    const uint32_t isUsed = Call(ctx, base, vertex_buffer_use, vertexBuffer);
    if (!True(isUsed))
        return isUsed;
    const auto Draw = [&](uint32_t first, uint32_t count) { return Call(ctx, base, draw_listed_corners, indexBuffer, 0u, 0u, first, count); };
    // All of it at once
    if (visible == 0)
        return Draw(Load16(partAt + 4), Load16(partAt + 6));
    // One piece after the other; those that follow each other are drawn together
    uint32_t begin = kNone, end = kNone;
    const uint32_t firstPiece = SignedShort(partAt + 8), endOfPieces = firstPiece + SignedShort(partAt + 10);
    for (uint32_t piece = firstPiece; int32_t(piece) < int32_t(endOfPieces); ++piece)
    {
        if ((Load32(visible + uint32_t(int32_t(piece) >> 5) * 4) & ShiftBit(piece & 31)) == 0)
            continue;
        const uint32_t pieceAt = Load32(meshAt + 16) + piece * 8, first = Load16(pieceAt), count = Load16(pieceAt + 2);
        // Is there a gap to the piece before? Then draw what has been collected so far
        if (begin != kNone && first != end + 1)
            Draw(begin, end - begin + 1);
        if (begin == kNone || first != end + 1)
            begin = first;
        end = first + count - 1;
    }
    // The rest
    return begin != kNone ? Draw(begin, end - begin + 1) : isUsed;
})

// Joins three descriptions of what a corner consists of into one.
//   In:  r3 joined: filled in here, 12 bytes for each entry
//        r4 first: the descriptions, each up to an entry that begins with 255
//        r5 second
//        r6 third
// (name unconfirmed)
H3_REPLACE_INT(8245A380, corner_description_join, {
    const uint32_t joined = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    constexpr uint32_t kEntrySize = 12, kEnd = 255;
    uint32_t to = joined;
    for (const uint32_t list : { first, second, third })
        for (uint32_t entry = list; Load16(entry) != kEnd; entry += kEntrySize, to += kEntrySize)
            Copy(to, entry, kEntrySize);
    // The end of the new list
    Store16(to, kEnd);
    Store16(to + 2, 0);
    Store32(to + 4, kNone);
    SetToZero(to + 8, 3);
    return ctx.r3.u32;
})

// Tells the graphics chip about all kinds of corners that the game uses.
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(8245A4D8, corner_descriptions_make, {
    GuestFrame frame(ctx, base, 880);
    constexpr uint32_t kPartSize = 768, kThirdParts = 4;
    if (Load32(kGraphicsDevice) == 0)
        return 1;
    // A corner is described by three parts, which follow each other. Go through all ways to join them
    const uint32_t joined = frame.Address(0);
    uint32_t isGood = 1, number = 0;
    for (uint32_t first = kVertexLayouts; first < kVertexLayoutsSecond; first += kPartSize)
        for (uint32_t second = kVertexLayoutsSecond; second < kVertexLayoutsThird; second += kPartSize)
            for (uint32_t third = 0; third < kThirdParts; ++third, ++number)
            {
                // The last third part only exists together with the first second part
                if (second != kVertexLayoutsSecond && third == kThirdParts - 1)
                {
                    Store32(kCornerDescriptions + number * 4, 0);
                    continue;
                }
                // Join them, and give the list to the graphics chip
                Call(ctx, base, memory_fill, joined, 0u, kPartSize);
                Call(ctx, base, corner_description_join, joined, first, second, kVertexLayoutsThird + third * kPartSize);
                if (Load32(kGraphicsDeviceMade) == 0)
                    continue;
                const uint32_t description = Call(ctx, base, D3DDevice_CreateVertexDeclaration, joined);
                Store32(kCornerDescriptions + number * 4, description);
                if (description == 0)
                    isGood = 0;
            }
    return isGood;
})

// Reads the light that the weapon in the hand of a player gives to its display. Light from all sides is kept as 9 numbers for each color:
// first how bright, then from where.
//   In:  r3 red: 9 numbers go here
//        r4 green: the same
//        r5 blue: the same
//        r6 directionAt: the main direction goes here
//        r7 colorAt: its color goes here
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8245C340, weapon_lights_get, {
    const uint32_t red = ctx.r3.u32, green = ctx.r4.u32, blue = ctx.r5.u32, directionAt = ctx.r6.u32, colorAt = ctx.r7.u32;
    constexpr uint32_t kLightBytes = 36;
    GuestFrame frame(ctx, base, 48);
    // The object, its tag, the tag of its model, and the one of how the model looks
    if (Load16(kChudObjectCount) == 0 || Load32(kChudObject) == kNone)
        return 0;
    const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, Load32(kChudObject), kNone);
    if (object == 0 || Load32(object) == kNone)
        return 0;
    const uint32_t model = Load32(TagData(Load32(object)) + 64);
    if (model == kNone)
        return 0;
    const uint32_t look = Load32(TagData(model) + 12);
    if (look == kNone)
        return 0;
    const uint32_t itsRed = TagData(look) + 244, itsGreen = itsRed + 64, itsBlue = itsGreen + 64;
    Copy(red, itsRed, kLightBytes);
    Copy(green, itsGreen, kLightBytes);
    Copy(blue, itsBlue, kLightBytes);
    // From where does most of the light come?
    Call(ctx, base, light_find_main_direction, itsRed, itsGreen, itsBlue, directionAt, colorAt, frame.Address(0));
    return 1;
})

// Gives the graphics chip's number for a kind of picture.
//   In:  r3 kindOfPicture
//        r4 isPacked: (byte) 1 if the dots lie in the order that is fast for the chip
//        r5 isLinear: (byte) 1 if its brightness is linear
//   Out: r3 = the number, or -1 if the chip can't do that
// (name unconfirmed)
H3_REPLACE_INT(8245EE28, picture_format_to_system, {
    const uint32_t kindOfPicture = ctx.r3.u32, isPacked = ctx.r4.u32, isLinear = ctx.r5.u32;
    constexpr uint32_t kDisplayFormat = 0x8281DAC8, kDisplayNumber = 0x8281DAD4;
    constexpr uint32_t kPackedBit = 256, kKind = 0x3F, kLinearBits = 0x7E00, kTexture = 3;
    GuestFrame frame(ctx, base, 16);
    uint32_t number = Load32(kSystemFormats + Signed16(kindOfPicture) * 4);
    if (number == kNone)
        return kNone;
    if (!True(isPacked))
        number &= ~kPackedBit;
    // For linear brightness another kind of numbers for the same bits
    if (True(isLinear))
        number = Load32(kLinearFormats + (number & kKind) * 4) | (number & ~kKind) | kLinearBits;
    if (number == kNone)
        return kNone;
    // Can the chip do that?
    const uint32_t error = Call(ctx, base, Direct3D_CheckDeviceFormat, Load32(kDisplayNumber), Load32(kDeviceCaps), Load32(kDisplayFormat), 0u,
        kTexture, number);
    return int32_t(error) < 0 ? kNone : number;
})

// Makes an empty texture that has the size and the kind of a picture.
//   In:  r3 textureAt: the texture goes here, or 0 if there can't be one
//        r4 picture: {.., +4 (2 bytes) width, +6 (2 bytes) height, .., +9 (byte) bits, +10 (2 bytes) its shape, +12 (2 bytes) its kind, ..,
//          +20 (byte) how many smaller ones it has, +21 (byte) how its brightness is kept}
//   Out: r3 = textureAt
// (name unconfirmed)
H3_REPLACE_INT(8245EF68, picture_make_empty_texture, {
    const uint32_t textureAt = ctx.r3.u32, picture = ctx.r4.u32, kind = Load16(picture + 12);
    enum Shape : int32_t { kFlat = 0, kCube = 2 };
    enum Brightness : uint32_t { kAsItsKind = 0, kLinear = 1, kAlsoLinear = 5 };
    constexpr uint32_t kIsTiled = 8;  // bit: its points lie in the order that the graphics chip likes best
    GuestFrame frame(ctx, base, 64);
    const uint32_t brightness = Load8(picture + 21);
    uint32_t isLinear = brightness == kLinear || brightness == kAlsoLinear ? 1 : 0;
    if (brightness == kAsItsKind)
        isLinear = Call(ctx, base, function_kind_is_plain, kind);
    // Which number does the chip have for this kind?
    const uint32_t format = Call(ctx, base, picture_format_to_system, kind, (Load8(picture + 9) & kIsTiled) != 0 ? 1 : 0, isLinear);
    uint32_t texture = 0;
    if (const int32_t shape = Short(picture + 10); format != kNone && (shape == kFlat || shape == kCube))
    {
        const uint32_t madeAt = frame.Address(16), width = SignedShort(picture + 4);
        const uint32_t pictures = Signed8(Load8(picture + 20)) + 1;  // the picture itself and all smaller ones
        Store32(frame.Address(4), 0);
        Store32(madeAt, 0);
        uint32_t error;
        if (shape == kFlat)
        {
            Store32(frame.Address(12), 0);
            error = Call(ctx, base, device_make_texture, width, SignedShort(picture + 6), pictures, 0u, format, 1u, madeAt);
        }
        else
            error = Call(ctx, base, picture_make_from_pixels, width, pictures, 0u, format, 1u, madeAt, 0u, 0u);
        texture = int32_t(error) < 0 ? 0 : Load32(madeAt);
    }
    Store32(textureAt, texture);
    return textureAt;
})
