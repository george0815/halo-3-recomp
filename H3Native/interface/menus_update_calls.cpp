// The menus' update in each frame, and reading a player's content list from the memory unit or hard disk.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82089778, menu_messages_find);
H3_GAME_FUNCTION(8208C028, menu_screen_choose);
H3_GAME_FUNCTION(8208C860, event_manager_get_input);
H3_GAME_FUNCTION(8208CA78, menu_messages_handle);
H3_GAME_FUNCTION(8208CCE8, loading_sound_fade_update);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(82282838, content_catalogue_ready);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(823B0CF0, session_set_peer_value);
H3_GAME_FUNCTION(82482250, menus_remove);
H3_GAME_FUNCTION(824827B8, widget_add_to_drawing_list);
H3_GAME_FUNCTION(82482C40, menu_messages_move_to_end);
H3_GAME_FUNCTION(82485EE8, screen_finish_loading);
H3_GAME_FUNCTION(82486030, window_dispose_finished);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248A608, widget_update_tree);
H3_GAME_FUNCTION(8248B310, widget_children_are_loaded);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kLockSize = 36;
    constexpr uint32_t kMenuMemoryLock = 19, kMenuLock = 37;
    constexpr uint32_t kMenuSlot = 244;

    void TakeLock(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t lock = kLocks + which * kLockSize;
        Call(ctx, base, __imp__RtlEnterCriticalSection, lock + 12);
        atomics::Exchange(base, lock + 4, TlsSlot(ctx, tls::kThreadIndex));
        atomics::Add(base, lock + 8, 1);
    }

    // Gives back the memory of a part of the menus. In front of each piece of memory: {its size, .., +8 the next piece, +12 the one before}
    void FreeMenuMemory(PPCContext& ctx, uint8_t* base, uint32_t part)
    {
        TakeLock(ctx, base, kMenuMemoryLock);
        const uint32_t heap = Load32(kMenuMemory), offset = part - heap - 16, piece = offset != 0 ? heap + offset : 0;
        Store32(heap + 44, Load32(piece) + Load32(heap + 44));
        const uint32_t before = Load32(piece + 12);
        Store32(before != 0 ? heap + before + 8 : heap + 52, Load32(piece + 8));
        const uint32_t next = Load32(piece + 8);
        Store32(next != 0 ? heap + next + 12 : heap + 56, Load32(piece + 12));
        atomics::Add(base, kLocks + kMenuMemoryLock * kLockSize + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kLocks + kMenuMemoryLock * kLockSize + 12);
    }

    // Is there a network session that is far enough (state 4 or more) and has something in this field?
    bool SessionHasSomething()
    {
        constexpr uint32_t kState = 0x679F8, kPart = 0x4F08;
        if (Load8(kLifeCycle) == 0)
            return false;
        const uint32_t session = Load32(kPartySession), part = session + kPart;
        if (Load32(session + kState) < 4 || (Load32(part + 0x62960) & 1) == 0)
            return false;
        return Load32(part + 0x62938 + 44) != 0;
    }
}

// Reads the list of what a player has stored, in the background, when somebody asked for it.
//   In:  r3 the player's options {which player, +4 the list {.., +60 how many entries}, .., +656 number of the work that runs or -1, +660 (bool) it
//        is done, +664 bits: 1 it is asked for, 2 it is finished}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208AA78, user_content_list_update, {
    enum : uint32_t { kAskedFor = 1, kFinished = 2 };
    constexpr uint32_t kOptionsSize = 672, kIsNotZero = 0x82084F90, kReadStep = 0x82285818;
    constexpr uint32_t kDetailsSize = 288, kCallAgain = 3, kUrgency = 8;
    const uint32_t options = ctx.r3.u32, work = options + 656, isDone = options + 660, bits = options + 664;
    GuestFrame frame(ctx, base, 336);
    if ((Load32(bits) & kAskedFor) != 0)
    {
        Store32(bits, Load32(bits) & ~kAskedFor);
        if (Load32(work) != kNone)
        {
            // First wait until the work from before is done
            Call(ctx, base, wait_until_done, isDone, kIsNotZero, 0u, 1u, 0u, 0u);
            atomics::Barrier();
            atomics::Exchange(base, isDone, kNone);
        }
        if (True(Call(ctx, base, content_catalogue_ready, options)) && int32_t(Load32(Load32(options + 4) + 60)) > 0)
        {
            atomics::Barrier();
            atomics::Exchange(base, isDone, 0);
            // {which step, which player, the first entry, ..}
            const uint32_t details = frame.Address(0), player = Load32(options);
            Store32(details, 0);
            Call(ctx, base, memory_fill, details + 12, 0u, kDetailsSize - 12);
            Store32(details + 4, player);
            Store32(details + 8, Call(ctx, base, content_catalogue_first, kStoredFiles + player * kOptionsSize));
            atomics::Barrier();
            atomics::Exchange(base, isDone, 0);
            const uint32_t number = Call(ctx, base, file_work_add, kCallAgain, details, kUrgency, kReadStep, isDone, 1u);
            Store32(work, number);
            if (number == kNone)
                Store32(bits, Load32(bits) | kAskedFor);  // no place in the list of work: try again next time
        }
        else
            Store32(bits, Load32(bits) | kFinished);
    }
    if (Load32(work) != kNone)
    {
        const uint32_t state = Load32(isDone);
        atomics::Barrier();
        // The work is done: this is noted, and the next one may begin
        if (state == 1)
        {
            atomics::Barrier();
            atomics::Exchange(base, isDone, 0);
            Store32(work, kNone);
            Store32(bits, Load32(bits) | kFinished);
        }
    }
    return ctx.r3.u32;
})

// Updates the menus in each frame: gives them the presses of buttons, loads and updates their windows, collects what is to be drawn, and removes
// windows that are closed.
//   In:  r3 the manager {.., +4 when it was updated last, +8 five groups of up to ten windows, .., +208 how many are in each group, .., +228 for each
//        group what is passed on for drawing, 8 bytes, .., +268 for each controller since how many frames nothing was pressed, .., +288 how much the
//        sound is faded out, .., +293 (bool) it stays faded out}; r4 time now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208B958, menus_update, {
    constexpr uint32_t kScreenChoice = 0x827C341C, kAnyController = 255, kControllers = 4;
    constexpr uint32_t kGroups = 5, kMostWindows = 10, kCompareLayers = 0x824829C0;
    enum : uint32_t { kDelete = 0, kIsVisible = 48, kUpdate = 92, kAfterUpdate = 96, kHandleEvent = 160, kIsClosed = 188 };  // functions
    const uint32_t manager = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const auto CallOwn = [&](uint32_t what, uint32_t function, auto... arguments) {
        return CallMethod(ctx, base, what, function, arguments...);
    };
    const auto WindowAt = [&](uint32_t group, uint32_t i) { return manager + 8 + (group * kMostWindows + i) * 4; };
    // Other threads can add and remove windows, so how many there are is looked up each time
    const auto IsWindow = [&](uint32_t group, uint32_t i) {
        const int32_t count = int32_t(Load32(manager + 208 + group * 4));
        atomics::Barrier();
        return int32_t(i) < count;
    };

    const uint32_t game = TlsSlot(ctx, kGame);
    if (game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0))
    {
        Call(ctx, base, menu_screen_choose, kScreenChoice);
        for (uint32_t i = 0; i < kControllers; ++i)
        {
            const uint32_t idle = manager + 268 + i * 4;
            const bool wasPressed = Call(ctx, base, event_manager_get_input, manager, i, 0u) != 0;
            Store32(idle, wasPressed ? 0 : Load32(idle) + 1);
        }

        // Messages for the windows. One that a window used is removed
        const uint32_t next = frame.Address(4);
        for (uint32_t group = 0; group < kGroups; ++group)
            for (uint32_t i = 0; IsWindow(group, i); ++i)
            {
                const auto Find = [&](uint32_t window) {
                    return True(Call(ctx, base, menu_messages_find, Load32(window + 64), kAnyController, group, next));
                };
                Store32(next, 0);
                bool isMore = Find(Load32(WindowAt(group, i)));
                while (isMore)
                {
                    const uint32_t message = Load32(next), window = Load32(WindowAt(group, i));
                    Store32(next, message);
                    isMore = Find(window);
                    if (True(CallOwn(window, kHandleEvent, message)))
                    {
                        Call(ctx, base, menu_messages_move_to_end, message);
                        CallOwn(message, kDelete, 0u);
                        FreeMenuMemory(ctx, base, message);
                    }
                }
            }
        Call(ctx, base, menu_messages_handle);

        for (uint32_t group = 0; group < kGroups; ++group)
            for (uint32_t i = 0; IsWindow(group, i); ++i)
            {
                const uint32_t at = WindowAt(group, i);
                // A closed one gets nothing any more and goes away below
                if (True(CallOwn(Load32(at), kIsClosed)))
                    continue;
                Call(ctx, base, screen_finish_loading, Load32(at));
                CallOwn(Load32(at), kUpdate, now);
                Call(ctx, base, window_dispose_finished, Load32(at));
            }

        // Animations, and the list of what is to be drawn, from back to front
        const uint32_t hasLock = frame.Address(0);
        for (uint32_t group = 0; group < kGroups; ++group)
            for (uint32_t i = 0; IsWindow(group, i); ++i)
            {
                const uint32_t at = WindowAt(group, i), forDrawing = manager + 228 + group * 8;
                Store8(hasLock, 0);
                if (TlsSlot(ctx, tls::kFontCache) == 0)
                {
                    TakeLock(ctx, base, kMenuLock);
                    Store32(Load32(ctx.r13.u32) + kMenuSlot, kLettersInPicture);
                    Store8(hasLock, 1);
                }
                Call(ctx, base, widget_update_tree, Load32(at), now);
                CallOwn(Load32(at), kAfterUpdate, now);
                const uint32_t window = Load32(at), list = window + 620;
                // This window has a list of its own: fill it anew, then sort it by the layers
                if (Load32(list) != 0)
                {
                    const uint32_t count = list + 6156, controller = Call(ctx, base, widget_get_controller, window);
                    Store32(list + 8, 0);
                    Store32(count, 0);
                    for (uint32_t k = 0; k < 8; k += 2)
                        Store16(list + 6160 + k, Load16(forDrawing + k));
                    // (An empty list also takes away what was drawn before)
                    if (True(CallOwn(window, kIsVisible, 0u)))
                        Call(ctx, base, widget_add_to_drawing_list, forDrawing, window, list, controller);
                    if (int32_t(Load32(count)) > 0)
                        Call(ctx, base, crt_sort, list + 12, Load32(count), 16u, kCompareLayers);
                }
                Call(ctx, base, font_lock_release, hasLock);
            }

        // Removes windows that are finished, one in each group, until there is none any more
        bool wasRemoved = true;
        while (wasRemoved)
        {
            wasRemoved = false;
            for (uint32_t group = 0; group < kGroups; ++group)
                for (uint32_t i = 0; IsWindow(group, i); ++i)
                    if (True(Call(ctx, base, widget_children_are_loaded, Load32(WindowAt(group, i)))))
                    {
                        Call(ctx, base, menus_remove, manager, Load32(WindowAt(group, i)));
                        wasRemoved = true;
                        break;
                    }
        }
        Call(ctx, base, loading_sound_fade_update, manager, now);
    }

    // The sound may come back when the network session has nothing more to do
    if (Load8(manager + 293) != 0 && Real(manager + 288) == Real(kOne) && !SessionHasSomething())
        if (!True(Call(ctx, base, session_set_peer_value, 1u, kNone)))
            Store8(manager + 293, 0);
    Store32(manager + 4, now);
    return ctx.r3.u32;
})
