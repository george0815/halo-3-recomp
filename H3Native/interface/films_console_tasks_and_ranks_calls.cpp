// Functions for short films ("Bink"), for tasks that the console works on by itself, for the buttons of the controllers, and for the
// messages about new ranks.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82088880, async_tasks_update);
H3_GAME_FUNCTION(82160D00, texture_describe_copy);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821F5280, loading_progress_get);
H3_GAME_FUNCTION(8220E3E8, buttons_set_usual);
H3_GAME_FUNCTION(8220E860, system_tasks_dispose);
H3_GAME_FUNCTION(8220E9D0, async_task_poll_overlapped);
H3_GAME_FUNCTION(8220EAB0, async_task_complete);
H3_GAME_FUNCTION(8220ED20, memory_note_free_space);
H3_GAME_FUNCTION(8220EEE0, bink_stop_and_free);
H3_GAME_FUNCTION(8220F220, movie_end);
H3_GAME_FUNCTION(8220F328, movie_memory_take);
H3_GAME_FUNCTION(8220F4B8, memory_forget_piece);
H3_GAME_FUNCTION(8220FD78, movie_draw_at_right_size);  // movie_draw_picture
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(82210BE0, movie_take_state);
H3_GAME_FUNCTION(822110C8, file_upload_end);
H3_GAME_FUNCTION(82211288, file_upload_close_window);
H3_GAME_FUNCTION(822114B0, statistics_get_step);
H3_GAME_FUNCTION(82211560, user_get_experience);
H3_GAME_FUNCTION(822119C0, rank_message_must_wait);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(82285C70, memory_pool_new);
H3_GAME_FUNCTION(82285CD8, memory_pool_dispose);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(8239EBC8, keyboard_task_begin);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(8247D2F8, user_settings_set_grade);
H3_GAME_FUNCTION(8247D360, user_settings_set_rank);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
PPC_EXTERN_FUNC(sub_82589DD8);  // XGetOverlappedResult
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E3B0, GlobalMemoryStatus);
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259F738, XEnableScreenSaver);
H3_GAME_FUNCTION(826F34F0, XMPOverrideBackgroundMusic);
PPC_EXTERN_FUNC(sub_8259FA20);  // XGetOverlappedExtendedError
H3_GAME_FUNCTION(82710850, BinkSetMemory);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    namespace vars = h3::native::vars;  // this file has its own kMovieMemoryUser, so the names that it needs are taken one by one
    using vars::kAsyncTaskHelper, vars::kButtonLayouts, vars::kButtonSettings, vars::kButtonsReadTime, vars::kControllerWasThere,
        vars::kInputIsThere, vars::kMainMemory, vars::kMappingStatePart, vars::kMappingStatePlaces, vars::kMemoryLeft, vars::kMovie,
        vars::kMovieCantBeSkipped, vars::kMovieIsShown, vars::kMovieIsWanted, vars::kMovieLoudness, vars::kMovieMustStop, vars::kMovieOptions,
        vars::kMoviePictureIsFree, vars::kMovieRuns, vars::kMoviesAreReady, vars::kNetworkHelper, vars::kNextMovieIsKnown, vars::kRankTable,
        vars::kSharedHeap, vars::kSystemTasks, vars::kUserRanks, vars::kUserSettingsKept;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kMovieMemoryUser = 0x8296E774;  // tells the store of memory how much films want
    constexpr uint32_t kNextMovieOptions = 0x829E7AB0;  // how that film is to be played
    constexpr uint32_t kMayPreload = 0x829E7AB4;  // whether films may be loaded before they are wanted

    constexpr uint32_t kNoText = 0x820009C0;              // an empty text
    constexpr uint32_t kNextMoviePath = 0x829E79A4;       // the film that comes next: the path of its file (256 letters)
    constexpr uint32_t kNextMovieTag = 0x829E7AA4;        // or the film in the level
    constexpr uint32_t kNextMovieIsPreloaded = 0x829E7AAC;  // (byte) 1 if it is loaded before it is wanted
    constexpr uint32_t kMovieIsOver = 0x829E7AC4;         // 1 when its last picture was shown
    constexpr uint32_t kMovieBeginTime = 0x829E7988;
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file

    // How a short film is played
    enum MovieOptions : uint32_t
    {
        kNotesFreeMemory = 4,
        kMayBePreloaded = 0x80,      // it may be loaded before it is wanted
        kStaysWhenLoading = 0x100,   // it goes on while a level is loaded
        kFollowsGameTime = 0x200,    // it stops when the game stops
        kNoScreenSaver = 0x400,
        kIsPartOfLevel = 0x1000,     // it is shown on something in the level, not over the picture
        kOnlyIfPreloaded = 0x4000
    };

    bool MovieRuns() { return Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0; }

    // Notes for the 16 buttons of a controller that it isn't known when they were pressed
    void ForgetTimes(uint32_t controller)
    {
        constexpr uint32_t kButtons = 16, kButtonSize = 12;
        for (uint32_t i = 0; i < kButtons; ++i)
            Store8(kButtonLayouts + (controller << 8) + i * kButtonSize, kNone);
    }

    // What a rank with its grade is worth: its place in the order of all, or kNone
    uint32_t RankWorth(uint32_t rank, uint32_t grade)
    {
        constexpr uint32_t kRanks = 14, kGrades = 4;
        return rank < kRanks && grade < kGrades ? Load32(kRankTable + (rank * kGrades + grade) * 4) : kNone;
    }
}

// Calls the fifth function of the object that this one holds.
//   In:  r3 holder: the object; +4 the one it holds
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220DF38, rules_forward_question_4, {
    const uint32_t holder = ctx.r3.u32;
    const uint32_t held = Load32(holder + 4);
    return CallMethod(ctx, base, held, 16);
})

// Sets a bit in a long row of bits, and tells the object that belongs to it that something changes.
//   In:  r3 bits: the row; +8212 the object
//        r4 index: which bit, or kNone for none
// (name unconfirmed)
H3_REPLACE_INT(8220DF50, bits_set_and_tell, {
    const uint32_t bits = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (index == kNone)
        return bits;
    const uint32_t answer = CallMethod(ctx, base, Load32(bits + 8212), 8);
    const uint32_t number = uint16_t(index);
    const uint32_t word = bits + 4 + number / 32 * 4;
    Store32(word, Load32(word) | 1u << (number % 32));
    // At least one bit is set now
    Store8(bits + 8197, 1);
    return answer;
})

// Tells the object behind a row of bits that all changes are done, if there were some.
//   In:  r3 bits: the row; +8197 whether something changed, +8212 the object
// (name unconfirmed)
H3_REPLACE_INT(8220DFD0, bits_tell_changes, {
    const uint32_t bits = ctx.r3.u32;
    if (Load8(bits + 8197) == 0)
        return bits;
    const uint32_t held = Load32(bits + 8212);
    Store8(bits + 8197, 0);
    return CallMethod(ctx, base, held, 20);
})

// Does nothing.
H3_REPLACE_INT(8220DFFC, bits_do_nothing, {
    return ctx.r3.u32;
})

// Calls the fifth function of the object behind a row of bits.
//   In:  r3 bits: the row; +8212 the object
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220E018, bits_forward_question, {
    const uint32_t bits = ctx.r3.u32;
    const uint32_t held = Load32(bits + 8212);
    return CallMethod(ctx, base, held, 16);
})

// Sets two bytes of a button's entry to "none".
//   In:  r3 button: the entry
// (name unconfirmed)
H3_REPLACE_INT(8220E2B8, button_forget_times, {
    const uint32_t button = ctx.r3.u32;
    Store8(button + 9, kNone);
    Store8(button + 8, kNone);
    return ctx.r3.u32;
})

// Sets the buttons of all four controllers to the usual ones, and forgets when they were pressed.
//   Out: r3 = the time now
// (name unconfirmed)
H3_REPLACE_INT(8220E2C8, buttons_initialize, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kButtonsAreReady = 0x829E7978, kSettingsSize = 52;
    // Forget everything first
    Call(ctx, base, memory_fill, kButtonSettings, 0u, 1244u);
    for (uint32_t controller = 0; controller != kNone; controller = NextUser(controller))
    {
        Call(ctx, base, buttons_set_usual, kButtonSettings + controller * kSettingsSize);
        Store8(kControllerWasThere + controller, Load8(kInputIsThere + controller));
        ForgetTimes(controller);
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kButtonsReadTime, now);
    Store8(kButtonsAreReady, 1);
    return now;
})

// Clears everything about the buttons.
//   Out: r3 = the address of it
// (name unconfirmed)
H3_REPLACE_INT(8220E378, buttons_clear, {
    Call(ctx, base, memory_fill, kButtonSettings, 0u, 1244u);
    return kButtonSettings;
})

// Forgets for all controllers when each button was pressed.
// (name unconfirmed)
H3_REPLACE_INT(8220E390, buttons_forget_times, {
    for (uint32_t controller = 0; controller != kNone; controller = NextUser(controller))
        ForgetTimes(controller);
    return ctx.r3.u32;
})

// Fills in what each button does if the player has chosen nothing else.
//   In:  r3 settings: 40 bytes: two speeds for looking around, then one byte for each thing one can do
// (name unconfirmed)
H3_REPLACE_INT(8220E3E8, buttons_set_usual, {
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTurnSpeedSideways = 0x82035ACC, kTurnSpeedUp = 0x82035AD0;  // 120 and 60 degrees each second
    enum Button : uint8_t
    {
        kLeftTrigger, kRightTrigger, kUp, kDown, kLeft, kRight, kStart, kBack, kLeftStick, kRightStick, kA, kB, kX, kY, kLeftBumper, kRightBumper
    };
    // Which button belongs to each thing that one can do. What the later ones stand for isn't known for sure
    constexpr Button kUsual[28] = {
        kA,             // jump
        kLeftBumper,    // the other kind of grenade
        kY,             // the other weapon
        kRightBumper,   // reload, or take or use something
        kLeftBumper,    // the same for the weapon in the left hand
        kB,             // hit
        kX,             // use the equipment
        kLeftTrigger,   // throw a grenade
        kRightTrigger,  // fire
        kLeftTrigger,   // fire the weapon in the left hand
        kB, kStart, kBack,
        kLeftStick,     // crouch
        kRightStick,    // look closer
        kLeft, kRight, kUp, kA, kB, kDown, kUp, kLeft, kRight, kRightBumper, kLeftBumper, kUp, kA};
    const double turnSpeedUp = Real(kTurnSpeedUp);
    StoreFloat(settings, Real(kTurnSpeedSideways));
    StoreFloat(settings + 4, turnSpeedUp);
    // First no button does anything
    const uint32_t actions = settings + 8;
    for (uint32_t i = 0; i < 28; i += 4)
        Store32(actions + i, kNone);
    for (uint32_t i = 0; i < 28; ++i)
        Store8(actions + i, kUsual[i]);
    Store16(settings + 36, 0);
    Store8(settings + 38, 0);
    Store8(settings + 39, 0);
    return ctx.r3.u32;
})

// Tells whether a task of the console ended well, or still runs, without anything else to report.
//   In:  r4 state: 0 done, 997 still at work
//        r5 error: the console's number for an error
//        r6 more: a second one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220E550, task_result_is_plain, {
    const uint32_t state = ctx.r4.u32, error = ctx.r5.u32, more = ctx.r6.u32;
    if ((state == 0 || state == 997) && error == 0 && more == 0)
        return 1;
    return 0;
})

// Prepares the list of tasks that the console works on by itself, and their memory.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8220E580, async_xoverlapped_initialize, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFileName = 0x8203E1E0, kMemoryName = 0x82040CEC;  // "..\cseries\async_xoverlapped.cpp", "xoverlapped memory pool"
    constexpr uint32_t kMemorySize = 638848;
    Call(ctx, base, memory_fill, kSystemTasks, 0u, 2572u);
    const uint32_t memory = Call(ctx, base, memory_pool_new, kMemoryName, kMemorySize, 0u, kMainMemory);
    Store32(kSharedHeap, memory);
    if (memory != 0)
    {
        // Its pieces must stay where they are, because the console writes into them (the second mark: meaning unknown)
        Store8(memory + 60, 1);
        Store8(memory + 61, 1);
    }
    return Call(ctx, base, keyboard_task_begin, kFileName, 0u, 255u, 0u, 0u, 0u, 0u);
})

// Ends all these tasks and gives their memory back.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8220E618, async_xoverlapped_dispose, {
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, system_tasks_dispose);
    // The helper has memory from the pool, so it goes first
    if (const uint32_t helper = Load32(kAsyncTaskHelper); helper != 0)
    {
        CallMethod(ctx, base, helper, 0, 0u);
        Call(ctx, base, shared_heap_free, helper);
        Store32(kAsyncTaskHelper, 0);
    }
    // Now the pool itself, if there is one
    const uint32_t memory = Load32(kSharedHeap);
    if (memory == 0)
        return memory;
    const uint32_t answer = Call(ctx, base, memory_pool_dispose, memory);
    Store32(kSharedHeap, 0);
    return answer;
})

// Waits until a task of the console is done, and ends it.
//   In:  r3 the task
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220E938, async_task_wait, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = frame.Address(12), state = frame.Address(8), problem = frame.Address(4), more = frame.Address(0);
    // The place of a task that is over is empty. Another thread can end it as well
    while (Load32(task + 28) != 0)
    {
        if (True(Call(ctx, base, async_task_poll_overlapped, task, result, state, problem, more)))
            break;
        // Look after the other tasks meanwhile, and let other threads run
        Call(ctx, base, async_tasks_update);
        Call(ctx, base, SwitchToThread);
    }
    if (Load32(task + 28) == 0)
        return ctx.r3.u32;
    return Call(ctx, base, async_task_complete, task, Load32(result), Load32(state), Load32(problem), Load32(more));
})

// Asks whether a task of the console is done.
//   In:  r3 task: the task {28 bytes for the console, +28 the object behind it, +32 the console's first answer, +36 (byte) 1: given up}
//        r4 out: gets the result
//        r5 stateOut: gets the first answer
//        r6 faultOut: gets the number of a problem, 0 if all is well
//        r7 moreOut: gets more about the problem
//   Out: r3 = 1 if it is done
H3_REPLACE_INT(8220E9D0, async_task_poll_overlapped, {
    const uint32_t task = ctx.r3.u32, out = ctx.r4.u32, stateOut = ctx.r5.u32, faultOut = ctx.r6.u32, moreOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLastAskTime = 0x827E86C4, kHasAsked = 0x827E86C9;
    constexpr uint32_t kWaits = 1;                             // the object's state: the task hasn't begun yet
    constexpr uint32_t kIsPending = 997, kIsIncomplete = 996;  // the console's numbers for "not done yet"
    const uint32_t object = Load32(task + 28), firstAnswer = Load32(task + 32);
    Store32(out, 0);
    Store32(faultOut, 0);
    Store32(moreOut, 0);
    Store32(stateOut, firstAnswer);
    if (Load16(object + 6) == kWaits)
        return 0;
    // The console was done at once, or refused
    if (firstAnswer != kIsPending)
        return 1;
    const uint32_t now = Call(ctx, base, system_milliseconds);
    const uint32_t consoleState = Load32(task);
    Store8(kHasAsked, 1);
    Store32(kLastAskTime, now);
    if (consoleState == kIsPending)
        return 0;
    // Done: how did it go?
    const uint32_t problem = Call(ctx, base, sub_82589DD8, task, out, 0u);
    Store32(faultOut, problem);
    if (problem != 0 && problem != kIsIncomplete && problem != kIsPending)
        Store32(moreOut, Call(ctx, base, sub_8259FA20, task));
    return 1;
})

// Ends a task of the console: tells the object behind it whether it worked, and makes the place in the list free.
//   In:  r3 task: the task {28 bytes for the console, +28 the object behind it, +32 the console's first answer, +36 (byte) 1: given up}
//        r4 the result
//        r5 state: the console's first answer
//        r6 error: the number of a problem, or 0
//        r7 more: more about the problem
//   Out: r3 = what the object's last function leaves
H3_REPLACE_INT(8220EAB0, async_task_complete, {
    const uint32_t task = ctx.r3.u32, result = ctx.r4.u32, state = ctx.r5.u32, error = ctx.r6.u32, more = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    enum State : uint32_t { kWaits = 1, kRuns = 2, kEnds = 3, kHasWorked = 4, kHasFailed = 5 };  // the object's +6 (2 bytes)
    enum Function : uint32_t { kSuccess = 16, kFailure = 20, kComplete = 24, kDidItWork = 32 };  // the object's functions
    constexpr uint32_t kKeepsState = 2;   // a bit of its +4: the state is left alone this once
    constexpr uint32_t kGivenUp = 1223;  // the console's number for "somebody has given it up"
    const auto Object = [&] { return Load32(task + 28); };
    const auto IsGivenUp = [&] { return Load8(task + 36) != 0; };
    // A task that never began, or that was given up, hasn't worked. Else the object judges the answers
    const bool isGood = Load16(Object() + 6) != kWaits && !IsGivenUp()
        && True(CallMethod(ctx, base, Object(), kDidItWork, state, error, more, more));
    Store16(Object() + 6, kEnds);
    // Tell the object: it worked, or it didn't
    if (isGood)
        CallMethod(ctx, base, Object(), kSuccess, result);
    else
        CallMethod(ctx, base, Object(), kFailure, state, IsGivenUp() ? kGivenUp : error, more);
    const uint32_t answer = CallMethod(ctx, base, Object(), kComplete);
    // It can have begun something new by itself, or be gone
    if (const uint32_t object = Object(); object != 0)
    {
        if (const uint32_t bits = Load16(object + 4); (bits & kKeepsState) != 0)
            Store16(object + 4, bits & ~kKeepsState);
        else if (const uint32_t itsState = Load16(object + 6); itsState >= kWaits && itsState <= kEnds)
            Store16(object + 6, isGood ? kHasWorked : kHasFailed);
    }
    // The place is free again
    SetToZero(task, 40);
    return answer;
})

// Looks for the task that belongs to an object.
//   In:  r3 the object
//   Out: r3 = the task, or 0
H3_REPLACE_INT(8220EC38, async_task_find, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kTasks = 64, kTaskSize = 40;
    // (the original goes on to the end, so the last one counts)
    uint32_t task = 0;
    for (uint32_t i = 0; i < kTasks; ++i)
        if (Load32(kSystemTasks + i * kTaskSize + 28) == object)
            task = kSystemTasks + i * kTaskSize;
    return task;
})

// Calls the function that gives memory to a short film.
//   In:  r4 size: how much
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(8220ED10, forward_memory_for_movie, {
    const uint32_t size = ctx.r4.u32;
    return Call(ctx, base, movie_memory_take, size);
})

// Calls the function that takes memory back from a short film.
//   In:  r4 the memory
//   Out: r3 = what it leaves
// (name unconfirmed)
H3_REPLACE_INT(8220ED18, forward_memory_from_movie, {
    const uint32_t memory = ctx.r4.u32;
    return Call(ctx, base, memory_forget_piece, memory);
})

// Asks the console how much memory is free, and notes it.
//   Out: r3 = what the console's function leaves
H3_REPLACE_INT(8220ED20, memory_note_free_space, {
    GuestFrame frame(ctx, base, 48);
    // Windows' MEMORYSTATUS {its size, how full the memory is, how much there is, how much is free, ..}
    constexpr uint32_t kStatusSize = 32;
    const uint32_t status = frame.Address(0);
    SetToZero(status, kStatusSize);
    Store32(status, kStatusSize);
    const uint32_t answer = Call(ctx, base, GlobalMemoryStatus, status);
    Store32(kMemoryLeft, Load32(status + 12));
    return answer;
})

// Prepares the part for short films, and tells the film player with which functions it gets its memory.
//   Out: r3 = the address of the first of them
H3_REPLACE_INT(8220ED70, bink_initialize, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kStateName = 0x8203E228;  // "bink game state"
    constexpr uint32_t kStateFunctions = 0x827614D0, kMemoryTake = 0x8220F328, kMemoryForgetPiece = 0x8220F4B8;
    Store32(kMovieMemoryUser, vars::kMovieMemoryUser);
    // 8 bytes of the game state, so that a saved game knows about the film
    const uint32_t state = Call(ctx, base, movie_take_state, kStateFunctions, kStateName, 0u, 8u);
    Store32(state, 0);
    Store32(tls::kBinkGameState + Load32(ctx.r13.u32), state);
    Call(ctx, base, memory_fill, kMovieRuns, 0u, 1248u);
    // The player of the films ("Bink") takes and gives back memory with these two
    Call(ctx, base, BinkSetMemory, kMemoryTake, kMemoryForgetPiece);
    Store8(kMoviesAreReady, 1);
    return kMemoryTake;
})

// Ends the short film and the part for them.
//   In:  r3 first: only handed back
H3_REPLACE_INT(8220EE18, bink_dispose, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t answer = first;
    if (Load8(kMoviesAreReady) != 0)
    {
        Call(ctx, base, movie_end);
        // Begin with everything 0
        Call(ctx, base, memory_fill, kMovieRuns, 0u, 1248u);
        answer = kMovieRuns;
    }
    Store32(kMovieMemoryUser, 0);
    return answer;
})

// Ends a short film before another part of the level is used, if that is the first one.
//   In:  r3 first: given back
//        r4 bits: which parts of the level were there before
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8220EE78, bink_prepare_for_new_structure_bsp, {
    const uint32_t first = ctx.r3.u32, bits = ctx.r4.u32;
    // (only when no part of the level was there before)
    if (bits != 0 || !MovieRuns())
        return first;
    return Call(ctx, base, bink_stop_and_free);
})

// Does nothing.
H3_REPLACE_INT(8220EEB8, bink_do_nothing_1, {
    return ctx.r3.u32;
})

// Notes whether the main menu begins: only there films may be loaded before they are wanted.
//   In:  r3 stage: the kind of level
// (name unconfirmed)
H3_REPLACE_INT(8220EEC0, movie_note_level_stage, {
    const uint32_t stage = ctx.r3.u32;
    Store8(kMayPreload, ((stage - 1) == 0 ? 1u : 0u));
    return ctx.r3.u32;
})

// Clears a mark of the short films for a new level.
H3_REPLACE_INT(8220EF48, bink_initialize_for_new_map, {
    Store8(kMovieCantBeSkipped, 0);
    return ctx.r3.u32;
})

// Ends a short film with the level.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8220EF60, bink_dispose_from_old_map, {
    return Call(ctx, base, bink_stop_and_free);
})

// Tells whether a short film runs.
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8220EF68, movie_is_running, {
    return Load8(kMoviesAreReady) == 0 || Load8(kMovieRuns) == 0 ? 0 : 1;
})

// Draws the present picture of a short film, if one runs that belongs over the picture of the game.
//   In:  r3 first: given back
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220EF98, movie_draw, {
    const uint32_t first = ctx.r3.u32;
    // A film that is part of the level is drawn there
    if (!MovieRuns() || (Load32(kMovieOptions) & kIsPartOfLevel) != 0)
        return first;
    if (Load32(kMovieIsOver) != 0 || Load32(kMovieIsShown) != 0)
        return first;
    return Call(ctx, base, movie_draw_at_right_size);
})

// Does nothing.
H3_REPLACE_INT(8220F024, bink_do_nothing_2, {
    return ctx.r3.u32;
})

// Tells how much memory short films want in each kind of level: much in the menu (30 MB), some in kind 6 (9 MB), and none in the others.
//   In:  r4 stage: the kind of level (kLevelStage)
//        r5 out: gets {2 if they want some, else 0, how much}
H3_REPLACE_INT(8220F2D0, movie_get_wish, {
    const uint32_t stage = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kMenu = 1, kSixth = 6, kWantsSome = 2;
    const uint32_t size = stage == kMenu ? 0x1D00000 : stage == kSixth ? 0x8FFFE0 : 0;
    Store32(out, size != 0 ? kWantsSome : 0);
    Store32(out + 4, size);
    return ctx.r3.u32;
})

// Plays a short film that is part of the level. One that runs already ends first.
//   In:  r3 tag: the film
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82210130, play_bink_movie_from_tag, {
    const uint32_t tag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (MovieRuns())
        Call(ctx, base, movie_end);
    if (MovieRuns())
        return ctx.r3.u32;
    // Name it, without a file, and begin at once
    if (!True(Call(ctx, base, predict_bink_movie_from_tag, kNoText, tag, kIsPartOfLevel)))
        return 0;
    Call(ctx, base, film_begin_loading);
    Store32(kMovieIsWanted, 1);
    return Call(ctx, base, movie_begin, kIsPartOfLevel);
})

// Names the film that comes next, so that it can be loaded before it is wanted.
//   In:  r3 path: the path of its file, or an empty text
//        r4 tag: the film in the level, if it has no file
//        r5 options: how to play it
//   Out: r3 = 1 if it is the next one now, or was so already
H3_REPLACE_INT(82210208, predict_bink_movie_from_tag, {
    const uint32_t path = ctx.r3.u32, tag = ctx.r4.u32, options = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kPathSize = 256;
    // There is a next film already: is it the same? Those of a level are compared by their tag, others by their path
    if (Load32(kNextMovieIsKnown) != 0)
    {
        const bool isSame = (Load32(kNextMovieOptions) & kIsPartOfLevel) != 0 ? tag == Load32(kNextMovieTag)
                                                                              : Call(ctx, base, game_strncmp, kNextMoviePath, path, kPathSize) == 0;
        return isSame ? 1 : 0;
    }
    // Note it
    const uint32_t copy = frame.Address(0);
    Call(ctx, base, csstrncpy, copy, path, kPathSize);
    Store8(copy + kPathSize - 1, 0);
    Call(ctx, base, memory_copy, kNextMoviePath, copy, kPathSize);
    Store32(kNextMovieTag, tag);
    Store8(kNextMovieIsPreloaded, Load8(kMayPreload) != 0 && (options & kMayBePreloaded) != 0 ? 1 : 0);
    Store32(kNextMovieIsKnown, 1);
    Store32(kNextMovieOptions, options);
    return 1;
})

// Works out how much memory a part of a film's picture needs.
//   In:  r3 out: gets what the store of memory wants to know {where to put the address, how many, how much, how much rounded up, alignment}
//        r4 surface: the part of the picture
//        r5 entry: what is noted about it {1 if it is used, +4 gets its address, +8 how long a row is}
//        r6 isNeeded: 1 if it is used in any case
//   Out: r3 = out
// (name unconfirmed)
H3_REPLACE_INT(82210300, movie_describe_texture, {
    const uint32_t out = ctx.r3.u32, surface = ctx.r4.u32, entry = ctx.r5.u32, isNeeded = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kPageSize = 4096, kAlignment = 12;  // 2 ^ 12 = a page
    uint32_t size = 0;
    if (Load32(entry) == 0 && !True(isNeeded))
        Store32(entry + 8, 0);
    else
    {
        // The description {.., +8 how many rows, .., +20 how long each is, ..}
        const uint32_t description = frame.Address(0);
        Call(ctx, base, texture_describe_copy, surface, 0u, description);
        const uint32_t rowSize = Load32(description + 20);
        Store32(entry + 8, rowSize);
        size = Load32(description + 8) * rowSize;
    }
    Store32(out, entry + 4);
    Store32(out + 4, 1);
    Store32(out + 8, size);
    Store32(out + 12, size + kPageSize - 1);
    Store32(out + 16, kAlignment);
    return out;
})

// Begins to play the film that is open.
//   In:  r3 options: how to play it
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82210598, movie_begin, {
    const uint32_t options = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (Load8(kMoviesAreReady) == 0 || Load32(kMovie) == 0)
        return ctx.r3.u32;
    // Must it stop because a level is loaded?
    Store8(kMovieMustStop, (options & kStaysWhenLoading) == 0 && !True(Call(ctx, base, loading_progress_get, 0u)) ? 1 : 0);
    Store32(kMovieOptions, options);
    if ((options & kNotesFreeMemory) != 0)
    {
        // (the original does so twice, for two lines of a report that isn't written)
        Call(ctx, base, memory_note_free_space);
        Call(ctx, base, memory_note_free_space);
    }
    // Both pictures that it is unpacked into are free
    Store8(kMoviePictureIsFree, 1);
    Store8(kMoviePictureIsFree + 1, 1);
    Store32(TlsSlot(ctx, tls::kBinkGameState), kNone);
    StoreFloat(kMovieLoudness, Real(kOne));
    Store8(kMovieRuns, 1);
    // Films in the game follow its time, others the clock
    Store32(kMovieBeginTime, (options & kFollowsGameTime) != 0 ? Load32(TlsSlot(ctx, kGameTime) + 12) : Call(ctx, base, system_milliseconds));
    Call(ctx, base, XMPOverrideBackgroundMusic);
    if ((options & kNoScreenSaver) != 0)
        Call(ctx, base, XEnableScreenSaver, 0u);
    return Call(ctx, base, loading_progress_get, 0u);
})

// Names a film and begins it at once.
//   In:  r3 path: the path of its file
//        r4 tag: the film in the level, if it has no file
//        r5 options: how to play it
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822106B8, movie_play_with_options, {
    const uint32_t path = ctx.r3.u32, tag = ctx.r4.u32, options = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if ((options & kOnlyIfPreloaded) != 0 && Load8(kMayPreload) == 0)
        return path;
    // (another film can be the next one already)
    if (!True(Call(ctx, base, predict_bink_movie_from_tag, path, tag, options)))
        return 0;
    Call(ctx, base, film_begin_loading);
    Store32(kMovieIsWanted, 1);
    return Call(ctx, base, movie_begin, options);
})

// Takes a piece of the game state for short films.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82210BE0, movie_take_state, {
    constexpr uint32_t kGameStateSetTls608 = 0x8220ED00;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kBinkGameState, kGameStateSetTls608);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82210C80, movie_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, movie_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82210C98, movie_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kBinkGameState + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Lets the part for the services of the network work a bit.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82210D18, network_helper_update, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t helper = Load32(kNetworkHelper);
    if (helper == 0)
        return first;
    Call(ctx, base, file_upload_end, helper);
    return Call(ctx, base, file_upload_close_window, helper);
})

// Makes the part for the services of the network when a level of the kinds 3 and 5 begins.
//   In:  r3 stage: the kind of level (kLevelStage)
//   Out: r3 = nothing of use, 0 if there is no memory
// (name unconfirmed)
H3_REPLACE_INT(82210D60, network_helper_begin, {
    const uint32_t stage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSize = 3580, kWaitTime = 600;
    if (stage != 3 && stage != 5)
        return stage;
    // {a web address, .., +312 a request for a file, .., +1992 room for its answer (1024 bytes), +3016 user, +3020 1 while a file is sent, .., +3292
    // how long the next question waits, .., +3300 which stored file is sent, .., +3576 (byte) 1 while the window is open}
    const uint32_t helper = Call(ctx, base, physical_memory_take_piece, 4u, 0u, kSize, 0u);
    if (helper == 0)
    {
        Store32(kNetworkHelper, 0);
        return helper;
    }
    Call(ctx, base, network_address_initialize, helper);
    const uint32_t answer = Call(ctx, base, wanted_file_construct, helper + 312, helper + 1992, 1024u);
    Store32(helper + 312, kFileRequestFunctions);
    // Nothing runs yet
    Store32(helper + 3020, 0);
    Store8(helper + 3028, 0);
    Store32(helper + 3284, 0);
    Store32(helper + 3288, 0);
    Store32(helper + 3292, kWaitTime);
    Store32(helper + 3296, 0);
    Store32(kNetworkHelper, helper);
    Store32(helper + 3300, kNone);
    Store8(helper + 3576, 0);
    return answer;
})

// Throws the part for the services of the network away.
//   In:  r3 first: given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82210E28, network_helper_end, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t helper = Load32(kNetworkHelper);
    if (helper == 0)
        return first;
    // A request that still runs ends
    const uint32_t request = helper + 312;
    Store32(request, kFileRequestFunctions);
    const uint32_t answer = Call(ctx, base, wanted_file_end, request);
    Store32(kNetworkHelper, 0);
    return answer;
})

// Counts the letters of a text, but at most 1024.
//   In:  r3 the text
//   Out: r3 = how many
H3_REPLACE_INT(82211440, text_get_length_up_to_1024, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kMost = 1024;
    uint32_t length = 0;
    while (length < kMost && Load8(text + length) != 0)
        ++length;
    return length;
})

// Forgets which ranks the players have been told.
//   Out: r3 = the address of the list
// (name unconfirmed)
H3_REPLACE_INT(82211678, ranks_forget_known, {
    Call(ctx, base, memory_fill, kUserRanks, 0u, 64u);
    return kUserRanks;
})

// Looks whether a player has reached a new grade in their career, and shows them a message then.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82211690, ranks_tell_new_grade, {
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMessageFunctions = 0x8204E4DC;
    constexpr uint32_t kUserSize = 2512, kSettingsGrade = 192;  // in the settings: the grade that they know
    const uint32_t experience = frame.Address(16), newGrade = frame.Address(0);
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        // What was told to them already {their grade, their rank, its grade, (byte) 1 if that is known}
        const uint32_t told = kUserRanks + user * 16, settings = kUserSettingsKept + user * kUserSize;
        if (Load8(told + 12) == 0)
            continue;
        Call(ctx, base, user_get_experience, user, experience);
        const uint32_t grade = Call(ctx, base, statistics_get_step, experience);
        Store32(newGrade, grade);
        if (int32_t(grade) <= int32_t(Load32(told)) || True(Call(ctx, base, rank_message_must_wait)))
            continue;
        // Their stored settings don't know it either: it is really new
        if (int32_t(grade) > int32_t(Load32(settings + kSettingsGrade)))
        {
            // (without memory the message is left out)
            const uint32_t message = Call(ctx, base, menu_memory_allocate, 64u);
            if (message != 0)
            {
                Call(ctx, base, screen_request_construct, message, menu::kSpartanMilestoneDialog, user, 4u, menu::kTopMost);
                Store32(message + 60, grade);
                Store32(message, kMessageFunctions);
                Call(ctx, base, menu_message_post, message);
            }
            // The grades 2, 3 and 4 bring an achievement, too
            constexpr uint32_t kFirstAchievement = 31;
            if (grade >= 2 && grade <= 4)
                Call(ctx, base, user_unlock_achievement, user, kFirstAchievement + grade - 2, 1u);
            if (int32_t(grade) >= 0)
                Call(ctx, base, user_settings_set_grade, settings, grade, 1u);
        }
        // Remember the larger one
        const uint32_t larger = int32_t(grade) > int32_t(Load32(told)) ? newGrade : told;
        Store32(told, Load32(larger));
    }
    return ctx.r3.u32;
})

// Looks whether a player has reached a new rank, and shows them a message with the old and the new one then.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82211810, ranks_tell_new_rank, {
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kMessageFunctions = 0x82050CB0;
    constexpr uint32_t kUserSize = 2512, kSettingsRank = 196;  // in the settings: what the rank is worth that they know
    const uint32_t experience = frame.Address(0);
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        // What was told to them already {their grade, their rank, its grade, (byte) 1 if that is known}
        const uint32_t told = kUserRanks + user * 16, settings = kUserSettingsKept + user * kUserSize;
        if (Load8(told + 12) == 0)
            continue;
        Call(ctx, base, user_get_experience, user, experience);
        const uint32_t rank = Load32(experience), grade = Load32(experience + 4);
        const uint32_t worth = RankWorth(rank, grade);
        if (int32_t(worth) <= int32_t(RankWorth(Load32(told + 4), Load32(told + 8))) || True(Call(ctx, base, rank_message_must_wait)))
            continue;
        // Their stored settings don't know it either: it is really new
        if (int32_t(worth) > int32_t(Load32(settings + kSettingsRank)))
        {
            // (without memory the message is left out)
            const uint32_t message = Call(ctx, base, menu_memory_allocate, 76u);
            if (message != 0)
            {
                const uint32_t oldGrade = Load32(told + 8), oldRank = Load32(told + 4);
                Call(ctx, base, screen_request_construct, message, menu::kSpartanRankDialog, user, 4u, menu::kTopMost);
                Store32(message + 60, oldRank);
                Store32(message, kMessageFunctions);
                Store32(message + 64, oldGrade);
                Store32(message + 68, rank);
                Store32(message + 72, grade);
                Call(ctx, base, menu_message_post, message);
            }
            Call(ctx, base, user_settings_set_rank, settings, RankWorth(rank, grade), 1u);
        }
        Store32(told + 4, rank);
        Store32(told + 8, grade);
    }
    return ctx.r3.u32;
})
