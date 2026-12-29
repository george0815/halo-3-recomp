// Boxes with messages over the menus, one step of the films with sound (videos), and small questions for the console's system and the network.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <array>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(8208C580, users_count);
H3_GAME_FUNCTION(8208D1F0, overlapped_work_state_get);
H3_GAME_FUNCTION(8208D360, notifications_drop_stale);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8208D7F8, windows_find_by_user);
H3_GAME_FUNCTION(8208D8E8, alert_box_find);
H3_GAME_FUNCTION(8208E4C0, video_begin);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(820928B0, controllers_get_active_mask);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82093780, life_cycle_show_group_news);
H3_GAME_FUNCTION(82093A80, session_leave_step);
H3_GAME_FUNCTION(82093E28, life_cycle_end_countdown);
H3_GAME_FUNCTION(82093F18, life_cycle_sessions_are_ready);
H3_GAME_FUNCTION(82094020, life_cycle_settings_are_ready);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82101DB0, set_last_error_from_status);
H3_GAME_FUNCTION(8220F130, film_stop);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210510, film_take_description);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(82210730, film_step);
H3_GAME_FUNCTION(823A7200, network_settings_get_text);
H3_GAME_FUNCTION(823DD420, life_cycle_change_state);
H3_GAME_FUNCTION(8243CDB8, gathering_state_fill);
H3_GAME_FUNCTION(824825A8, menu_screen_get_behind);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(824C0E18, alert_find_message);
PPC_EXTERN_FUNC(sub_82582CF0);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
PPC_EXTERN_FUNC(__imp__NetDll_WSAGetLastError);
PPC_EXTERN_FUNC(__imp__NetDll_XNetGetTitleXnAddr);
PPC_EXTERN_FUNC(__imp__NetDll_recvfrom);
PPC_EXTERN_FUNC(__imp__XMsgInProcessCall);
PPC_EXTERN_FUNC(__imp__XexGetModuleHandle);
PPC_EXTERN_FUNC(__imp__XexGetModuleSection);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // Numbers of the names gui_alert_nonblocking, gui_alert_toast, gui_alert_ingame_full and gui_alert_ingame_split
    constexpr uint32_t kNotBlocking = 0x1009D, kToast = 0x1009E, kInGameFull = 0x1009F, kInGameSplit = menu::kGuiAlertIngameSplit;

    // The window in front in one of the groups, or 0
    uint32_t FrontWindow(uint32_t group)
    {
        const uint32_t count = kMenus + 208 + group * 4;
        const bool isAny = int32_t(Load32(count)) > 0;
        atomics::Barrier();
        return isAny ? Load32(kMenus + 4 + (group * 10 + Load32(count)) * 4) : 0;
    }
}

// Shows the messages that wait as boxes over the menus: one for each player, and one for all together. A box that shows something older is
// closed.
//   In:  r3 messages: the messages (32 of 1,060 bytes): {(byte) in use, .., +8 number, .., +28 for which player, .., +1056 (byte) blocks
//          the rest}; +33920 whether a window of the console was open the last time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208CED8, alert_boxes_update, {
    constexpr uint32_t kMessages = 32, kMessageSize = 1060, kCompare = 0x82494990, kEverybody = 255;
    constexpr uint32_t kPlaces = 5, kForAll = 4, kClose = 192, kBoxSize = 1120, kBoxFunctions = 0x8204E49C;
    const uint32_t messages = ctx.r3.u32, stateBefore = messages + 33920;
    GuestFrame frame(ctx, base, 160);
    const uint32_t openedBy = frame.Address(0);
    const uint32_t state = Call(ctx, base, overlapped_work_state_get, openedBy);
    const bool isConsoleOpen = state == 1;
    Call(ctx, base, notifications_drop_stale, messages);
    Call(ctx, base, crt_sort, messages, kMessages, kMessageSize, kCompare);

    // Which message is to be shown at each place, and in which kind of box
    std::array<uint32_t, kPlaces> wanted{}, boxes{};
    const auto IsNotBlocking = [](uint32_t message) { return message != 0 && Load8(message + 1056) == 0; };
    if (isConsoleOpen)
    {
        // Something of the console is in front: only one box, for the player who opened it
        const uint32_t player = Load32(openedBy);
        for (uint32_t i = 0; i < kMessages && wanted[kForAll] == 0; ++i)
        {
            const uint32_t message = messages + i * kMessageSize;
            if (Load8(message) == 0)
                continue;
            if (const uint32_t whose = Load32(message + 28); player == kEverybody || whose == kEverybody || whose == player)
                wanted[kForAll] = message;
        }
        boxes[kForAll] = IsNotBlocking(wanted[kForAll]) ? kNotBlocking : kToast;
    }
    else
        for (uint32_t i = 0; i < kPlaces; ++i)
        {
            wanted[i] = Call(ctx, base, windows_find_by_user, messages, i);
            if (i == kForAll)
                boxes[i] = IsNotBlocking(wanted[i]) ? kNotBlocking : kInGameFull;
            else
                boxes[i] = Call(ctx, base, users_count) < 2 ? kInGameFull : kInGameSplit;  // is the picture divided?
        }

    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        // Is the box that is there now still the right one?
        const uint32_t message = wanted[i], shown = Call(ctx, base, alert_box_find, i);
        bool mustReplace = Load32(stateBefore) != state;
        if (message != 0 && shown != 0)
        {
            const int32_t number = int32_t(Load32(message + 8));
            const uint32_t before = Call(ctx, base, alert_find_message, shown);
            mustReplace |= number > (before != 0 ? int32_t(Load32(before + 8)) : 0);
        }
        mustReplace |= FrontWindow(i) != shown;
        if (shown != 0 && mustReplace)
            CallMethod(ctx, base, shown, kClose, 0u, 1u);
        if (message == 0 || (shown != 0 && !mustReplace))
            continue;
        // Take memory for it; without memory it is left out
        const uint32_t box = Call(ctx, base, menu_memory_allocate, kBoxSize);
        if (box == 0)
            continue;
        Call(ctx, base, screen_request_construct, box, boxes[i], Load32(message + 28), i, menu::kTopMost);
        Store32(box, kBoxFunctions);
        Call(ctx, base, memory_copy, box + 60, message, kMessageSize);
        Call(ctx, base, menu_message_post, box);
    }
    Store32(stateBefore, state);
    return ctx.r3.u32;
})

// Finds the box with a message that is in front in one of the groups of windows.
//   In:  r3 the group
//   Out: r3 = the window, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208D8E8, alert_box_find, {
    const uint32_t group = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t window = FrontWindow(group); window != 0; window = Call(ctx, base, menu_screen_get_behind, kMenus, group, window))
        if (const uint32_t name = Load32(window + 64); name == kNotBlocking || name == kToast || name == kInGameFull || name == kInGameSplit)
            return window;
    return 0;
})

// Asks the part of the console's system that plays the player's own music who decides about the music now.
//   In:  r3 client: always 2 (the game)
//        r4 controllerAt: gets 0 if the game itself decides
//        r5 isLockedAt: gets 1 if that can't be changed
//   Out: r3 = 0, or the number of the error
// (name unconfirmed)
H3_REPLACE_INT(8208E310, XMPGetPlaybackController, {
    constexpr uint32_t kMusicPlayer = 250, kMessage = 0x7001B, kFunctionFailed = 1627;
    constexpr uint32_t kFacility = 0x1FFF0000, kUsualErrors = 0x70000;
    const uint32_t client = ctx.r3.u32, controllerAt = ctx.r4.u32, isLockedAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t message = frame.Address(0);
    // The question names the places for both answers
    Store32(message + 4, controllerAt);
    Store32(message, client);
    Store32(message + 8, isLockedAt);
    const uint32_t result = Call(ctx, base, __imp__XMsgInProcessCall, kMusicPlayer, kMessage, message, 0u);
    // It worked. Errors of the system's usual kind are given in their short form
    if (int32_t(result) >= 0)
        return 0;
    return (result & kFacility) == kUsualErrors ? result & 0xFFFF : kFunctionFailed;
})

// One step of the films with sound, such as those between two missions: starts one that was asked for, and shows the next picture.
//   In:  nothing. Only the game's main thread does something
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208E388, video_update, {
    constexpr uint32_t kMainThread = 1;
    constexpr uint32_t kFinishedPicture = 0x829E7D38;  // the number of a picture that is not used any more, -1 for none
    constexpr uint32_t kOnePictureForAll = 0x100, kPictureNow = 0x829E7CB0;
    if (Load32(kThreadsRun) != 0 && TlsSlot(ctx, tls::kThreadIndex) != kMainThread)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t order = frame.Address(0);  // the video that was asked for {its name, .., +268 bits}
    Store8(order, 0);
    atomics::Barrier();
    if (const uint32_t finished = atomics::Exchange(base, kFinishedPicture, kNone); finished != kNone)
    {
        const uint32_t now = (Load32(kMovieOptions) & kOnePictureForAll) != 0 ? Load32(kPictureNow) : Load32(TlsSlot(ctx, tls::kBinkGameState));
        if (finished != now && finished < 2)
            Store8(kMoviePictureIsFree + finished, 1);
    }
    if (True(Call(ctx, base, film_take_description, kMoviePlayer, order)))
    {
        if (!True(Call(ctx, base, video_begin, kMoviePlayer, order)))
        {
            Store32(kNextMovieIsKnown, 0);
            Call(ctx, base, film_stop);
        }
        Call(ctx, base, movie_begin, Load32(order + 268));
    }
    Call(ctx, base, film_begin_loading);
    return Call(ctx, base, film_step);
})

// Receives a packet from the network.
//   In:  r3 the connection; r4 where to put it; r5 how much room; r6 bits; r7 where to put who sent it; r8 how much room for that
//   Out: r3 = how many bytes, or -1
// (name unconfirmed)
H3_REPLACE_INT(8208F290, network_receive_from, {
    constexpr uint32_t kCaller = 1;  // the game itself, not the system
    return Call(ctx, base, __imp__NetDll_recvfrom, kCaller, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32);
})

// Gives the number of the network's last error.
//   In:  nothing
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8208F2B0, network_get_last_error, { return Call(ctx, base, __imp__NetDll_WSAGetLastError); })

// Asks for this console's own network address.
//   In:  r3 where to put it
//   Out: r3 = bits that say how it was got, 0 while it isn't known yet
// (name unconfirmed)
H3_REPLACE_INT(8208F688, network_get_own_address, {
    constexpr uint32_t kCaller = 1;
    return Call(ctx, base, __imp__NetDll_XNetGetTitleXnAddr, kCaller, ctx.r3.u32);
})

// Looks after the file with the network's settings ("network_configuration_125.bin"): asks for it again when that is necessary, and takes the new
// settings over when it has arrived.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208F698, network_settings_update, {
    constexpr uint32_t kSeenCount = 0x831DB094, kFileName = 0x820451F4, kVersion = 125, kRetryTime = 600;
    constexpr uint32_t kJob = 0x8279E228, kJobStep = kJob + 1676, kSeenStep = kJob + 9608;  // getting the file; how often something changed
    constexpr uint32_t kUseBuiltIn = kJob + 9604, kHasSettings = kJob + 9605, kSettingsSize = 5704;
    enum : uint32_t { kNotWanted = 0, kIsWorking = 1, kHasFile = 2, kFailed = 3, kNotThere = 4 };  // how it stands with the file
    GuestFrame frame(ctx, base, 320);
    if (const uint32_t count = Load32(kNetworkFilesVersion); Load32(kSeenCount) != count)
    {
        Store32(kSeenCount, count);
        const uint32_t order = frame.Address(16);  // {the file's name, 256 letters, +256, +260 (bool) also from the network, +264 the time, +268}
        Store8(order, 0);
        Store32(order + 256, 0);
        Store32(order + 260, 0);
        Store32(order + 268, 0);
        Store32(order + 264, kRetryTime);
        Call(ctx, base, storage_format_path, order);
        Call(ctx, base, text_print_more_256, order, kFileName, kVersion);
        Store32(order + 268, 0);
        Store32(order + 260, 1);
        Call(ctx, base, wanted_file_set, kJob, order);
    }
    Call(ctx, base, wanted_file_step, kJob);
    if (Load32(kSeenStep) == Load32(kJobStep))
        return ctx.r3.u32;

    const uint32_t file = frame.Address(0), size = frame.Address(4);
    const uint32_t state = Call(ctx, base, network_settings_get_text, kJob, file, size);
    if (state > kNotThere || state == kIsWorking)
        return ctx.r3.u32;
    if (const uint32_t settings = state == kHasFile ? Load32(file) : 0; settings != 0)
    {
        Call(ctx, base, memory_copy, kNetworkSettings, settings, kSettingsSize);
        Store8(kUseBuiltIn, 0);
        Store8(kHasSettings, 1);
    }
    else
        Store8(kUseBuiltIn, 1);
    Store32(kSeenStep, Load32(kJobStep));
    return ctx.r3.u32;
})

// Finds one of the programs that are loaded now, by its name.
//   In:  r3 the name
//   Out: r3 = its handle, or 0
// (name unconfirmed)
H3_REPLACE_INT(820900C8, module_find, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t handle = frame.Address(0), result = Call(ctx, base, __imp__XexGetModuleHandle, ctx.r3.u32, handle);
    if (int32_t(result) >= 0)
        return Load32(handle);
    Call(ctx, base, set_last_error_from_status, result);  // notes the error
    return 0;
})

// Finds a part of a loaded program, such as a file that was put into it.
//   In:  r3 the program's handle; r4 the part's name; r5 where to put the address; r6 where to put the size
//   Out: r3 (bool) it is there
// (name unconfirmed)
H3_REPLACE_INT(82090108, module_find_section, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, __imp__XexGetModuleSection, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
    if (int32_t(result) >= 0)
        return 1;
    Call(ctx, base, sub_82582CF0, result);  // notes the error
    return 0;
})

// Is anybody signed in at this console, or is it still being looked for who is?
//   Out: r3 = 1 or 0 (1 byte)
// (name unconfirmed)
H3_REPLACE_INT(82092850, controllers_are_any_active, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t isAny = Call(ctx, base, controllers_get_active_mask, frame.Address(0));
    bool isWaiting = false;
    // The search runs on another thread, which notes when it is done
    if (Load32(kLevelsTask) != kNone)
    {
        const uint32_t isDone = Load32(kLevelsTaskIsDone);
        atomics::Barrier();
        isWaiting = isDone == 0;
    }
    return (isAny | (isWaiting ? 1 : 0)) & 0xFF;
})

// One step of what the players of a group do together: menu, lobby, starting, playing, and so on. Goes to the next state when that is asked for.
//   In:  r3 {which state, +4 the states {functions, ..}, .., +96 (bool) another state is wanted, +100 which one, +104 how many bytes it is given,
//        +108 at most 16 of them, .., +128 the search for a match {(bool) in use, ..}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82093650, life_cycle_update, {
    enum : uint32_t { kStep = 0, kCheck = 4 };   // functions of a state
    enum : uint32_t { kGiveUp = 0, kGoOn = 1 };  // what the check says
    const uint32_t cycle = ctx.r3.u32, isWanted = cycle + 96, search = cycle + 128;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_show_group_news, cycle);
    if (Load8(search) == 0)
        ctx.r3.u64 = search;
    else
        Call(ctx, base, gathering_state_fill, search);
    if (Load8(isWanted) != 0)
    {
        const uint32_t size = Load32(cycle + 104);
        Store8(isWanted, 0);
        Call(ctx, base, life_cycle_change_state, cycle, Load32(cycle + 100), size, int32_t(size) > 0 ? cycle + 108 : 0);
    }

    // Each of these can ask for another state
    if (Load8(isWanted) == 0)
        Call(ctx, base, session_leave_step, cycle);
    if (Load8(isWanted) == 0)
        Call(ctx, base, life_cycle_end_countdown, cycle);
    if (Load8(isWanted) != 0 || !True(Call(ctx, base, life_cycle_sessions_are_ready, cycle)))
        return ctx.r3.u32;
    const uint32_t state = Load32(cycle + 4 + Load32(cycle) * 4);
    const uint32_t answer = CallMethod(ctx, base, state, kCheck);
    if (answer == kGiveUp)
        Call(ctx, base, life_cycle_change_state, cycle, 0u, 0u, 0u);
    else if (answer == kGoOn && True(Call(ctx, base, life_cycle_settings_are_ready, cycle)))
        CallMethod(ctx, base, state, kStep);
    return ctx.r3.u32;
})
