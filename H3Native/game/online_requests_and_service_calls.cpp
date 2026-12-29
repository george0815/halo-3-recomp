// Asking for another player's game or service record, files that wait to be sent, and the connection to the game's own service on the internet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(82096B40, any_controller_present);
H3_GAME_FUNCTION(82096BB8, online_service_connect_update);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A3610, server_connections_clear);
H3_GAME_FUNCTION(823A3668, servers_reset);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C82D0, match_description_unpack);
H3_GAME_FUNCTION(823D29F8, session_by_id_search_get_state);
H3_GAME_FUNCTION(823D2BB8, session_search_translate_results);
H3_GAME_FUNCTION(823D2F40, connections_measure_begin);
H3_GAME_FUNCTION(823D3088, connections_measure_end);
H3_GAME_FUNCTION(823D30F0, connections_measure_is_done);
H3_GAME_FUNCTION(823D3160, socket_part_get_state);
H3_GAME_FUNCTION(823D3258, connections_measure_get_result);
H3_GAME_FUNCTION(823EDC18, server_connections_reset);
H3_GAME_FUNCTION(823EDC90, server_connections_close);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82498EF0, service_record_open);
H3_GAME_FUNCTION(82499030, pause_menu_open_files_of_player);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590950, game_rand);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;

    constexpr uint32_t kScreens = 4;

    // Shows a message that has to be closed with a button
    void ShowMessage(PPCContext& ctx, uint8_t* base, uint32_t message, uint32_t player)
    {
        Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, player, 0u, 1u);
    }

    // The window that says "in progress", or 0
    uint32_t FindProgressWindow(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kInProgress = menu::kInProgress;
        return Call(ctx, base, slot_list_find_last, kMenus, kScreens, kInProgress);
    }

    void CloseWindow(PPCContext& ctx, uint8_t* base, uint32_t window)
    {
        constexpr uint32_t kClose = 192;
        if (window != 0)
            CallMethod(ctx, base, window, kClose, 0u, 1u);
    }

    // Who asked, about which player
    constexpr uint32_t kAskedAbout = 0x82F0C640;

    // The connection to the game's own service {the object {functions, .., +6 (short) state, .., +3344}, +4 how it stands, +8 what is wanted}
    constexpr uint32_t kServiceState = kServerQueue + 4, kServiceWanted = kServerQueue + 8;
    enum : uint32_t { kOff = 0, kConnecting = 1, kConnected = 2, kFailed = 3 };

    // The object works in the background in these states
    bool IsServiceBusy()
    {
        const int32_t state = Short(Load32(kServerQueue) + 6);
        return state >= 1 && state <= 3;
    }
}

// Gets the details of the game that another player is in: looks for the session, asks the console that leads it, and shows a window with the answer.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096160, game_details_request_update, {
    enum : uint32_t { kIdle = 0, kSearching = 1, kAsking = 2 };
    enum : uint32_t { kFound = 2, kNotFound = 3 };  // how the search stands
    constexpr uint32_t kRequest = 0x82F112FC, kHasAnswer = 5;
    constexpr uint32_t kFailedMessage = alerts::kGuideCouldNotGetGameDetails;    // guide_could_not_get_game_details
    constexpr uint32_t kWindowSize = 5128, kWindowFunctions = 0x82050278;
    constexpr uint32_t kDetailsSize = 5064, kPlayerSize = 280, kFormat = 5, kOldest = 0x8279E200, kNewest = 11855;
    const uint32_t before = Load32(kGameDetailsState);
    GuestFrame frame(ctx, base, 17184);
    // Which session {its number, +8 its key, 16 bytes, +24 its address, 36 bytes}; the answer is put there too {.., +24 where, +28 its size}
    const uint32_t session = frame.Address(0), details = frame.Address(64), found = frame.Address(5136);
    if (before == kSearching)
    {
        const uint32_t search = Call(ctx, base, session_by_id_search_get_state);
        if (search == kFound && True(Call(ctx, base, session_search_translate_results, Load32(kSessionByIdSearch) + 8, found))
            && int32_t(Load32(found)) >= 1)
        {
            Call(ctx, base, memory_copy, session + 24, found + 80, 36u);
            Store64(session, Load64(found + 72));
            Call(ctx, base, memory_copy, session + 8, found + 116, 16u);
            Store32(kRequest, Call(ctx, base, connections_measure_begin, 0u, 1u, session, kNone));
            Store32(kGameDetailsState, kAsking);
        }
        else if (search == kFound || search == kNotFound)
        {
            const uint32_t player = Load32(kAskingUser);
            Store32(kGameDetailsState, kIdle);
            ShowMessage(ctx, base, kFailedMessage, player);
        }
    }
    else if (before == kAsking && True(Call(ctx, base, connections_measure_is_done, Load32(kRequest))))
    {
        const auto ShowDetails = [&] {
            if (Call(ctx, base, socket_part_get_state, Load32(kRequest), 0u) != kHasAnswer)
                return false;
            Call(ctx, base, list16_initialize, details);
            if (!True(Call(ctx, base, connections_measure_get_result, Load32(kRequest), 0u, session)))
                return false;
            if (!True(Call(ctx, base, match_description_unpack, Load32(session + 24), Load32(session + 28), details)))
                return false;
            // Only from a game of the same version
            if (Load32(details + 4) != kFormat || int32_t(Load32(details + 8)) < int32_t(Load32(kOldest)) ||
                int32_t(Load32(details + 12)) > int32_t(kNewest))
                return false;
            uint32_t which = 0;
            const int32_t players = Short(details + 316);
            for (int32_t i = 0; i < players; ++i)
                if (Load64(details + 392 + uint32_t(i) * kPlayerSize) == Load64(kAskedAbout))
                    which = uint32_t(i);
            // The answer has come, and that player is in the game: show all of it
            const uint32_t window = Call(ctx, base, menu_memory_allocate, kWindowSize);
            if (window != 0)
            {
                Call(ctx, base, screen_request_construct, window, menu::kGameDetails, Load32(kAskingUser), kScreens, menu::kTopMost);
                Store32(window + 60, which);
                Store32(window, kWindowFunctions);
                Call(ctx, base, memory_copy, window + 64, details, kDetailsSize);
                Call(ctx, base, menu_message_post, window);
            }
            return true;
        };
        Store32(kGameDetailsState, kIdle);
        if (!ShowDetails())
            ShowMessage(ctx, base, kFailedMessage, Load32(kAskingUser));
        Call(ctx, base, connections_measure_end, Load32(kRequest));
    }
    // All is over: the window that says "please wait" goes away
    if (before != kIdle && Load32(kGameDetailsState) == kIdle)
        CloseWindow(ctx, base, FindProgressWindow(ctx, base));
    return ctx.r3.u32;
})

// Gets another player's service record from the internet and shows it. What was loaded is kept for ten minutes.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096468, service_record_request_update, {
    enum : uint32_t { kIdle = 0, kForRecord = 1, kForFiles = 2 };           // what the record is for
    enum : uint32_t { kLoaded = 2, kLoadFailed = 3, kLoadGivenUp = 4 };     // state of the file
    constexpr uint32_t kFile = 0x827AC928;
    constexpr uint32_t kFileAbout = kFile + 4456, kFileTime = kFile + 4464, kFileData = kFile + 4472;  // about whom; when; {address, size}
    constexpr int64_t kKeepTime = 600000;                                   // milliseconds
    constexpr uint32_t kRecordPart = 0x73726964, kPartVersion = 2, kIsThere = 2;  // "srid"
    const uint32_t whatFor = Load32(kRecordRequest);
    if (whatFor != kForRecord && whatFor != kForFiles)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint64_t about = Load64(kAskedAbout);
    const int64_t now = int32_t(Call(ctx, base, system_milliseconds));
    if (Load64(kFileAbout) != about || now - int64_t(Load64(kFileTime)) > kKeepTime)
    {
        // Another player, or too old: load it again
        Call(ctx, base, wanted_file_end, kFile + 4);
        Store64(kFileAbout, about);
        Store32(kFileData, 0);
        Store32(kFileData + 4, 0);
        Store64(kFileTime, uint64_t(now));
        Store32(kFile, 0);
    }

    const uint32_t state = Load32(kFile);
    uint32_t window = 0;
    if (state == kLoaded)
    {
        uint32_t data = 0;
        if (Load64(kFileAbout) == Load64(kAskedAbout) && Call(ctx, base, level_of_eight_to_five, Load32(kFile + 1644)) == kIsThere)
            data = kFileData;
        window = FindProgressWindow(ctx, base);
        // (Without data the original reads from address 0; the content is then not valid)
        const uint32_t record = Call(ctx, base, network_message_unpack, Load32(data), Load32(data + 4), kRecordPart, kPartVersion, 0u, 0u);
        if (Load32(kRecordRequest) == kForRecord)
            Call(ctx, base, service_record_open, Load32(kAskingUser), 0u, kAskedAbout, record);
        else
            Call(ctx, base, pause_menu_open_files_of_player, Load32(kAskingUser), 0u, kAskedAbout, record, kNone);
    }
    else if (state == kLoadFailed || state == kLoadGivenUp)
    {
        window = FindProgressWindow(ctx, base);
        ShowMessage(ctx, base, Load32(kRecordRequest) == kForRecord
            ? alerts::kGuideCouldNotGetServiceRecord : alerts::kGuideCouldNotGetServiceRecordForFileShare, Load32(kAskingUser));
    }
    else
        return ctx.r3.u32;  // not here yet
    CloseWindow(ctx, base, window);
    Store32(kRecordRequest, kIdle);
    return ctx.r3.u32;
})

// Writes files that are to be sent to (or loaded from) the internet into a queue on the hard disk, one after the other.
//   In:  r3 {eight orders, 592 bytes each {what kind or 0, .., +8 number, .., +320 whose, +328 ..}, +4736 the work that runs or -1, +4740 (bool) it
//        is done, +4744 its error, +4752 the order it is about}; r4 where to put (byte) whether one was finished
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096650, file_queue_update, {
    constexpr uint32_t kOrders = 8, kOrderSize = 592, kUpload = 1, kEverybody = 255;
    constexpr uint32_t kMostInQueue = 16;
    constexpr uint32_t kNamePattern = 0x82044D24, kFolder = 0x82044BFC;                   // "%s\%04x%04x%04x%04x.queued", "cache1:\upload_queue"
    constexpr uint32_t kCallFunction = 5, kUrgency = 9, kWriteOrder = 0x823BB008;
    const uint32_t queue = ctx.r3.u32, wasFinished = ctx.r4.u32;
    const uint32_t work = queue + 4736, isDone = queue + 4740, error = queue + 4744, current = queue + 4752;
    Store8(wasFinished, 0);
    if (Load32(work) != kNone)
    {
        const uint32_t done = Load32(isDone);
        atomics::Barrier();
        if (done == 0)
            return queue;
        Store32(work, kNone);
        const uint32_t problem = Load32(error);
        Store8(wasFinished, 1);
        atomics::Barrier();
        if (problem != 0)  // (this is 0 when something went wrong)
            return queue;
        GuestFrame frame(ctx, base, 912);
        return Call(ctx, base, player_message_show, kPlayerMessages, Load32(current) == kUpload
            ? alerts::kOnlineFilesFailedToEnqueueForUpload : alerts::kOnlineFilesFailedToEnqueueForDownload, 0u, 0u,
            kEverybody, 0u, 1u);
    }

    // The first order that is there
    uint32_t which = 0;
    while (which < kOrders && Load32(queue + which * kOrderSize) == 0)
        ++which;
    if (which == kOrders)
        return queue;
    const uint32_t order = queue + which * kOrderSize;
    GuestFrame frame(ctx, base, 912);
    const uint32_t details = frame.Address(0), other = frame.Address(288), name = frame.Address(592);
    const auto IsQueued = [&] {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kFileTransferCount)); ++i)
            if (True(Call(ctx, base, file_share_get_slot, kFileTransferList, i, other)) && Load32(other) == Load32(order) &&
                Load64(other + 280) == Load64(order + 320) && Load32(other + 288) == Load32(order + 328) && Load64(other + 8) == Load64(order + 8))
                return true;
        return false;
    };
    // Only if there is room, and it isn't in the queue already
    if (int32_t(Load32(kFileTransferCount)) < int32_t(kMostInQueue) && !IsQueued())
    {
        // Written in the background, into a file with a random name
        Store8(name, 0);
        Call(ctx, base, memory_fill, details, 0u, 288u);
        Call(ctx, base, memory_copy, current, order, kOrderSize);
        Store32(details, current);
        const auto Random = [&] { return Call(ctx, base, game_rand); };
        const uint32_t fourth = Random(), third = Random(), second = Random(), first = Random();
        Call(ctx, base, text_print_256, name, kNamePattern, kFolder, first, second, third, fourth);
        Call(ctx, base, csstrncpy, details + 4, name, 256u);
        Store8(details + 259, 0);
        Store32(details + 260, error);
        atomics::Barrier();
        atomics::Exchange(base, error, 0);
        Store32(work, Call(ctx, base, file_work_add, kCallFunction, details, kUrgency, kWriteOrder, isDone, 1u));
    }
    // Take it out of the list. (The original moves more bytes than necessary, but doesn't leave the queue's own memory by that)
    Call(ctx, base, memory_move, order, order + kOrderSize, kOrders * kOrderSize - 1 - which);
    return Call(ctx, base, memory_fill, queue + (kOrders - 1) * kOrderSize, 0u, kOrderSize);
})

// Looks after the work for the game's own service on the internet: when there was nothing to do for a while, the connection is ended.
//   In:  r3 {(bool) somebody is signed in, .., +68 when something was done last, .., +160 sixteen orders, 60 bytes each {state, +4 what kind, ..}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096988, online_service_update, {
    constexpr uint32_t kLock = 28, kLockEntry = kLocks + kLock * 36;  // {.., +8 how often, +12 the system's lock}
    constexpr uint32_t kOrders = 16, kOrderSize = 60, kKinds = 5;
    const uint32_t service = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto IsAnybodyHere = [&] { return Call(ctx, base, any_controller_present) & 0xFF; };
    const uint32_t wasHere = IsAnybodyHere();
    Call(ctx, base, lock_take, kLock);
    bool isIdle = true;
    for (uint32_t i = 0; i < kOrders; ++i)
    {
        const uint32_t order = service + 160 + i * kOrderSize, state = Load32(order);
        if (Load32(order + 4) < kKinds && (state == 1 || state == 2))  // it waits or runs
            isIdle = false;
    }
    // Somebody came or the last one left: everything about the servers begins anew
    if (const uint32_t isHere = IsAnybodyHere(); isHere != Load8(service))
    {
        Call(ctx, base, servers_reset, service);
        Store8(service, isHere);
    }
    if (isIdle)
    {
        const uint32_t now = Call(ctx, base, system_milliseconds);
        if (int32_t(now - Load32(service + 68)) >= int32_t(Load32(kServiceIdleTime)) && wasHere != 0 && Load32(kServiceWanted) == kConnected)
        {
            Store32(kServiceWanted, kOff);
            if (const uint32_t state = Load32(kServiceState); state == kConnected || state == kFailed)
                Call(ctx, base, server_connections_reset);
            Call(ctx, base, server_connections_clear, service);
        }
    }
    Call(ctx, base, online_service_connect_update);
    atomics::Add(base, kLockEntry + 8, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockEntry + 12);
})

// One step of making or ending the connection to the game's own service on the internet.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096BB8, online_service_connect_update, {
    constexpr uint32_t kBegin = 28;  // a job's function
    GuestFrame frame(ctx, base, 16);
    // Without players the service isn't needed
    if (!True(Call(ctx, base, any_controller_present)))
        Store32(kServiceWanted, kOff);
    // Not connected: begin, if it is wanted
    if (Load32(kServiceState) == kOff)
    {
        if (Load32(kServiceWanted) != 1 || IsServiceBusy())
            return ctx.r3.u32;
        Call(ctx, base, server_connections_close);
        const uint32_t object = Load32(kServerQueue);
        CallMethod(ctx, base, object, kBegin);
        if (True(Call(ctx, base, shared_places_add, Load32(kServerQueue))))
            Store32(kServiceState, kConnecting);
        return ctx.r3.u32;
    }
    if (!True(Call(ctx, base, any_controller_present)))
        return ctx.r3.u32;
    const uint32_t object = Load32(kServerQueue);
    if (Load32(kServiceWanted) == kOff)
    {
        // Nobody needs it any more
        if (IsServiceBusy())
            return ctx.r3.u32;
        if (Load32(kServiceState) == kConnecting)
            Store32(kServiceState, kOff);
        return Call(ctx, base, server_connections_reset);
    }
    const auto Set = [&](uint32_t state) {
        Store32(kServiceState, state);
        Store32(kServiceWanted, state);
    };
    // How far is the connection?
    switch (Short(object + 6))
    {
    case 1:
    case 2:
    case 3:
        Set(kConnecting);
        break;
    case 4:
        Set(Load32(object + 3344) != 0 ? kConnected : kFailed);
        break;
    case 5:
        Set(kFailed);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})
