// The camera of a player's view, worked out for each picture; what a player does, kept for others; messages between the menus and the
// network's session, and films of games that are loaded for it; and files that are read in pieces, checked, and unpacked on the way.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084AF0, game_is_interrupted);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8208E4C0, video_begin);
H3_GAME_FUNCTION(8208EA58, local_user_profiles_update);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(820A0198, menus_use_controller);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F0C0, sha1_begin);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(82204940, observer_set_place);
H3_GAME_FUNCTION(82205690, camera_aim_through_crosshair);
H3_GAME_FUNCTION(8220F130, film_stop);
H3_GAME_FUNCTION(822110C8, file_upload_end);
H3_GAME_FUNCTION(822111A8, file_upload_show_window);
H3_GAME_FUNCTION(82211288, file_upload_close_window);
H3_GAME_FUNCTION(82211690, ranks_tell_new_grade);
H3_GAME_FUNCTION(82211810, ranks_tell_new_rank);
H3_GAME_FUNCTION(82216970, controller_is_used_by_menu);
H3_GAME_FUNCTION(8221AE60, vertex_stream_find);
H3_GAME_FUNCTION(8221AEC0, slot_table_initialize);
H3_GAME_FUNCTION(8221AFB8, content_check_signature);
H3_GAME_FUNCTION(8221B050, packed_file_wait_all);
H3_GAME_FUNCTION(8221B158, packed_file_step);
H3_GAME_FUNCTION(8221B1D8, packed_file_read_pieces);
H3_GAME_FUNCTION(8221B438, packed_file_write_piece);
H3_GAME_FUNCTION(8221CE40, used_code_add);
H3_GAME_FUNCTION(8248E200, roster_screen_shows_others);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E4F8, XeCryptShaUpdate);  // sha1_update(state, data, bytes)
H3_GAME_FUNCTION(8259E508, SleepEx);
H3_GAME_FUNCTION(8259F830, ReadFileEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kFilmLock = 33;
    void ReleaseLock(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t lock = kLocks + which * 36;
        h3::native::cseries::atomics::Add(base, lock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    }

    // Keeps a number between two others, as the original does it
    double Clamp(double value, double lowest, double highest)
    {
        const double least = value > lowest ? value : lowest;
        return least < highest ? least : highest;
    }

    // A file that is read and unpacked at the same time {a fingerprint's state, .., +88 its pieces, +120 how much was read, +124 unpacked,
    // +128 written, +132 all of it, +136 what writes it, +140 1 when done, +141 1 if it failed, +142 1 if a fingerprint is made, .., +144 1
    // if one is wanted}. Its pieces: {the number of the next one, +4 how many, +5, +6 and +7 one bit for each: empty, full, .., then 12
    // bytes each, +8 a number and how many bytes, +12 where, +16 how large}
    constexpr uint32_t kPieces = 88, kRead = 120, kUnpacked = 124, kWritten = 128, kAll = 132, kWriter = 136;
    constexpr uint32_t kIsDone = 140, kHasFailed = 141, kMakesFingerprint = 142, kWantsFingerprint = 144;
    constexpr uint32_t kEmptyPieces = 5, kFullPieces = 6, kPieceBytes = 12;
    constexpr uint32_t kCount = 0x1FFFF;  // the lower 17 bits: how many bytes; the upper ones are a number that goes up
    int32_t HighestOfLowest(uint32_t bits) { return bits == 0 ? -1 : std::countr_zero(bits); }
    bool IsOver(uint32_t file) { return Load8(file + kHasFailed) != 0 || Load8(file + kIsDone) != 0; }
}

// Works out the camera of a player's view from what its director has decided: keeps it inside the world, turns what is said relative to it
// into directions, and gives the result to the drawing.
//   In:  r3 which view; r4 where to put the camera's place, and +12 how far behind its target it is
// (name unconfirmed)
H3_REPLACE_INT(82204478, view_update_camera, {
    constexpr uint32_t kDirectorBytes = 968, kDirections = 0x8203AAC8;  // +4 forward, +28 up
    constexpr uint32_t kLeastAngle = 0x82761458, kMostAngle = 0x8276145C, kUsualAngle = 0x82761454, kMostBehind = 0x82761478;
    constexpr uint32_t kWorldBegin = 0x82035D8C, kWorldEnd = 0x82035D90, kScreenShape = 0x82025888;  // 4 : 3
    constexpr uint32_t kKeepsAngle = 0x800;
    const uint32_t view = ctx.r3.u32, result = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t flat = frame.Address(0), place = frame.Address(8);
    // {.., +4 the view's window, .., +76 the shaking, .., +268 what is drawn, .., +380 the place, +392 moved by this, +404 .., +412 how far
    //  behind, +416 the angle, +420 forward, +432 up, +444 a matrix, .., +496 and +536 speeds}
    const uint32_t director = TlsSlot(ctx, tls::kObservers) + view * kDirectorBytes + 4;
    const uint32_t forward = director + 420, up = director + 432, angleAt = director + 416, offset = director + 392;
    Copy(place, director + 380, 12);
    double behind = Clamp(Real(director + 412), Real(kZero), Real(kLargest));
    if (!True(Call(ctx, base, vectors_are_perpendicular_units, forward, up)))
    {
        // No useful directions: look straight ahead
        Copy(forward, kDirections + 4, 12);
        Copy(up, kDirections + 28, 12);
    }
    StoreFloat(angleAt, Clamp(Real(angleAt), Real(kLeastAngle), Real(kMostAngle)));
    const auto Inside = [&](uint32_t at) { return Clamp(Real(at), Real(kWorldBegin), Real(kWorldEnd)); };
    const double x = Inside(place), y = Inside(place + 4), z = Inside(place + 8);
    behind = Clamp(behind, Real(kZero), Real(kMostBehind));

    // Where the camera is, a bit away from that place
    const double ahead = Real(offset), aside = Real(offset + 4), above = Real(offset + 8);
    if (Load8(director + 247) == 0)
    {
        // Only turned to the side
        StoreFloat(flat, Real(forward));
        StoreFloat(flat + 4, Real(director + 424));
        Call(ctx, base, vector2d_normalize, flat);
        const double fx = Real(flat), fy = Real(flat + 4), aheadNow = Real(offset), asideNow = Real(offset + 4);
        StoreFloat(place + 8, Real(offset + 8) + z);
        const double alongX = Single(std::fma(asideNow, fy, Single(aheadNow * fx)));
        const double alongY = Single(std::fma(aheadNow, fy, -Single(asideNow * fx)));
        StoreFloat(place, alongX + x);
        StoreFloat(place + 4, alongY + y);
    }
    else
    {
        // Along its own directions; the third one is the side
        const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8);
        const double ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
        const double sideX = Single(std::fma(fz, uy, -Single(fy * uz))), sideY = Single(std::fma(fx, uz, -Single(ux * fz)));
        const double sideZ = Single(std::fma(ux, fy, -Single(fx * uy)));
        const auto Move = [&](double at, double f, double s, double u) {
            return Single(std::fma(u, above, Single(std::fma(s, aside, Single(std::fma(f, ahead, at))))));
        };
        StoreFloat(place, Move(x, fx, sideX, ux));
        StoreFloat(place + 8, Move(z, fz, sideZ, uz));
        StoreFloat(place + 4, Move(y, fy, sideY, uy));
    }

    // What the drawing gets
    const uint32_t drawn = director + 268, speed = drawn + 16, turning = drawn + 28, drawnForward = drawn + 40, drawnUp = drawn + 52;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speed + i, -Real(director + 496 + i));
    Copy(turning, director + 536, 12);
    Copy(drawnForward, forward, 12);
    Copy(drawnUp, up, 12);
    const auto Window = [&] { return Load32(director + 4); };  // {bits, .., +40 the angle, .., +188 1 if it was changed, .., +216 its size}
    // Without this bit it always has the usual angle
    if ((Load32(Window()) & kKeepsAngle) == 0)
    {
        StoreFloat(angleAt, Real(kUsualAngle));
        StoreFloat(Window() + 40, Real(kUsualAngle));
        StoreFloat(drawn + 64, Real(Window() + 40));
        Store8(Window() + 188, 0);
    }
    const uint32_t size = Window() + 216;
    StoreFloat(drawn + 64, Real(angleAt));
    StoreFloat(drawn + 88, Real(kScreenShape));
    Copy(drawn + 92, director + 404, 8);
    Copy(drawn + 68, size, 20);
    Call(ctx, base, camera_aim_through_crosshair, drawn);
    if (Load8(director + 246) != 0)
    {
        // All of it is seen from something that moves, and shakes
        const uint32_t matrix = director + 444;
        Call(ctx, base, matrix4x3_transform_point, matrix, place, place);
        for (const uint32_t vector : {speed, turning, drawnForward, drawnUp})
            Call(ctx, base, matrix4x3_transform_vector, matrix, vector, vector);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speed + i, Real(speed + i) + Real(director + 76 + i));
    }
    StoreFloat(result + 12, behind);
    Copy(result, place, 12);
    ctx.f1.f64 = behind;
    Call(ctx, base, observer_set_place, view, place, 0u, drawnForward);
    Store8(director + 264, 1);
    return ctx.r3.u32;
})

// Calls the first function of what a thing holds.
//   In:  r3 the thing {.., +4 what it holds}; r4 .. for that function
// (name unconfirmed)
H3_REPLACE_INT(8220DEC0, holder_call_first, {
    const uint32_t held = Load32(ctx.r3.u32 + 4);
    return CallMethod(ctx, base, held, 0, h3::native::Whole{ctx.r4.u64}, h3::native::Whole{ctx.r5.u64}, h3::native::Whole{ctx.r6.u64},
        h3::native::Whole{ctx.r7.u64});
})

// Calls the second function of what a thing holds.
//   In:  r3 the thing {.., +4 what it holds}; r4 .. for that function
// (name unconfirmed)
H3_REPLACE_INT(8220DED8, holder_call_second, {
    const uint32_t held = Load32(ctx.r3.u32 + 4);
    return CallMethod(ctx, base, held, 4, h3::native::Whole{ctx.r4.u64}, h3::native::Whole{ctx.r5.u64}, h3::native::Whole{ctx.r6.u64},
        h3::native::Whole{ctx.r7.u64});
})

// Calls the fourth function of what a large thing holds behind its data.
//   In:  r3 the thing {.., +8212 what it holds}; r4 .. for that function
// (name unconfirmed)
H3_REPLACE_INT(8220E000, large_holder_call_fourth, {
    const uint32_t held = Load32(ctx.r3.u32 + 8212);
    return CallMethod(ctx, base, held, 12, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

// If a film of a game was chosen and nothing is loaded for it yet: gets memory for it and begins to load it.
// (name unconfirmed)
H3_REPLACE_INT(822103A0, film_begin_loading, {
    // {two bytes: 1 if a film plays, .., +36 which film, .., +296 1 if one was chosen, .., +308 1 if it needs much memory, .., +312 the
    //  loading, .., +956 the film that is loaded, .., +1216 1 if it is loaded, +1228 the memory, +1232 how much, +1236 .., +1244 how much
    //  it needs}
    constexpr uint32_t kMuch = 0x01D00000, kLittle = 0x008FFFE0, kDescriptionBytes = 272;
    enum : uint32_t { kNothing = 0, kIsChosen = 1 };
    GuestFrame frame(ctx, base, 32);
    if (Load32(kMovieRuns + 296) != kIsChosen || (Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0))
        return ctx.r3.u32;
    Call(ctx, base, lock_take, kFilmLock);
    if (Load32(kMovieRuns + 1216) == 0)
    {
        const uint32_t needed = Load8(kMovieRuns + 308) != 0 ? kMuch : kLittle;
        Store32(kMovieRuns + 1244, needed);
        Store32(kMovieRuns + 1240, 0);
        Store32(kMovieRuns + 1236, 0);
        if (const uint32_t memory = Call(ctx, base, big_memory_get, 1u, 0u, needed, kMovieMemoryUser))
        {
            Store32(kMovieRuns + 1228, memory);
            Store32(kMovieRuns + 1232, needed);
        }
        if (Load32(kMovieRuns + 1232) >= Load32(kMovieRuns + 1244))
            Store32(kMovieRuns + 1236, Load32(kMovieRuns + 1228));
        if (Load32(kMovieRuns + 1236) != 0)
        {
            Call(ctx, base, memory_copy, kMovieRuns + 956, kMovieRuns + 36, kDescriptionBytes);
            if (True(Call(ctx, base, video_begin, kMovieRuns + 312, kMovieRuns + 956)))
                Store32(kMovieRuns + 296, kNothing);
            else
                Call(ctx, base, film_stop);
            Store32(kMovieRuns + 1216, 0);
        }
    }
    ReleaseLock(ctx, base, kFilmLock);
    return ctx.r3.u32;
})

// Takes the description of a film that was loaded, if there is a new one.
//   In:  r3 the films' state {.., +644 the description, +904 2 if it is new}; r4 where to put it, 272 bytes
//   Out: r3 = 1 if there was one
// (name unconfirmed)
H3_REPLACE_INT(82210510, film_take_description, {
    constexpr uint32_t kIsNew = 2, kDescriptionBytes = 272;
    const uint32_t description = ctx.r3.u32 + 644, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    bool wasNew = false;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kFilmLock);
    if (Load32(description + 260) == kIsNew)
    {
        Call(ctx, base, memory_copy, to, description, kDescriptionBytes);
        wasNew = true;
        Store32(description + 260, 0);
    }
    ReleaseLock(ctx, base, kFilmLock);
    return wasNew ? 1 : 0;
})

// Closes the small window that shows how far the sending of a file is, if it is open.
//   In:  r3 session: the console's network services {.., +3576 (byte) 1 if the window is open}
// (name unconfirmed)
H3_REPLACE_INT(82211288, file_upload_close_window, {
    constexpr uint32_t kAnyUser = 4, kClosePage = 192;
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(session + 3576) == 0)
        return ctx.r3.u32;
    if (const uint32_t page = Call(ctx, base, slot_list_find_last, kMenus, kAnyUser, menu::kInProgressMini))
        CallMethod(ctx, base, page, kClosePage, 0u, 1u);
    Store8(session + 3576, 0);
    return ctx.r3.u32;
})

// Goes on with sending a file, such as a picture, to the server of the makers of the game (file_upload_begin), and shows how far that is.
// A while after the end it closes the window.
//   In:  r3: only stored, not used
// (name unconfirmed)
H3_REPLACE_INT(82211300, file_upload_step, {
    constexpr uint32_t kShownTicks = 3000;
    enum : uint32_t { kIsOver = 0, kRuns = 1 };
    enum : uint32_t { kComes = 2, kIsThere = 3, kFailed = 4 };  // how it goes
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);  // the original keeps its argument in the caller's part of the stack
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Load32(kNetworkHelper);
    if (Load32(session + 3020) == kRuns)
    {
        const uint32_t request = session + 312;
        Call(ctx, base, wanted_file_set, request, session + 3028);
        Call(ctx, base, wanted_file_step, request);
        const uint32_t state = Call(ctx, base, level_of_eight_to_five, Load32(request + 1640));
        if (state == kComes)
            Call(ctx, base, file_upload_end, session);
        else if (state == kIsThere || state == kFailed)
        {
            Call(ctx, base, file_upload_end, session);
            Call(ctx, base, file_upload_show_window, session);
        }
    }
    if (Load32(session + 3020) == kIsOver)
    {
        const uint32_t now = Load32(kMenuTime);
        h3::native::cseries::atomics::Barrier();
        if (now - Load32(session + 3024) > kShownTicks)
            Call(ctx, base, file_upload_close_window, session);
    }
    return ctx.r3.u32;
})

// Tells the users in the main menu when they have a new grade or rank, unless a page is open over which that doesn't fit.
// (name unconfirmed)
H3_REPLACE_INT(82211AB8, messages_update, {
    constexpr uint32_t kMainMenu = 3;  // a kind of game
    const auto HidesMessages = [](uint32_t page) {
        for (const uint32_t hiding : {menu::kSpartanMilestoneDialog, menu::kSpartanRankDialog, menu::kGuiAlertToast, menu::kGuiAlertIngameFull,
            menu::kGuiAlertIngameSplit, menu::kGuiDialogTwoItems, menu::kGuiDialogFourItems, menu::kInProgress})
        {
            if (page == hiding)
                return true;
        }
        return false;
    };
    GuestFrame frame(ctx, base, 32);
    // The menus {.., +164 the pages that lie on each other, .., +224 how many}
    uint32_t page = 0;
    const int32_t pages = int32_t(Load32(kMenus + 224));
    h3::native::cseries::atomics::Barrier();
    if (pages > 0)
    {
        const uint32_t last = Load32(kMenus + 224);
        h3::native::cseries::atomics::Barrier();
        page = Load32(kMenus + 164 + last * 4);
    }
    // Only in the main menu
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    const bool shows = isRunning && Load32(game + 16) == kMainMenu && !(page != 0 && HidesMessages(Load32(page + 64)));
    Call(ctx, base, local_user_profiles_update);
    if (shows)
    {
        Call(ctx, base, ranks_tell_new_grade);
        Call(ctx, base, ranks_tell_new_rank);
    }
    return ctx.r3.u32;
})

// Does a menu, a message or a scene take a player's controller away from the game?
//   In:  r3 player: which player of this console
//        r4 controller: their controller
//        r6 menuInput: what the controller does for the menus, or 0. See controller_is_used_by_menu
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(82214700, player_controller_is_taken, {
    constexpr uint32_t kInputBytes = 352, kIsTaken = 20;
    enum : uint32_t { kScriptsRun = 2, kTakesControllers = 8 };
    const uint32_t player = ctx.r3.u32, controller = ctx.r4.u32, menuInput = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Four things can take it: the camera that the player sees through, a menu, a break of the game, or a script
    const uint32_t input = TlsSlot(ctx, tls::kDirectors) + player * kInputBytes;
    const uint32_t byItself = CallMethod(ctx, base, input, kIsTaken) & 0xFF;
    const uint32_t byMenu = Call(ctx, base, controller_is_used_by_menu, controller, menuInput) & 0xFF;
    const uint32_t byBreak = Call(ctx, base, game_is_interrupted) & 0xFF;
    uint32_t byScript = 0;
    if (const uint32_t scripts = TlsSlot(ctx, tls::kCampaignScore))
    {
        const uint32_t bits = Load32(scripts + 9260);
        byScript = (bits & kScriptsRun) != 0 && (bits & kTakesControllers) != 0 ? 1 : 0;
    }
    // And there is a switch for all players
    return Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) | byScript | byBreak | byItself | byMenu;
})

// Keeps what a player does with their controller, for a film or for other consoles.
//   In:  r3: which player
//        r4 input: what they do: {.., +8 bits, +12 where they look, +20 where they go, +28 a byte, +32 two numbers, +40 (2 bytes) something
//                  up and down, +44 and +48 the triggers, +52 to +60 (2 bytes each) the weapons and grenades, +64 a place, +76 what they aim
//                  at, 36 bytes}
//   Out: r3 = an address in input, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82215458, player_input_keep, {
    constexpr uint32_t kKeptBytes = 108, kTargetBytes = 36;  // slot: .., +964 those
    const uint32_t input = ctx.r4.u32, kept = TlsSlot(ctx, tls::kPlayerControlGlobals) + ctx.r3.u32 * kKeptBytes + 964;
    const auto Copy16 = [](uint32_t to, uint32_t from) { Store16(to, Load16(from)); };
    // Where they look, the first weapon number, and the bits
    Copy(kept + 8, input + 12, 8);
    Copy16(kept + 4, input + 52);
    Store32(kept, Load32(input + 8));
    for (uint32_t i = 0; i < 8; i += 2)
        Copy16(kept + 32 + i, input + 54 + i);
    // Where they go, the triggers, and the place
    Copy(kept + 16, input + 20, 8);
    Copy(kept + 24, input + 44, 8);
    Copy(kept + 40, input + 64, 12);
    Store8(kept + 88, Load8(input + 28));
    Copy(kept + 92, input + 32, 8);
    Copy16(kept + 100, input + 40);
    Copy(kept + 52, input + 76, kTargetBytes);
    return input + 20;
})

// Does a menu use a controller? If its page needs all of it, what the player does for the game is wiped away.
//   In:  r3 the controller
//        r4 input: what it does for the game, or 0: {.., +8 where they go, +16 .., +24 bits, .., +36 one trigger, +40 three weapons or -1, ..}
//   Out: r3 = 1 if a menu uses it
// (name unconfirmed)
H3_REPLACE_INT(82216970, controller_is_used_by_menu, {
    constexpr uint32_t kNumbersBytes = 36, kKeptBits = 0x20001;
    const uint32_t controller = ctx.r3.u32, input = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Which page belongs to this controller?
    const uint32_t page = Call(ctx, base, menu_page_find_for_controller, controller);
    // The page takes everything: the player stands still, does nothing and keeps the weapons. Two bits stay
    if (page != 0 && True(Call(ctx, base, roster_screen_shows_others, page)) && input != 0)
    {
        const double zero = Real(kZero);
        StoreFloat(input + 8, zero);
        StoreFloat(input + 12, zero);
        Store32(input + 16, 0);
        Store32(input + 20, 0);
        const uint32_t bits = Load32(input + 24);
        StoreFloat(input + 36, zero);
        Store32(input + 28, 0);
        Store16(input + 32, 0);
        Store32(input + 24, bits & kKeptBits);
        for (uint32_t i = 0; i < kNumbersBytes; i += 4)
            Store32(input + 40 + i, i < 12 ? kNone : 0);
    }
    return Call(ctx, base, menus_use_controller, kMenus, controller);
})

// The step of a file that is read and unpacked: asks for more, writes what is ready, and ends all of it if something has failed.
//   In:  r3 the file
//        r4 source: what it is read from, with functions of its own
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8221B158, packed_file_step, {
    const uint32_t file = ctx.r3.u32, source = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(file + kHasFailed) == 0)
        Call(ctx, base, packed_file_read_pieces, file, source);
    // Unpack and write one piece
    if (!IsOver(file))
        Call(ctx, base, packed_file_write_piece, file);
    // It has failed, before or just now: wait until nothing is read into its memory any more
    if (Load8(file + kHasFailed) != 0)
        Call(ctx, base, packed_file_wait_all, file, source);
    return ctx.r3.u32;
})

// Reads the next pieces of a packed file into every empty piece of its memory, and looks which ones have arrived.
//   In:  r3 the file
//        r4 source: what it is read from. It has functions that read a piece, do some work, and tell whether a piece is there
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8221B1D8, packed_file_read_pieces, {
    enum : uint32_t { kReadPiece = 0, kWork = 4, kIsThere = 8 };  // the source's functions
    constexpr uint32_t kFingerprintBytes = 88, kNextNumber = kCount + 1;
    const uint32_t file = ctx.r3.u32, source = ctx.r4.u32, pieces = file + kPieces;
    GuestFrame frame(ctx, base, 80);
    const uint32_t wentWellAt = frame.Address(0), bytesAt = frame.Address(4);
    const auto Function = [&](uint32_t which) { return Load32(Load32(source) + which); };
    // As long as there are empty pieces and something is left to read
    for (int32_t i = HighestOfLowest(Load8(pieces + kEmptyPieces)); i != -1; i = HighestOfLowest(Load8(pieces + kEmptyPieces)))
    {
        if (Load32(file + kRead) >= Load32(file + kAll))
            break;
        // This piece gets the next number
        const uint32_t bit = uint32_t(1) << i, piece = pieces + uint32_t(i) * kPieceBytes;
        Store8(pieces + kEmptyPieces, Load8(pieces + kEmptyPieces) & ~bit);
        const uint32_t next = Load32(pieces);
        Store32(pieces, ((next & ~kCount) + kNextNumber) | (next & kCount));
        Store32(piece + 8, next & ~kCount);
        const Whole memory{Load64(piece + 12)};
        if (True(CallIndirect(ctx, base, Function(kReadPiece), source, memory, Load32(file + kRead), bytesAt, uint32_t(i))))
            // So much more is on its way
            Store32(file + kRead, Load32(file + kRead) + Load32(bytesAt));
        else
        {
            // It can't be read: note the piece as full, but with 0 bytes
            Store32(piece + 8, Load32(piece + 8) & ~kCount);
            Store8(pieces + kFullPieces, Load8(pieces + kFullPieces) | bit);
            Store8(file + kHasFailed, 1);
        }
    }
    if (Load8(file + kHasFailed) == 0)
    {
        if (Load8(file + kMakesFingerprint) == 0 && Load8(file + kWantsFingerprint) != 0)
            Store8(file + kMakesFingerprint, Call(ctx, base, sha1_begin, file, kFingerprintBytes, 1u));
        // Let the source do its work
        CallIndirect(ctx, base, Function(kWork), source, 0u);
    }
    else
        Call(ctx, base, packed_file_wait_all, file, source);
    // Which ones have arrived? Those that are neither empty nor full
    for (uint32_t i = 0; i < Load8(pieces + 4); i = (i + 1) & 0xFF)
    {
        const uint32_t bit = ShiftBit(i);
        if ((Load8(pieces + kEmptyPieces) & bit) != 0 || (Load8(pieces + kFullPieces) & bit) != 0)
            continue;
        if (!True(CallIndirect(ctx, base, Function(kIsThere), source, i, bytesAt, wentWellAt)))
            continue;
        if (Load8(wentWellAt) == 0)
        {
            Store8(file + kHasFailed, 1);
            continue;
        }
        const uint32_t bytes = Load32(bytesAt), piece = pieces + i * kPieceBytes;
        Store32(file + kUnpacked, Load32(file + kUnpacked) + bytes);
        Store32(piece + 8, (Load32(piece + 8) & ~kCount) | (bytes & kCount));
        Store8(pieces + kFullPieces, Load8(pieces + kFullPieces) | bit);
    }
    return ctx.r3.u32;
})

// Writes the next piece of a packed file that has arrived, or ends the writing when all are written.
//   In:  r3 the file
// (name unconfirmed)
H3_REPLACE_INT(8221B438, packed_file_write_piece, {
    enum : uint32_t { kWrite = 4, kEnd = 8 };          // the writer's functions
    constexpr uint32_t kOrder = 0x1FFFC, kOnePiece = 4;  // bits 2 to 16 of the first word: which piece is written next
    const uint32_t file = ctx.r3.u32, pieces = file + kPieces;
    GuestFrame frame(ctx, base, 80);
    const uint32_t written = frame.Address(0), given = frame.Address(8);  // {where, +4 how many bytes}
    const auto Write = [&](uint32_t function, auto... arguments) {
        const uint32_t writer = Load32(file + kWriter);
        return True(CallMethod(ctx, base, writer, function, arguments...));
    };
    // What was written is a part of the fingerprint
    const auto AddToFingerprint = [&](uint32_t part) {
        if (Load8(file + kMakesFingerprint) != 0 && Load32(part + 4) != 0)
            Call(ctx, base, XeCryptShaUpdate, file, Load32(part), Load32(part + 4));
    };
    if (Call(ctx, base, vertex_stream_find, pieces) != kNone)
    {
        const uint32_t index = Call(ctx, base, vertex_stream_find, pieces), bit = ShiftBit(index), piece = pieces + index * kPieceBytes;
        Store32(written, 0);
        Store32(written + 4, 0);
        Store8(pieces + kFullPieces, Load8(pieces + kFullPieces) & ~bit);
        const uint32_t order = Load32(pieces);
        Store32(pieces, ((order + kOnePiece) & kOrder) | (order & ~kOrder));
        const uint32_t bytes = Load32(piece + 8) & kCount;
        Store32(given, Load32(piece + 12));
        Store32(given + 4, bytes);
        const bool wentWell = Write(kWrite, Whole{Load64(given)}, written);
        Store32(file + kWritten, Load32(file + kWritten) + bytes);
        Store8(pieces + kFullPieces, Load8(pieces + kFullPieces) & ~bit);
        Store8(pieces + kEmptyPieces, Load8(pieces + kEmptyPieces) | bit);
        if (wentWell)
            AddToFingerprint(written);
        else
            Store8(file + kHasFailed, 1);
        return ctx.r3.u32;
    }
    if (Load32(file + kWritten) < Load32(file + kAll))
        return ctx.r3.u32;  // more will come
    Store32(given, 0);
    Store32(given + 4, 0);
    if (Write(kEnd, given))
    {
        AddToFingerprint(given);
        Store8(file + kIsDone, 1);
    }
    else
        Store8(file + kHasFailed, 1);
    return ctx.r3.u32;
})

// Asks the console to read a piece of a file. The console calls back when the piece is there.
//   In:  r3 reader: {.., +4 the file, +8 where it begins, +12 how large it is, +16 what the console wants to know for each piece, 20 bytes, ..,
//                   +56 for each piece whether it is there, 16 bytes}
//        r4 memory: where to put it: its address in the upper half, how large it is in the lower one
//        r5 from: where in the file
//        r6 bytesAt: where to put how many bytes that will be
//        r7 index: which piece
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(8221B5D0, file_reader_read_piece, {
    constexpr uint32_t kCallback = 0x822865A8, kSectorBytes = 4096;
    const uint32_t reader = ctx.r3.u32, from = ctx.r5.u32, bytesAt = ctx.r6.u32, index = ctx.r7.u32;
    const uint32_t memoryAt = ctx.r1.u32 + 24;  // in the caller's part of the stack
    const uint64_t memory = ctx.r4.u64;
    GuestFrame frame(ctx, base, 48);
    Store64(memoryAt, memory);
    Store32(bytesAt, 0);
    if (from > Load32(reader + 12))
        return 0;
    // Discs are read in whole sectors
    const uint32_t room = Load32(memoryAt + 4);
    const auto Rest = [&] { return ((Load32(reader + 12) + kSectorBytes - 1) & ~(kSectorBytes - 1)) - from; };
    const uint32_t request = reader + 16 + index * 20, state = reader + 56 + index * 16;
    const uint32_t wanted = std::min(room, Rest());
    // What the console wants to know: where in the file, and what to hand on when it calls back
    Store32(request + 12, 0);
    Store32(request + 8, Load32(reader + 8) + from);
    Store32(request + 16, state);
    Store32(state + 12, wanted);
    h3::native::cseries::atomics::Barrier();
    h3::native::cseries::atomics::Exchange(base, state, 0);
    if (Call(ctx, base, ReadFileEx, Load32(reader + 4), Load32(memoryAt), std::min(room, Rest()), request, kCallback) == 0)
    {
        Call(ctx, base, get_last_error_thunk);
        return 0;
    }
    Store32(bytesAt, std::min(room, Load32(reader + 12) - from));
    return 1;
})

// Lets this thread sleep for some time, during which the console may call back for files that were read.
//   In:  r4 how long, in thousandths of a second
// (name unconfirmed)
H3_REPLACE_INT(8221B6E8, file_reader_wait, {
    return Call(ctx, base, SleepEx, ctx.r4.u32, 1u);
})

// The step of reading a packed file, as the thread for files does it: opens the source, reads and writes, and tells how it went.
//   In:  r4 work: {what is read (8 bytes), +8 the fingerprint that it must have, .., +28 where it is told to stop, +32 where to note how much
//                 is written, +36 where to note whether it went well, +40 1 if the fingerprint counts, +41 1 when open, .., +44 the source, ..,
//                 +132 the file, .., +268 what opens it}
//   Out: r3 = 1 when it has ended
// (name unconfirmed)
H3_REPLACE_INT(8221B788, packed_file_work_step, {
    const uint32_t work = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t opener = Load32(work + 268), file = work + 132, source = work + 44;
    bool couldNotOpen = false;
    // Open the source if that hasn't happened yet
    if (Load8(work + 41) == 0)
    {
        if (True(CallMethod(ctx, base, opener, 0, Whole{Load64(work)})))
            Store8(work + 41, 1);
        else
        {
            Store8(Load32(work + 36), 0);
            couldNotOpen = true;
        }
    }
    if (Load8(work + 41) == 0)
        return couldNotOpen ? 1 : 0;

    bool hasEnded = true;
    if (IsOver(file))
    {
        // Did it go well, and is it the right file?
        const bool wentWell = Load8(file + kIsDone) != 0 &&
                              (Load8(work + 40) == 0 || True(Call(ctx, base, content_check_signature, file, work + 8)));
        Store8(Load32(work + 36), wentWell ? 1 : 0);
    }
    else
    {
        // Go on, unless somebody wants it to stop
        const uint32_t stopAt = Load32(work + 28), stops = stopAt != 0 ? Load32(stopAt) : 0;
        h3::native::cseries::atomics::Barrier();
        if (stops == 0)
        {
            Call(ctx, base, packed_file_step, file, source);
            hasEnded = false;
        }
        else
        {
            Call(ctx, base, packed_file_wait_all, file, source);
            Store8(Load32(work + 36), 0);
        }
    }
    // Tell how much is written by now. It can be more than the file has, since it is written in whole pieces
    const uint32_t progress = Load32(work + 32);
    if (progress != 0 && (!IsOver(file) || Load8(file + kIsDone) != 0))
    {
        const uint32_t written = std::min(Load32(file + kWritten), Load32(file + kAll));
        h3::native::cseries::atomics::Barrier();
        h3::native::cseries::atomics::Exchange(base, progress, written);
    }
    return hasEnded ? 1 : 0;
})

// Gives the thread for files the work of reading a packed file.
//   In:  r3 importance: how important it is
//        r4 handle: the file
//        r5 from: where in it
//        r6 bytes: how many bytes
//        r7 fingerprint: the fingerprint that it must have, 20 bytes, or 0
//        r8 memory: the memory for the pieces: address and size
//        r9 writer: what takes the unpacked bytes
//        r10 to: where the result goes
//        on the stack: where to note whether it went well, where it is told to stop, where to note how much is written, and where to note
//        that it has ended
//   Out: r3 = the work's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8221B940, packed_file_begin, {
    constexpr uint32_t kReaderType = 0x8203E478, kStep = 0x8221B788, kDoWork = 0x821EDA88;
    constexpr uint32_t kFingerprintBytes = 20, kWorkBytes = 280, kAllBytes = 288, kMostPieces = 2;
    const uint32_t importance = ctx.r3.u32, handle = ctx.r4.u32, from = ctx.r5.u32, bytes = ctx.r6.u32, fingerprint = ctx.r7.u32;
    const uint32_t writer = ctx.r9.u32, caller = ctx.r1.u32;
    const Whole memory{ctx.r8.u64};
    const uint64_t to = ctx.r10.u64;
    GuestFrame frame(ctx, base, 688);
    const uint32_t noFingerprint = frame.Address(0), work = frame.Address(32), whole = frame.Address(320);
    const uint32_t reader = work + 44;
    Store64(work, to);
    // What the step needs, see packed_file_work_step. Without a fingerprint nothing is checked
    const uint32_t checks = fingerprint != 0 ? 1 : 0;
    if (checks == 0)
    {
        for (uint32_t i = 0; i < kFingerprintBytes; i += 4)
            Store32(noFingerprint + i, 0);
    }
    Call(ctx, base, memory_copy, work + 8, checks != 0 ? fingerprint : noFingerprint, kFingerprintBytes);
    Store8(work + 40, checks);
    Store8(work + 41, 0);
    // What it is read from: a part of a file
    Store32(reader + 4, handle);
    Store32(reader + 8, from);
    Store32(work + 28, Load32(caller + 92));
    Store32(reader + 12, bytes);
    Store32(reader, kReaderType);
    Store32(work + 32, Load32(caller + 100));
    Store32(work + 36, Load32(caller + 84));
    // No piece is there yet
    for (uint32_t i = 0; i < kMostPieces; ++i)
    {
        const uint32_t state = reader + 56 + i * 16;
        Store32(state, 0);
        h3::native::cseries::atomics::Barrier();
        h3::native::cseries::atomics::Exchange(base, state, 0);
    }
    Call(ctx, base, slot_table_initialize, work + 132, bytes, memory, writer, checks);
    // The work is copied when it is given away {what to call, +4 all of that, .., +286 how many bytes}
    Call(ctx, base, memory_fill, whole, 0u, kAllBytes);
    Store32(whole, kStep);
    Call(ctx, base, memory_copy, whole + 4, work, kWorkBytes);
    Store16(whole + 286, kWorkBytes);
    return Call(ctx, base, file_work_add, importance, whole, 0u, kDoWork, Load32(caller + 108), 1u);
})

// Notes that a code was used, given the address of the code.
//   In:  r3 the list; r4 where the code is
// (name unconfirmed)
H3_REPLACE_INT(8221CD60, used_code_add_at, {
    return Call(ctx, base, used_code_add, ctx.r3.u32, Load32(ctx.r4.u32), 1u);
})
