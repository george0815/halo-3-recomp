// Functions for menus: unpacking pictures from files, the list of missions, the buttons and lines of all lobbies, and the lists with the
// results of a mission.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B188, text_list_find_by_number);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(82278638, rules_get_most_teams_on_map);
H3_GAME_FUNCTION(8229A978, place_get_text);
H3_GAME_FUNCTION(8229AA38, engine_get_result_text);
H3_GAME_FUNCTION(8229AAB0, engine_get_general_text);
H3_GAME_FUNCTION(822A6E60, picture_head_make);
H3_GAME_FUNCTION(8239E078, user_show_friends_page);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(8245EE28, picture_format_to_system);
H3_GAME_FUNCTION(8246B7D8, session_get_countdown_seconds);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246BEB0, network_session_get_player_unit);
H3_GAME_FUNCTION(8246C698, network_session_get_player_entry);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8246D590, countdown_start_or_shorten);
H3_GAME_FUNCTION(8246D680, lobby_stop_countdown);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(8246F8F8, user_ask_for_team);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(824791E0, lobby_get_only_user);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82479DE0, session_has_teams);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(824A86E0, wide_text_print_more);
H3_GAME_FUNCTION(824CC938, player_page_message_new);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824EF958, dynamic_picture_set_memory);
H3_GAME_FUNCTION(824F2A70, lobby_ask_to_leave);
H3_GAME_FUNCTION(824F2B50, lobby_player_take_team);
H3_GAME_FUNCTION(824F2BC8, session_get_rules_if_lobby);
H3_GAME_FUNCTION(824F2C30, session_get_map_id);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp
H3_GAME_FUNCTION(8258F600, game_wcsstr);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825A49B0, D3DTexture_GetSurfaceLevel);
H3_GAME_FUNCTION(825A4D88, D3DSurface_GetDesc);
H3_GAME_FUNCTION(825A7618, D3DResource_Release);
PPC_EXTERN_FUNC(sub_825B39B0);
PPC_EXTERN_FUNC(sub_825B4A68);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kMinusHalf = 0x820254E4;  // -0.5: used for the edge of a picture
    constexpr uint32_t kMedalTexts = 0x82033C10;  // the names of the medals' texts
    constexpr uint32_t kMedalOrder = 0x82033DE0;  // the place of each medal in the order
    constexpr uint32_t kMedalOrder2 = 0x82033DE4;  // the second number of the order
    constexpr uint32_t kLobbyWindowFunctions = 0x8204ED94;  // the functions of the window for the kind of the lobby
    constexpr uint32_t kFileEntryFunctions = 0x82056C64;  // the functions of an entry of any kind
    constexpr uint32_t kTimesFormat = 0x82056E7C;  // how a count is written behind a text
    constexpr uint32_t kArrowSign = 0x82057060;  // the text "-->"
    constexpr uint32_t kWidePicture = 0x82058754;  // 1.77777: the shape of a wide picture (16 / 9): how much wider than high
    constexpr uint32_t kNoText = 0x820587A8;  // an empty text

    // Places of functions in the lists of functions that the parts of menus, their data and their pages have
    constexpr uint32_t kGetName = 12, kGetLineNumber = 20, kGetHead = 24, kGetNumber = 44, kGetValue = 52, kGetText = 124, kMayChangeTeam = 200,
        kGetLobbyKind = 224;
    constexpr uint32_t kListOnScreen = 5;  // the kind of a part that is a line of a list

    // The results of the last match, or 0 as long as they aren't complete or can't be used
    uint32_t Results()
    {
        const bool areThere = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0;
        return areThere ? kMatchStatistics : 0;
    }

    // Copies a line that listed_file_construct has made into a list: {functions, +4, +8 its kind, +12, +16 where the file is, +20 three bytes, +24
    // what
    // is known about it, 376 bytes, +400 and more: what the kind of list needs}. The first 8 bytes belong to the place in the list and stay
    uint32_t CopyLine(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from)
    {
        constexpr uint32_t kKnown = 24, kKnownSize = 376;
        for (const uint32_t word : {8u, 12u, 16u})
            Store32(to + word, Load32(from + word));
        for (const uint32_t byte : {20u, 21u, 22u})
            Store8(to + byte, Load8(from + byte));
        const uint32_t last = Call(ctx, base, memory_copy, to + kKnown, from + kKnown, kKnownSize);
        for (const uint32_t word : {400u, 404u})
            Store32(to + word, Load32(from + word));
        return last;
    }

    // The list of the players in a lobby: for each one 16 bytes: {(byte) they are choosing a team, +4 which one, +8 since when, +12 until when the
    // list
    // still shows it after that}
    namespace roster
    {
        constexpr uint32_t kPlayers = 324, kPlayerSize = 16, kTeam = 4, kSince = 8, kShownUntil = 12;
    }
}

// Compares two films for sorting: by a number of theirs, then by the time when they were made (both the largest first), and then by name.
//   In:  r3 first: the first entry: {functions, .., +680 the number}
//        r4 second: the second entry
//   Out: r3 = 1, 0 or -1
// (name unconfirmed)
H3_REPLACE_INT(824EF768, film_file_entries_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 784);
    constexpr uint32_t kNumber = 680, kTime = 336;  // the time is in the head of a file
    const uint32_t firstHead = frame.Address(0), secondHead = frame.Address(384);
    CallMethod(ctx, base, first, kGetHead, firstHead);
    CallMethod(ctx, base, second, kGetHead, secondHead);
    const uint64_t secondNumber = Load64(second + kNumber), firstNumber = Load64(first + kNumber);
    if (firstNumber != secondNumber)
        return firstNumber < secondNumber ? 1 : kNone;
    // The newer one comes first
    const uint64_t firstTime = Load64(firstHead + kTime), secondTime = Load64(secondHead + kTime);
    if (firstTime != secondTime)
        return firstTime > secondTime ? kNone : 1;
    // Both the same: go by the name
    const uint32_t secondName = CallMethod(ctx, base, second, kGetName), firstName = CallMethod(ctx, base, first, kGetName);
    return Call(ctx, base, game_wcscmp, firstName, secondName);
})

// Makes an empty picture of a size, and takes the memory for it.
//   In:  r3 the picture: {.., +8 (byte) 1 = packed, +12 its description, .., +33, .., +72 the memory, .., +84}
//        r4 width: how wide
//        r5 height: how high
//        r6 isPacked: 1 = keep it packed (DXT5), which needs only a quarter of the memory
//   Out: r3 = 1 if there was enough memory
// (name unconfirmed)
H3_REPLACE_INT(824EF838, dynamic_picture_make, {
    const uint32_t picture = ctx.r3.u32, width = ctx.r4.u32, height = ctx.r5.u32, isPacked = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kLock = 20, kPlain = 11, kPacked = 16, kPage = 4096;  // kinds of pictures: a8r8g8b8 (4 bytes for each dot) and DXT5 (1)
    // Only one thread at a time may work with pictures of this kind
    Call(ctx, base, lock_take, kLock);
    const uint32_t format = True(isPacked) ? kPacked : kPlain;
    const uint32_t systemFormat = Call(ctx, base, picture_format_to_system, Signed16(format), 1u, 0u);
    Store8(picture + 8, isPacked);
    // The game's own description of the picture
    Call(ctx, base, picture_head_make, picture + 12, Signed16(width), Signed16(height), 0u, Signed16(format), 0u, 1u);
    const uint32_t ownHeight = Load16(picture + 18), ownWidth = Load16(picture + 16);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), picture + 84);
    Store8(picture + 33, 3);
    Store32(frame.Address(4), 0);
    // That of the graphics chip. It tells how much memory the picture needs
    const uint32_t size = Call(ctx, base, texture_describe_flat, Signed16(ownWidth), Signed16(ownHeight), 1u, 4u, systemFormat, 0u, 0u, kNone);
    uint32_t isMade = 0;
    if (size != 0)
    {
        // A page more, because the picture has to begin at the beginning of a page
        const uint32_t room = size + kPage, memory = Call(ctx, base, menu_memory_allocate, room);
        Store32(picture + 72, memory);
        if (memory != 0)
        {
            Call(ctx, base, dynamic_picture_set_memory, picture, width, height, memory, room);
            isMade = 1;
        }
    }
    Call(ctx, base, lock_release, kLock);
    return isMade;
})

// Unpacks a picture from a file (such as a JPEG) into a picture of the game. It keeps its shape: if it is wider or higher than the place, there
// are empty edges.
//   In:  r3 the picture: {.., +8 (byte) 1 = packed, +12 its description, .., +60 1 = made, +64, +68 1 = filled, .., +76 where its pixels
//        are,
//          +80 how many bytes, +84 the console's record}
//        r5 data: the packed picture
//        r6 size: how many bytes
//        r7 memory: memory for unpacking; may be 0
//        r8 memorySize: its size
//        r9 shape: which shape the picture has on the screen: 0 that of the file, 1 and 2 wide (16 to 9)
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824EF9C8, dynamic_picture_fill, {
    const uint32_t picture = ctx.r3.u32, data = ctx.r5.u32, size = ctx.r6.u32, memory = ctx.r7.u32, memorySize = ctx.r8.u32, shape = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    constexpr uint32_t kIsMade = 60, kPixelBytes = 80, kUnpackerKind = 129, kUsualFilter = kNone;
    // These four belong to the console's library: gives a picture's surface, describes one, tells how large a packed picture is, and unpacks one
    constexpr auto SurfaceOf = D3DTexture_GetSurfaceLevel, DescribeSurface = D3DSurface_GetDesc, MeasurePacked = sub_825B39B0, Unpack = sub_825B4A68;
    if (Load8(picture + kIsMade) == 0)
        return 0;
    const uint32_t systemPicture = picture + 84;
    Store32(picture + 64, systemPicture);
    if (systemPicture == 0 || systemPicture == kNone)
        return 0;
    Store32(picture + 52, Load32(picture + 64));
    Store16(picture + 26, uint32_t(Load16(picture + 26)) | 128);
    // The library takes its memory from here while it unpacks
    const auto SetApart = [&](uint32_t at, uint32_t bytes) {
        Store32(kSetApartKind, kUnpackerKind);
        Store32(kSetApartMemory, at);
        Store32(kSetApartSize, bytes);
        Store32(kSetApartUsed, 0);
        Store8(kSetApartIsOn, at != 0 ? 1 : 0);
    };
    if (memory != 0)
        SetApart(memory, memorySize);
    const uint32_t surface = Call(ctx, base, SurfaceOf, systemPicture, 0u);
    if (surface == 0)
        return 0;
    // Width / height for each of the three shapes
    const uint32_t shapes = frame.Address(40), description = frame.Address(112), area = frame.Address(64), packed = frame.Address(80);
    const double nothing = Real(kZero), wide = Real(kWidePicture);
    StoreFloat(shapes, nothing);
    StoreFloat(shapes + 4, wide);
    StoreFloat(shapes + 8, wide);
    // The area that gets the picture: {left, top, right, bottom}. At first that is all of it
    Call(ctx, base, DescribeSurface, surface, description);
    const uint32_t surfaceWidth = Load32(description + 24);
    Store32(area + 4, 0);
    Store32(area, 0);
    Store32(area + 8, surfaceWidth);
    const uint32_t surfaceHeight = Load32(description + 28);
    const double wantedShape = Real(shapes + (shape << 2));
    Store32(area + 12, surfaceHeight);
    if (wantedShape > nothing && int32_t(Call(ctx, base, MeasurePacked, data, size, packed)) >= 0)
    {
        // (The original leaves some of these numbers on the stack)
        const uint32_t packedHeight = std::max(Load32(packed + 4), 1u), packedWidth = Load32(packed);
        Store64(frame.Address(32), uint64_t(packedWidth));
        Store64(frame.Address(40), uint64_t(packedHeight));
        const double givenShape = Single(Single(double(packedWidth)) / Single(double(packedHeight)));
        // Leaves an edge at both ends of a side. part: how much of the side the picture needs. The edges are whole numbers of 4 dots,
        // because a packed picture consists of squares of 4 by 4
        const auto LeaveEdges = [&](uint32_t begin, uint32_t end, uint32_t side, uint32_t sideNow, double part) {
            const double one = Real(kOne);
            Store64(frame.Address(40), uint64_t(sideNow));
            const double edges = Single(Single(double(sideNow)) * Single(one - part));
            const uint32_t first = ToWhole(Single(edges * Real(kMinusHalf)));
            Store32(frame.Address(32), first);
            const uint32_t second = ToWhole(Single(edges * Real(kHalf)));
            Store32(frame.Address(32), second);
            Store32(begin, (0 - first + 3) & ~3u);
            Store32(end, (side - second) & ~3u);
        };
        if (givenShape > nothing && givenShape != wantedShape)
        {
            // Wider than the place: edges at the top and at the bottom. Otherwise: on the left and on the right
            if (givenShape > wantedShape)
                LeaveEdges(area + 4, area + 12, surfaceHeight, Load32(description + 28), Single(wantedShape / givenShape));
            else
                LeaveEdges(area, area + 8, surfaceWidth, Load32(description + 24), Single(givenShape / wantedShape));
            // Nothing may be left in the edges of what was there before
            Call(ctx, base, picture_open_for_writing, systemPicture, 0u, frame.Address(56), 0u, 0u);
            if (const uint32_t pixels = Load32(frame.Address(60)); pixels != 0)
            {
                Call(ctx, base, memory_fill, pixels, 0u, Load32(picture + kPixelBytes));
                Call(ctx, base, texture_unlock_memory, systemPicture);
            }
        }
    }
    Store32(frame.Address(4), packed);
    const uint32_t result = Call(ctx, base, Unpack, surface, 0u, area, data, size, 0u, kUsualFilter, 0u);
    Call(ctx, base, D3DResource_Release, surface);
    if (memory != 0)
        SetApart(0, 0);
    if (int32_t(result) < 0)
        return 0;
    // Describe it for the graphics chip once more. From now on its colors are meant as linear brightness
    constexpr uint32_t kPlain = 11, kPacked = 16;  // see dynamic_picture_make
    const uint32_t systemFormat = Call(ctx, base, picture_format_to_system, Load8(picture + 8) != 0 ? kPacked : kPlain, 1u, 1u);
    const uint32_t height = Load16(picture + 18), width = Load16(picture + 16);
    Store32(frame.Address(12), systemPicture);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(4), 0);
    Call(ctx, base, texture_describe_flat, Signed16(width), Signed16(height), 1u, 4u, systemFormat, 0u, 0u, kNone);
    Call(ctx, base, XGOffsetResourceAddress, systemPicture, Load32(picture + 76));
    Store8(picture + 68, 1);
    return 1;
})

// Makes the list with the campaigns that there are, in order. As long as the levels on the disc are still being read, it is empty.
//   In:  r3 the list: {.., +4 the user, .., +272 the entries, 416 bytes each, .., +26896 how many}
//        r4 user: for whom
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F0100, mission_file_list_begin, {
    const uint32_t list = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 496);
    constexpr uint32_t kMissionEntryCompare = 0x824F08B8;
    constexpr uint32_t kEntries = 272, kEntrySize = 416, kCount = 26896, kCampaignKind = 0, kNotLocked = 2, kCampaignCount = 60;
    // Read anew each time, because another thread reads the levels
    const auto CampaignCount = [&]() -> uint32_t {
        if (Load8(kLevelsAreReady) == 0)
            return 0;
        if (Load32(kLevelsTask) != kNone)
        {
            const uint32_t isDone = Load32(kLevelsTaskIsDone);
            Barrier();
            if (isDone == 0)
                return 0;
        }
        return Load32(Load32(kCampaigns) + kCampaignCount);
    };
    Store32(list + 4, user);
    Store32(list + kCount, 0);
    for (uint32_t campaign = 1; int32_t(campaign) <= int32_t(CampaignCount()); ++campaign)
    {
        const uint32_t index = Load32(list + kCount), line = frame.Address(0);
        Store32(list + kCount, index + 1);
        Call(ctx, base, listed_file_construct, line, kCampaignKind, kNoText, kNoText, kNotLocked, kNone);
        // What only these lines have: {.., +400 which campaign, +404 which mission: none, +408 (byte), +410 (2 bytes)}
        Store32(line, kFileEntryFunctions);
        Store32(line + 400, campaign);
        Store32(line + 404, kNone);
        Store8(line + 408, 0);
        Store16(line + 410, 0);
        // Put it into the list
        const uint32_t entry = list + kEntries + index * kEntrySize;
        CopyLine(ctx, base, entry, line);
        Store8(entry + 408, Load8(line + 408));
        Store16(entry + 410, Load16(line + 410));
    }
    Call(ctx, base, crt_sort, list + kEntries, Load32(list + kCount), kEntrySize, kMissionEntryCompare);
    return 1;
})

// Handles what all lobbies have in common when a button is pressed: moves between the list of actions and the list of players, changes the team,
// stops the countdown, opens the page with friends or with the last results, or leaves.
//   In:  r3 screen: the lobby: {.., +216 the lit part, +220 (byte) 1 = none is lit}
//        r4 the event, see menu_events.h
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824F1F60, lobby_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kFocus = 216, kHasNoFocus = 220, kAnyUser = 255;
    constexpr uint32_t kRequestSize = 60, kMostTeams = 8, kTeamOfPlayer = 232, kLobbyMode = 2, kCountdownMode = 3;
    const bool isRunning = True(Call(ctx, base, life_cycle_game_is_running));  // the countdown to the game
    const uint32_t input = Load32(event + menu_events::kInput);
    // Read where they are needed: the original reads them again after it has called something
    const auto Input = [&] { return Load32(event + menu_events::kInput); };
    const auto Button = [&] { return Load32(event + menu_events::kButton); };
    const auto User = [&] { return Load32(event + menu_events::kController); };
    const auto MenuTime = [&] {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        return now;
    };
    const auto MayChangeTeam = [&] { return !isRunning && True(CallMethod(ctx, base, screen, kMayChangeTeam)); };
    const auto FindRoster = [&] { return Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kRoster); };

    // From the actions on the left to the players on the right, and back. Only the host has something to choose on the left
    if ((input == menu_events::kLeft || input == menu_events::kRight) && !isRunning)
    {
        const uint32_t actions = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kLobbyList), players = FindRoster();
        const uint32_t litPart = Load8(screen + kHasNoFocus) == 0 ? Load32(screen + kFocus) : 0;
        if (actions != 0 && players != 0 && litPart != 0 && Load32(litPart + 8) == kListOnScreen)
        {
            const bool isInActions = Call(ctx, base, widget_find_own_list, litPart) == actions, goesRight = Input() == menu_events::kRight;
            if (goesRight == isInActions && (goesRight || (Input() == menu_events::kLeft && True(Call(ctx, base, network_session_is_host)))))
            {
                const uint32_t wanted = goesRight ? players : actions, line = Call(ctx, base, menu_list_get_data_line, wanted);
                Call(ctx, base, list_go_to_data_line, screen, wanted, line, 1u, 1u);
                return 1;
            }
        }
    }
    else if (input == menu_events::kButtonPressed)
        switch (Button())
        {
        case menu_events::kA:
            if (isRunning)
            {
                // Vote for the next map, or begin at once
                Call(ctx, base, countdown_start_or_shorten, User(), 6u, 4u);
                return 0;
            }
            // Take the team that they have chosen with the bumpers
            if (MayChangeTeam())
                if (const uint32_t players = FindRoster(); players != 0)
                {
                    const uint32_t player = Call(ctx, base, session_find_local_player, User());
                    if (player != kNone && Load8(players + roster::kPlayers + player * roster::kPlayerSize) != 0)
                    {
                        const uint32_t shownFor = Call(ctx, base, screen_get_constant, screen, menu::kTeamChangeLyingTime);
                        Call(ctx, base, lobby_player_take_team, player, players, MenuTime() + shownFor);
                        return 1;
                    }
                }
            break;
        case menu_events::kB:
            // Back: give up choosing a team, or stop the countdown, or leave the lobby
            if (MayChangeTeam())
                if (const uint32_t players = FindRoster(); players != 0)
                {
                    const uint32_t player = Call(ctx, base, session_find_local_player, User()), choice = players + roster::kPlayers
                        + player * roster::kPlayerSize;
                    if (player != kNone && Load8(choice) != 0)
                    {
                        Store8(choice, 0);
                        Store32(choice + roster::kSince, 0);
                        Store32(choice + roster::kShownUntil, 0);
                        return 1;
                    }
                }
            if (isRunning && True(Call(ctx, base, network_session_is_host)))
                Call(ctx, base, lobby_stop_countdown, User());
            else
                Call(ctx, base, lobby_ask_to_leave, screen, User());
            return 1;
        case menu_events::kX:
            if (isRunning)
                Call(ctx, base, lobby_stop_countdown, User());
            return 1;
        case menu_events::kY:
            if (True(Call(ctx, base, console_is_online)))
                Call(ctx, base, user_show_friends_page, User());
            return 1;
        case menu_events::kLeftBumper:
        case menu_events::kRightBumper:
            // Choose another team. Nobody else sees that until they press A
            if (MayChangeTeam())
            {
                const uint32_t players = FindRoster(), rules = Call(ctx, base, session_get_rules_if_lobby),
                    map = Call(ctx, base, session_get_map_id);
                if (players == 0 || rules == 0 || map == kNone)
                    break;
                const uint32_t player = Call(ctx, base, session_find_local_player, User());
                if (player == kNone)
                    break;
                const uint32_t playerAt = Call(ctx, base, network_session_get_player, player), choice = players + roster::kPlayers
                    + player * roster::kPlayerSize;
                const uint32_t most = Call(ctx, base, rules_get_most_teams_on_map, rules, map);
                const bool isLobby = Call(ctx, base, network_session_get_mode) == kLobbyMode ||
                    Call(ctx, base, network_session_get_mode) == kCountdownMode;
                const bool hasTeams = isLobby && True(Call(ctx, base, session_has_teams));
                const int32_t teams = !hasTeams ? 1 : most == 0 ? int32_t(kMostTeams) : int32_t(most);
                // Begin with the team that the list shows for them now
                uint32_t shown = 0;
                if (Load8(choice) != 0 || Load32(choice + roster::kShownUntil) >= MenuTime())
                {
                    shown = Load32(choice + roster::kTeam);
                    Barrier();
                }
                else
                    shown = Load32(playerAt + kTeamOfPlayer);
                // The left one goes on, the right one goes back. After the last team comes the first one
                const int32_t team = std::min(std::max(int32_t(shown), 0), teams - 1) + (Button() == menu_events::kRightBumper ? -1 : 1);
                const uint32_t now = MenuTime();
                Store32(choice + roster::kTeam, uint32_t(team == -1 ? teams - 1 : team == teams ? 0 : team));
                Store32(choice + roster::kSince, now);
                Store8(choice, 1);
                return 1;
            }
            break;
        case menu_events::kBack:
            // The page with the results of the last match
            if (!isRunning && Call(ctx, base, match_statistics_get) != 0)
            {
                if (const uint32_t request = Call(ctx, base, menu_memory_allocate, kRequestSize); request != 0)
                {
                    const uint32_t place = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
                    Call(ctx, base, screen_request_construct, request, menu::kCarnageReport, kAnyUser, window, place);
                    Call(ctx, base, menu_message_post, request);
                }
                return 1;
            }
            break;
        default:
            break;
        }
    // The rest is for the part that is lit
    return Call(ctx, base, screen_press_button, screen, event);
})

// Does what a line that all lobbies have says: opens the window for the kind of lobby or for the way of playing together, begins the game, or opens
// the page about a player.
//   In:  r3 screen: the lobby
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list
//        r7 data: its data
//   Out: r3 = 1 if something was done
// (name unconfirmed)
H3_REPLACE_INT(824F2520, lobby_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kRequestSize = 60, kChooserSize = 64, kPlayerPageSize = 360, kAnyUser = 255, kPlace = 64, kOwnPlace = 200, kErrorSound = 364;
    constexpr uint32_t kChoosesNetworkMode = 7, kLastUser = 3;
    const uint32_t valueAt = frame.Address(0), secondValueAt = frame.Address(4);
    if (listName == menu::kLobbyList)
    {
        // What the line is for stands in its data: a "target" that can be chosen in a window, or the name of an action
        Store32(valueAt, kNone);
        const uint32_t line = CallMethod(ctx, base, listPart, kGetLineNumber);
        if (True(CallMethod(ctx, base, data, kGetValue, line, menu::kTarget, valueAt)))
        {
            if (Load32(valueAt) != menu::kNetworkMode)
                return 0;
            // Without memory for it, the window doesn't open
            if (const uint32_t request = Call(ctx, base, menu_memory_allocate, kChooserSize); request != 0)
            {
                const uint32_t place = Load32(screen + kPlace), user = Load32(event + menu_events::kController), window = Call(ctx, base,
                    screen_get_window, screen);
                Call(ctx, base, screen_request_construct, request, menu::kPregameSelection, user, window, place);
                Store32(request + 60, kChoosesNetworkMode);
                Store32(request, kLobbyWindowFunctions);
                Store32(request + 48, Load32(screen + kOwnPlace));
                Call(ctx, base, menu_message_post, request);
            }
            return 1;
        }
        Store32(secondValueAt, kNone);
        const uint32_t lineAgain = CallMethod(ctx, base, listPart, kGetLineNumber);
        if (!True(CallMethod(ctx, base, data, kGetValue, lineAgain, names::kName, secondValueAt)))
            return 0;
        // An action, then
        const uint32_t action = Load32(secondValueAt);
        if (action == menu::kSwitchLobby)
        {
            if (const uint32_t request = Call(ctx, base, menu_memory_allocate, kRequestSize); request != 0)
            {
                const uint32_t place = Load32(screen + kPlace), window = Call(ctx, base, screen_get_window, screen);
                Call(ctx, base, screen_request_construct, request, menu::kPregameSwitchLobby, kAnyUser, window, place);
                Store32(request + 48, Load32(screen + kOwnPlace));
                // In that window the line of this kind of lobby is lit
                constexpr uint32_t kMultiplayer = 819;  // the game's name "multiplayer"
            constexpr uint32_t kKinds[] = {menu::kCampaign, menu::kMatchmaking, kMultiplayer, menu::kMapeditor};
                const uint32_t kind = CallMethod(ctx, base, screen, kGetLobbyKind);
                Store32(request + 32, menu::kSwitchLobby);
                Store32(request + 44, kind < std::size(kKinds) ? kKinds[kind] : menu::kTheater);
                Store32(request + 40, names::kName);
                Call(ctx, base, menu_message_post, request);
            }
            return 1;
        }
        if (action != menu::kStartGame)
            return 0;
        if (!True(Call(ctx, base, countdown_start_or_shorten, Load32(event + menu_events::kController), 6u, 4u)))
        {
            Call(ctx, base, menu_play_sound, 0u, Load32(screen + kErrorSound));
            return 1;
        }
        // Only somebody who plays alone and has a place for stored games can go on with such a game later
        const uint32_t onlyUser = Call(ctx, base, lobby_get_only_user);
        const bool isAlone = onlyUser <= kLastUser && Call(ctx, base, session_get_player_count) == 1;
        const bool canStore = isAlone && Call(ctx, base, controller_get_storage, onlyUser, 0u) != kNone;
        Barrier();
        Exchange(base, kResumingUser, canStore ? onlyUser : kNone);
        return 1;
    }
    if (listName != menu::kRoster)
        return 0;
    // The list with the players: open the page about the chosen one
    Store32(secondValueAt, kNone);
    const uint32_t line = CallMethod(ctx, base, listPart, kGetLineNumber);
    if (!True(CallMethod(ctx, base, data, kGetNumber, line, menu::kPlayerIndex, secondValueAt)))
        return 0;
    const uint32_t chosen = Call(ctx, base, network_session_get_player_entry, Load32(secondValueAt));
    if (chosen == 0)
        return 0;
    const uint32_t user = Load32(event + menu_events::kController), ownPlayer = Call(ctx, base, session_find_local_player, user);
    if (ownPlayer == kNone)
        return 0;
    const uint32_t own = Call(ctx, base, network_session_get_player_entry, ownPlayer);
    if (own == 0)
    {
        Call(ctx, base, menu_play_sound, 0u, Load32(screen + kErrorSound));
        return 0;
    }
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, kPlayerPageSize);
    if (memory == 0)
        return 0;
    const uint32_t place = Load32(screen + kPlace), window = Call(ctx, base, screen_get_window, screen);
    const uint32_t message = Call(ctx, base, player_page_message_new, memory, menu::kPlayerSelect, user, window, place, own, chosen);
    if (message == 0)
        return 0;
    Store32(message + 48, Load32(screen + kOwnPlace));
    Call(ctx, base, menu_message_post, message);
    return 1;
})

// Gives a player in the lobby the team that they have chosen, and tells all others about the player.
//   In:  r3 player: which player
//        r4 list: the list with the players, see namespace roster
//        r5 until: until when the list shows the new team, even if the others haven't answered yet
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F2B50, lobby_player_take_team, {
    const uint32_t player = ctx.r3.u32, list = ctx.r4.u32, until = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLastUser = 3;
    // Only players at this console can do that here
    const uint32_t user = Call(ctx, base, network_session_get_player_unit, player);
    if (user > kLastUser)
        return user;
    const uint32_t choice = list + roster::kPlayers + player * roster::kPlayerSize, team = Load32(choice + roster::kTeam);
    Barrier();
    Call(ctx, base, user_ask_for_team, user, team);
    const uint32_t last = Call(ctx, base, user_send_looks, user);
    // The choosing is over
    Store32(choice + roster::kShownUntil, until);
    Store8(choice, 0);
    Store32(choice + roster::kSince, 0);
    return last;
})

// Writes how many seconds are left until the game begins.
//   In:  r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1 if there is a countdown
// (name unconfirmed)
H3_REPLACE_INT(824F31D8, lobby_get_countdown_text, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t left = frame.Address(32), nothing = frame.Address(36);
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return 0;
    // The last second counts as 0, and it never goes below that
    Store32(nothing, 0);
    const uint32_t seconds = Call(ctx, base, session_get_countdown_seconds) - 1;
    Store32(left, seconds);
    Call(ctx, base, wide_text_print, textAt, capacity, kNumberFormat, Load32(int32_t(seconds) <= 0 ? nothing : left));
    return 1;
})

// Adds a line to the list for the way of playing together (alone, over the network, over the internet).
//   In:  r3 the list: {.., +268 the lines' texts, 48 letters each, .., +560 the lines, 408 bytes each, .., +1784 how many, +1788 its screen}
//        r4 textName: the name of the text
//        r5 helpName: the name of the explaining text
//        r6 mode: which way
//        r8 isPossible: whether it can be chosen
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F3C00, network_mode_list_add, {
    const uint32_t list = ctx.r3.u32, textName = ctx.r4.u32, helpName = ctx.r5.u32, mode = ctx.r6.u32, isPossible = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4560);
    constexpr uint32_t kTexts = 268, kLetters = 48, kLines = 560, kLineSize = 408, kCount = 1784, kScreen = 1788;
    constexpr uint32_t kModeKind = 7, kCanBeChosen = 2, kChosenInLobby = 5;  // (what the 5 means isn't known)
    const uint32_t text = frame.Address(416), help = frame.Address(2464), made = frame.Address(0);
    Store16(text, 0);
    Store16(help, 0);
    // Without its two texts there is no line
    const uint32_t hasText = CallMethod(ctx, base, Load32(list + kScreen), kGetText, textName, text);
    if (!True(hasText))
        return hasText;
    const uint32_t hasHelp = CallMethod(ctx, base, Load32(list + kScreen), kGetText, helpName, help);
    if (!True(hasHelp))
        return hasHelp;
    Call(ctx, base, ustrncpy, list + kTexts + Load32(list + kCount) * kLetters * 2, text, kLetters);
    Call(ctx, base, listed_file_construct, made, kModeKind, kNoText, help, True(isPossible) ? kCanBeChosen : kNone, kNone);
    // What only these lines have
    Store32(made + 400, mode);
    Store32(made + 404, kChosenInLobby);
    const uint32_t last = CopyLine(ctx, base, list + kLines + Load32(list + kCount) * kLineSize, made);
    Store32(list + kCount, Load32(list + kCount) + 1);
    return last;
})

// Gives a text for a line of the list of teams in the results of a match: the team's name, its place, or its score.
//   In:  r3 the list: {.., +268 which team each line shows, .., +332 how many}
//        r4 line: which line
//        r5 name: which text
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F5B00, match_event_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 560);
    // in the results, for each team: {.., +1 (byte) its place, +2 its score}
    constexpr uint32_t kLines = 268, kCount = 332, kTeams = 5936, kTeamSize = 4;
    const uint32_t results = Results(), text = frame.Address(0);
    Store16(text, 0);
    if (results == 0)
        return 0;
    // Is there such a line?
    if (Call(ctx, base, text_list_find_by_number, menu::kTeams) == 0 || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + kCount)))
        return 0;
    const uint32_t team = Load32(list + kLines + line * 4), entry = results + kTeams + team * kTeamSize;
    if (team == kNone)
        return 0;
    // The text is made here first, and copied then
    switch (name)
    {
    case names::kName:
        Call(ctx, base, engine_get_general_text, team, text);
        break;
    case menu::kResultsPlace:
        Call(ctx, base, place_get_text, Signed8(Load8(entry + 1)), text);
        break;
    case menu::kResultsScore:
        Call(ctx, base, engine_get_result_text, SignedShort(entry + 2), text, name);
        break;
    default:
        return 0;
    }
    Call(ctx, base, wchar_string_copy_1024, textAt, text);
    return 1;
})

// Compares two medals for sorting: the most remarkable kind comes first, then the first of its kind, then the medal that was won more often.
//   In:  r3 first: {(byte) the player, (byte) the medal, (2 bytes) how often}, all in one register
//        r4 second: the other
//   Out: r3 = 1 if the first belongs after the second
// (name unconfirmed)
H3_REPLACE_INT(824F5C20, medal_places_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    // (Both are kept in the caller's part of the stack, as the original does)
    const uint32_t home = ctx.r1.u32, firstAt = home + 20, secondAt = home + 28;
    Store32(firstAt, first);
    Store32(secondAt, second);
    constexpr uint32_t kOrderSize = 8;  // {the group, (2 bytes) the rank in it} for each medal
    const uint32_t secondMedal = Load8(secondAt + 1), firstMedal = Load8(firstAt + 1);
    const auto Group = [](uint32_t medal) { return int32_t(Load32(kMedalOrder + medal * kOrderSize)); };
    const auto Rank = [](uint32_t medal) { return Short(kMedalOrder2 + medal * kOrderSize); };
    // The smaller group comes first
    if (Group(firstMedal) != Group(secondMedal))
        return Group(firstMedal) > Group(secondMedal) ? 1 : 0;
    // In a group the larger rank
    if (Rank(firstMedal) != Rank(secondMedal))
        return Rank(firstMedal) < Rank(secondMedal) ? 1 : 0;
    // Then the one that was won more often, and at last the one with the larger number
    const int32_t secondCount = Short(secondAt + 2), firstCount = Short(firstAt + 2);
    if (firstCount != secondCount)
        return firstCount < secondCount ? 1 : 0;
    return firstMedal < secondMedal ? 1 : 0;
})

// Gives a text for a line of the list of medals: the medal with how often it was won, or the player's name.
//   In:  r3 the list: {.., +268 the medals: {(byte) player, (byte) medal, (2 bytes) count}, .., +280 how many}
//        r4 line: which line
//        r5 name: which text
//        r6 textAt: where to put the text
//   Out: r3 = 1 for a medal. For a player's name it is 0, even though the name was written (the original does the same)
// (name unconfirmed)
H3_REPLACE_INT(824F5F50, match_medal_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLines = 268, kCount = 280, kMedals = 58;
    constexpr uint32_t kPlayers = 1072, kPlayerSize = 304, kPlayerName = 216;  // in the results: {(byte) there was such a player, .., +216 the name}
    const uint32_t results = Results();
    if (results == 0 || int32_t(line) < 0 || int32_t(line) >= Short(list + kCount))
        return 0;
    const uint32_t entry = list + kLines + line * 4;
    if (name == names::kPlayerName)
    {
        const uint32_t player = results + kPlayers + Load8(entry) * kPlayerSize;
        if (Load8(player) != 0)
            Call(ctx, base, wchar_string_copy_1024, textAt, player + kPlayerName);
        return 0;
    }
    const uint32_t medal = Load8(entry + 1);
    if (name != menu::kPlayerMedal || medal >= kMedals)
        return 0;
    // The names of the medals are in the texts that all menus share. The count comes behind, such as " x3"
    const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get), texts = shared != 0 ? Load32(shared + 28) : kNone;
    if (texts == kNone)
        return 0;
    Call(ctx, base, text_list_read, texts, Load32(kMedalTexts + medal * 4), textAt);
    Call(ctx, base, wide_text_print_more, textAt, kTimesFormat, SignedShort(entry + 2));
    return 1;
})

// Finds the player with an account.
//   In:  r3 account: where the number of the account is, 8 bytes
//   Out: r3 = the player, or -1
// (name unconfirmed)
H3_REPLACE_INT(824F6088, mission_result_find_player, {
    const uint32_t account = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kAccount = 8, kAccountBytes = 8;
    // The search: {the element, +4 the table, +8 the handle of the last one, +12 its number}
    const uint32_t element = frame.Address(0), search = frame.Address(4), handle = frame.Address(8);
    Store32(frame.Address(12), kNone);
    Store32(handle, kNone);
    Store32(search, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(element, player);
        if (player == 0)
            return kNone;
        // The same account?
        if (CompareBytes(player + kAccount, account, kAccountBytes) == 0)
            return Load32(handle);
    }
})

// Finds the first arrow, written as "-->", in a text.
//   In:  r4 the text
//        r5 lengthAt: gets how many letters there are up to it, the arrow included, or the length of the text if it has none
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F68D8, text_find_arrow_end, {
    const uint32_t text = ctx.r4.u32, lengthAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kArrowBytes = 6;  // three letters, 2 bytes each
    const uint32_t arrow = frame.Address(0);
    Store64(arrow, Load64(kArrowSign));
    const uint32_t found = Call(ctx, base, game_wcsstr, text, arrow);
    // The difference is in bytes, but a letter has two
    Store32(lengthAt, found != 0 ? uint32_t(int32_t(found - text + kArrowBytes) >> 1) : Call(ctx, base, ustrlen, text));
    return 1;
})
