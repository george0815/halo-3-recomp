// Functions for menus: the pages with the files that a player shares over the internet, choosing a stored file to send it, giving it
// another name, and the page of a shared file.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7F08, stored_file_rename_begin);
H3_GAME_FUNCTION(821E8D88, film_head_is_in_order);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(82284A10, content_file_is_broken);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(8239DCE8, text_request_set);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(823B7708, task_list_add);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(823BB708, file_share_find_slot);
H3_GAME_FUNCTION(823BC240, file_share_update_deleting);
H3_GAME_FUNCTION(823D2510, friends_search_destroy);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82492858, picture_widget_show_line);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824B0A90, user_online_files_are_known);
H3_GAME_FUNCTION(824B18E0, online_file_page_is_own);
H3_GAME_FUNCTION(824B39A8, choose_file_page_continue_naming);
H3_GAME_FUNCTION(824B3D20, file_store_page_finish);
H3_GAME_FUNCTION(824B4050, text_narrow_256);
H3_GAME_FUNCTION(824B5700, shared_file_page_continue_loading);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::menu_pages;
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

    // Places in the game's memory
    constexpr uint32_t kNoSource = 0x820009C0;  // a place without a name
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0: makes a percentage of a part
    constexpr uint32_t kPlaceSearchFunctions = 0x8203E204;  // the functions of the request for a place
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kChooseFileFunctions = 0x820515C4;  // the functions of the window for choosing a file
    constexpr uint32_t kFileListFunctions = 0x82051A60;  // the functions of the list with one file
    constexpr uint32_t kRenameWork = 0x821EA490;  // the function that writes the name into the file
    constexpr uint32_t kFirstTransfer = 0x8308B648;  // the first of them

    constexpr uint32_t kMapVariant = 503;  // the game's own number for this name

    // What the pages of a player's file share have in common: {.., +64 the page's name, .., +200 its number}
    constexpr uint32_t kPageName = 64, kPageNumber = 200;
    // The stored files of each user of this console, 672 bytes each
    uint32_t StoredFilesOf(uint32_t user) { return kStoredFiles + user * 672; }

    // The files that a player shares: {.., +8 whose, +16 0 = known, .., +16408 how much room there is, .., +16420 how many places, .., +16944 the
    // places, 304 bytes each: {2 = a file is there, .., +40 the file's head, .., +256 its size}}
    namespace share
    {
        constexpr uint32_t kOwner = 8, kState = 16, kRoom = 16408, kCount = 16420, kPlaces = 16944, kPlaceSize = 304, kMostPlaces = 25;
        constexpr uint32_t kIsThere = 2, kHead = 40, kSize = 256;
    }

    // The stored files of one kind, for a list: {.., +268 the user, +272 the kind, .., +280 the lines, .., +81216 how many, +81220 (byte) 1 = read}.
    // A line has 536 bytes: {where the file is, .., +272 1 = in use, +280 its head: {.., +200 its size, ..}}
    namespace stored_list
    {
        constexpr uint32_t kUser = 268, kKind = 272, kLines = 280, kLineSize = 536, kIsUsed = 272, kHead = 280, kHeadSize = 248, kSizeInHead = 200;
        constexpr uint32_t kCount = 81216, kIsRead = 81220, kMostLines = 151;
    }

    // The page for choosing a stored file, to send it to a place of the file share
    namespace choosing
    {
        constexpr uint32_t kViewer = 6792, kOwner = 6800, kPlace = 6808, kUsed = 6812, kRoom = 6816, kKind = 6820, kFiles = 6824;
        constexpr uint32_t kDoes = 6828, kOrder = 6832, kWordCheck = 7352;
        enum Does : uint32_t { kNothing = 0, kChecksWords = 1, kAsksForName = 2, kAsksForNameInside = 3, kChangesFile = 4 };
        // The keyboard on the screen and what the player types: which line, the keyboard, the name, the work, 1 = finished, 1 = it worked
        constexpr uint32_t kLine = 9468, kKeyboard = 9472, kName = 9476, kWork = 9992, kIsFinished = 9996, kHasWorked = 10000;
        // Which kinds of files: also the numbers of the groups of stored files
        enum Kind : uint32_t { kFilms = 0, kFilmClips = 1, kMaps = 2, kScreenshots = 3, kRules = 4 };
    }

    // Work that another thread does: 1 to 3 while it goes on, 4 when it has worked
    bool IsGoingOn(int32_t state) { return state >= 1 && state <= 3; }
    constexpr int32_t kHasEnded = 4;

    // Copies the title of a file: 16 letters of 2 bytes, and the end
    void CopyTitle(uint32_t to, uint32_t from)
    {
        constexpr uint32_t kLetters = 16;
        for (uint32_t i = 0; i <= kLetters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    }
}

// Makes the lines of the list with a player's shared files anew: files that are there, files that are on their way, and one for the
// record.
//   In:  r3 the list: {.., +268 the shared files, +272 the user, .., +280 the lines, 304 bytes each: {kind, .., +8 the file}, ..,
//          +7880 how many, +7884 (byte) 1 = with the record}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824AFB30, shared_files_list_refresh, {
    const uint32_t list = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kShare = 268, kUser = 272, kLines = 280, kLineSize = 304, kFile = 8, kCount = 7880, kWithRecord = 7884;
    enum Line : uint32_t { kEmpty = 0, kOnItsWay = 1, kThere = 2, kRecord = 3 };
    constexpr uint32_t kRecordSize = 4176, kIsLoaded = 2;
    if (Load32(Load32(list + kShare) + share::kState) != 0)
        return list;
    Store32(list + kCount, 0);
    const auto NewLine = [&] { return list + kLines + Load32(list + kCount) * kLineSize; };
    // One line for each place where the player can put a file
    for (uint32_t slot = 0; int32_t(slot) < int32_t(Load32(Load32(list + kShare) + share::kCount)); ++slot)
    {
        const uint32_t shared = Load32(list + kShare), file = slot < share::kMostPlaces ? shared + share::kPlaces + slot * share::kPlaceSize : 0;
        Store32(NewLine(), kEmpty);
        // A file that is on its way counts more than the one that is there
        if (True(Call(ctx, base, file_share_find_slot, kFileTransferList, h3::native::Whole{Load64(shared + share::kOwner)}, slot,
            NewLine() + kFile)))
            Store32(NewLine(), kOnItsWay);
        else if (file != 0 && Load32(file) == share::kIsThere)
        {
            Store32(NewLine(), kThere);
            Call(ctx, base, memory_copy, NewLine() + kFile, file + share::kHead, 264u);
        }
        Store32(list + kCount, Load32(list + kCount) + 1);
    }
    // The last line shows the player's record, if it is there or can still be loaded
    if (Load8(list + kWithRecord) == 0 || int32_t(Load32(list + kCount)) <= 0)
        return ctx.r3.u32;
    const uint32_t user = Load32(list + kUser), offset = user * kRecordSize;
    Store32(kUserRecords + offset, user);
    if (Load8(kUserRecordIsThere + offset) == 0)
        return ctx.r3.u32;
    if (Load32(kUserRecordState + offset) == kIsLoaded || (Load8(kUserRecordLoads + offset) == 0 && Load64(kUserRecordAccount + offset) != 0))
    {
        Store32(NewLine(), kRecord);
        Store32(list + kCount, Load32(list + kCount) + 1);
    }
    return ctx.r3.u32;
})

// Counts how much room the shared files take, those on their way too, and shows whether one more fits.
//   In:  r3 screen: the page: {.., +6936 the shared files, .., +31488 how many bytes are used, or -1, +31492 how many places, ..,
//          +31501 (byte) 1 = the files are known, +31502 (byte) 1 = the page is busy}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824B1278, shared_files_page_count_space, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    constexpr uint32_t kShare = 6936, kUsedBytes = 31488, kUsedPlaces = 31492, kFilesAreKnown = 31501, kIsBusy = 31502;
    constexpr uint32_t kSizeOfTransfer = 224, kStateOfTransfer = 276, kSetText = 144;  // a transfer goes on in the states 1 to 4
    const uint32_t shared = screen + kShare, state = Load32(shared + share::kState);
    Store32(screen + kUsedPlaces, 0);
    Store32(screen + kUsedBytes, kNone);
    uint32_t roomLeft = 0;
    if (state == 0 && True(Call(ctx, base, online_file_page_is_own, screen)))
    {
        // Add the sizes of all files
        Store32(screen + kUsedBytes, 0);
        for (uint32_t slot = 0; int32_t(slot) < int32_t(Load32(shared + share::kCount)); ++slot)
            if (const uint32_t file = shared + share::kPlaces + slot * share::kPlaceSize; slot < share::kMostPlaces
                && Load32(file) == share::kIsThere)
            {
                Store32(screen + kUsedBytes, uint32_t(Load64(file + share::kSize)) + Load32(screen + kUsedBytes));
                Store32(screen + kUsedPlaces, Load32(screen + kUsedPlaces) + 1);
            }
        // The files that are being sent will need room, too
        const uint32_t facts = frame.Address(0);
        for (uint32_t transfer = 0; int32_t(transfer) < int32_t(Load32(kFileTransferCount)); ++transfer)
            if (True(Call(ctx, base, file_share_get_slot, kFileTransferList, transfer, facts)))
                if (const uint32_t goesOn = Load32(facts + kStateOfTransfer); goesOn >= 1 && goesOn <= 4)
                {
                    Store32(screen + kUsedPlaces, Load32(screen + kUsedPlaces) + 1);
                    Store32(screen + kUsedBytes, uint32_t(Load64(facts + kSizeOfTransfer)) + Load32(screen + kUsedBytes));
                }
        roomLeft = uint32_t(Load64(shared + share::kRoom)) - Load32(screen + kUsedBytes);
    }
    // Show the bar, its border and the text only when all is known
    const auto ShowIfKnown = [&](uint32_t kind, uint32_t name) {
        const bool isKnown = Load32(screen + kUsedBytes) != kNone && Load8(screen + kFilesAreKnown) != 0 && Load8(screen + kIsBusy) == 0;
        if (const uint32_t part = Call(ctx, base, widget_find_child, screen, kind, name); part != 0)
            Call(ctx, base, widget_set_visible, part, isKnown ? 1u : 0u);
    };
    ShowIfKnown(widgets::kPicture, menu::kProgress);
    ShowIfKnown(widgets::kPicture, menu::kProgressBorder);
    ShowIfKnown(widgets::kText, menu::kQuotaRemaining);
    // The text says how much is left, or that nothing is
    const uint32_t text = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kQuotaRemaining);
    if (text == 0)
        return 0;
    return CallMethod(ctx, base, text, kSetText, screen, int32_t(roomLeft) > 0 ? menu::kQuotaRemaining : menu::kNoQuotaRemaining);
})

// Writes how much of the first transfer is done, in percent, for a text of the menus.
//   In:  r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824B2068, transfer_get_percent_text, {
    const uint32_t textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2400);
    constexpr uint32_t kLock = 29, kTransferSize = 296, kPartDone = 292, kMostLetters = 1024;
    const uint32_t transfer = frame.Address(16), text = frame.Address(320);
    Store16(text, 0);
    if (int32_t(Load32(kFileTransferCount)) > 0)
    {
        // Another thread changes the transfers, so keep it out while copying
        Call(ctx, base, lock_take, kLock);
        Call(ctx, base, memory_copy, transfer, kFirstTransfer, kTransferSize);
        Call(ctx, base, lock_release, kLock);
    }
    // From 0 to 1 it becomes 0 to 100. (Without a transfer this is a leftover, but then the text isn't shown)
    const double part = Real(transfer + kPartDone), hundred = Real(kHundred);
    Call(ctx, base, wide_text_print_1024, text, kNumberFormat, ToWhole(Single(part * hundred)));
    Call(ctx, base, ustrncpy, textAt, text, std::min(capacity, kMostLetters));
    return 1;
})

// The player has chosen what kind of file goes to a place of the file share: opens the page for choosing one of these files.
//   In:  r3 screen: the page: {.., +64 its name, .., +200 its number, .., +6792 the viewer, +6800 the owner, +6808 the place, +6812 the used
//          room, +6816 the room}
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list on the screen
//        r7 data: its lines
//   Out: r3 = 1 if the line was one of its own
// (name unconfirmed)
H3_REPLACE_INT(824B23A8, shared_file_place_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Only the list with the kinds of files belongs to this function
    constexpr uint32_t kRequestSize = 96, kUserSize = 2512, kGetLine = 20, kGetValue = 52;
    if (listName != names::kCategory)
        return 0;
    // What does the chosen line stand for?
    const uint32_t chosen = frame.Address(0);
    Store32(chosen, kNone);
    if (!True(CallMethod(ctx, base, data, kGetValue, CallMethod(ctx, base, listPart, kGetLine), menu::kType, chosen)))
        return 0;
    uint32_t kind = 0;
    // Each kind of file has its own list on the next page
    switch (Load32(chosen))
    {
    case menu::kFilm:
        kind = choosing::kFilms;
        break;
    case menu::kFilmClip:
        kind = choosing::kFilmClips;
        break;
    case kMapVariant:
        kind = choosing::kMaps;
        break;
    case menu::kScreenshot:
        kind = choosing::kScreenshots;
        break;
    case names::kGameVariant:
        kind = choosing::kRules;
        break;
    default:
        return 1;
    }
    // Somebody without a place for their files has none to choose. (The original gets the user's number back from the address of their record)
    const uint32_t user = Load32(event + 16);
    if (!True(Call(ctx, base, allocation_is_live, StoredFilesOf(uint32_t(int32_t(user * kUserSize) / int32_t(kUserSize))))))
    {
        Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + kPageName), Load32(screen + kPageNumber));
        return 1;
    }
    // Ask for the page. It gets to know where the file is to go: viewer, owner, place, used room, room
    if (const uint32_t request = Call(ctx, base, menu_memory_allocate, kRequestSize); request != 0)
    {
        const uint32_t pageName = Load32(screen + kPageName), opensFor = Load32(event + 16), window = Call(ctx, base, screen_get_window, screen);
        Call(ctx, base, screen_request_construct, request, menu::kStartMenuHqServiceRecordFileShareChooseItem, opensFor, window, pageName);
        Copy(request + 64, screen + choosing::kViewer, 28);
        Store32(request + 92, kind);
        Store32(request, kChooseFileFunctions);
        Store32(request + 48, Load32(screen + kPageNumber));
        Call(ctx, base, menu_message_post, request);
    }
    return 1;
})

// Reads the stored files of one kind for a list, at most 151, and turns their order around: the newest first.
//   In:  r3 the list, see stored_list
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824B2608, stored_files_list_read, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 864);
    constexpr uint32_t kStateBits = 664, kFilesAreKnown = 2, kKindInHead = 184;
    const uint32_t isReadAt = list + stored_list::kIsRead, countAt = list + stored_list::kCount;
    if (Load8(isReadAt) != 0)
        return list;
    // Later, if the console doesn't know the user's files yet
    const uint32_t store = StoredFilesOf(Load32(list + stored_list::kUser));
    if (!True(Call(ctx, base, allocation_is_live, store)) || (Load32(store + kStateBits) & kFilesAreKnown) == 0)
        return ctx.r3.u32;
    const auto Line = [&](uint32_t line) { return list + stored_list::kLines + line * stored_list::kLineSize; };
    const uint32_t head = frame.Address(0);
    for (uint32_t file = Call(ctx, base, content_catalogue_first, store); file != kNone; file = Call(ctx, base, content_catalogue_next, store, file))
    {
        if (Load32(countAt) >= stored_list::kMostLines)
            break;
        // Only files that are whole and of the right kind
        if (True(Call(ctx, base, content_file_is_broken, store, file)) || !True(Call(ctx, base, content_file_get_description, store, file, head)) ||
            !True(Call(ctx, base, film_head_is_in_order, head)))
            continue;
        if (Call(ctx, base, stored_kind_get_group, Load32(head + kKindInHead)) != Load32(list + stored_list::kKind))
            continue;
        // A new line: where the file is, and what it says about itself
        if (!True(Call(ctx, base, content_file_get_place, store, file, Line(Load32(countAt)))))
            continue;
        Store32(Line(Load32(countAt)) + stored_list::kIsUsed, 1);
        Call(ctx, base, memory_copy, Line(Load32(countAt)) + stored_list::kHead, head, stored_list::kHeadSize);
        Store32(countAt, Load32(countAt) + 1);
    }
    // The newest ones shall stand first: exchange the first with the last, and so on
    const uint32_t kept = frame.Address(256);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(countAt)) / 2; ++i)
    {
        Call(ctx, base, memory_copy, kept, Line(i), stored_list::kLineSize);
        const uint32_t other = Line(Load32(countAt) - i - 1);
        Call(ctx, base, memory_copy, Line(i), other, stored_list::kLineSize);
        Call(ctx, base, memory_copy, other, kept, stored_list::kLineSize);
    }
    Store8(isReadAt, 1);
    return ctx.r3.u32;
})

// Takes the page for choosing a file apart, and gives its memory back if that is wanted. A request that still runs is stopped.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824B2AF8, choose_file_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWordCheckState = 6;
    const uint32_t check = screen + choosing::kWordCheck;
    const int32_t state = Short(check + kWordCheckState);
    Store32(check, kPlaceSearchFunctions);
    // The console's check of the words must not write into memory that is gone
    if (IsGoingOn(state))
        Call(ctx, base, system_task_cancel, check);
    // Then the page itself with all its parts
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, screen);
    return screen;
})

// Keeps the page for choosing a file up to date: marks files that are too large, and shows the picture of the chosen one.
//   In:  r3 screen: the page, see choosing
//        r4 time: the time of the menus
//   Out: r3 = whether the screen stays
// (name unconfirmed)
H3_REPLACE_INT(824B2ED0, choose_file_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kGetCount = 20, kGetLine = 20, kPicture = 300, kClose = 192;  // in a picture: the one that it shows now, or kNone
    const auto Files = [&] { return Load32(screen + choosing::kFiles); };
    // Say so if there is no file of this kind
    const bool isEmpty = Files() == 0 || (Load8(Files() + stored_list::kIsRead) != 0 && CallMethod(ctx, base, Files(), kGetCount, time) == 0);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    if (const uint32_t text = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kListEmpty); text != 0)
        Call(ctx, base, widget_set_visible, text, isEmpty ? 1u : 0u);
    if (Files() != 0 && list != 0)
    {
        const uint32_t preview = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kFileInfoBlock);
        // Go through the lines that can be seen
        bool isLoading = false;
        for (uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine); line != 0;
            line = Call(ctx, base, widget_get_next_line, line, 1u))
        {
            const uint32_t number = CallMethod(ctx, base, line, kGetLine), files = Files();
            // Is there a file, and does it still fit into the room that is left?
            const bool isThere = int32_t(number) >= 0 && int32_t(number) < int32_t(Load32(files + stored_list::kCount));
            const uint32_t head = isThere ? files + stored_list::kLines + number * stored_list::kLineSize + stored_list::kHead : 0;
            const auto RoomLeft = [&] {
                return uint64_t(int64_t(int32_t(Load32(screen + choosing::kRoom) - Load32(screen + choosing::kUsed))));
            };
            const bool fits = head != 0 && Load64(head + stored_list::kSizeInHead) <= RoomLeft();
            const uint32_t picture = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kMap);
            Call(ctx, base, widget_set_alternative_look, line, fits ? 0u : 1u);
            if (const uint32_t shown = Call(ctx, base, widget_find_child, line, widgets::kPicture, names::kMap); shown != 0)
                Call(ctx, base, widget_set_visible, shown, fits ? 1u : 0u);
            // Load the pictures one after the other: one more in each round
            if (picture != 0 && head != 0 && !isLoading && Load32(picture + kPicture) == kNone)
            {
                const uint32_t numberNow = CallMethod(ctx, base, line, kGetLine);
                Call(ctx, base, picture_widget_show_line, picture, Files(), numberNow, 1u);
                isLoading = Load32(picture + kPicture) != kNone;
            }
        }
        // And the large picture for the line that is lit
        if (preview != 0)
            if (const uint32_t picture = Call(ctx, base, widget_find_child, preview, widgets::kPicture, names::kMap); picture != 0)
            {
                const uint32_t line = Call(ctx, base, menu_list_get_data_line, list);
                Call(ctx, base, picture_widget_show_line, picture, Files(), line, 1u);
            }
    }
    // The title of the page depends on the kind of the files
    constexpr uint32_t kTitles[] = {menu::kFilm, menu::kFilmClip, kMapVariant, menu::kScreenshot, names::kGameVariant};
    if (const uint32_t kind = Load32(screen + choosing::kKind); kind < std::size(kTitles))
        Call(ctx, base, widget_give_to_child, screen, menu::kHeader, kTitles[kind]);
    // Go on with sending a file, or with its new name
    Call(ctx, base, file_store_page_finish, screen);
    Call(ctx, base, choose_file_page_continue_naming, screen);
    // Without the file share there is nothing to choose for
    const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
    if (!True(Call(ctx, base, user_online_files_are_known, controller)))
        CallMethod(ctx, base, screen, kClose, 0u, 1u);
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Begins to send the chosen file: takes its name and description, and lets the console check the words in them.
//   In:  r3 screen: the page, see choosing. The order at +6832: {whose file share, .., +16 the file's head, +24 the title, +56 the
//          description, .., +264 the path}
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//   Out: r3 = 1 if it was begun
// (name unconfirmed)
H3_REPLACE_INT(824B3348, choose_file_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6240);
    constexpr uint32_t kGetCount = 20, kGetText = 48, kOrderSize = 264, kHeadAt = 16, kTitleAt = 24, kDescriptionAt = 56, kPathAt = 264;
    // Only the list at the side has files to choose from
    if (listName != menu::kSidebar)
        return 0;
    const auto Files = [&] { return Load32(screen + choosing::kFiles); };
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSidebar);
    // Only if there are files, and no other work goes on
    if (Files() == 0 || int32_t(CallMethod(ctx, base, Files(), kGetCount)) <= 0 || list == 0
        || Load32(screen + choosing::kDoes) != choosing::kNothing)
        return 0;
    const uint32_t line = Call(ctx, base, menu_list_get_data_line, list), files = Files();
    const uint32_t words = frame.Address(0), title = frame.Address(16), description = frame.Address(2064), path = frame.Address(4112);
    Store16(title, 0);
    Store16(description, 0);
    Store16(path, 0);
    // Is there a file in this line, is it in order, and is there enough room for it?
    const auto MayBeSent = [&](uint32_t head) {
        const uint32_t room = Load32(screen + choosing::kRoom) - Load32(screen + choosing::kUsed);
        return Load64(head + stored_list::kSizeInHead) <= uint64_t(int64_t(int32_t(room))) && True(Call(ctx, base, film_head_is_in_order, head));
    };
    const uint32_t head = files + stored_list::kLines + line * stored_list::kLineSize + stored_list::kHead;
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(files + stored_list::kCount)) || !MayBeSent(head))
    {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesNotEnoughSpaceForUpload, 0u, 0u, Load32(event + 16), 0u, 1u);
        return 0;
    }
    const uint32_t order = screen + choosing::kOrder;
    Call(ctx, base, memory_fill, order, 0u, kOrderSize);
    // Without an account nobody has a file share
    if (Load64(screen + choosing::kOwner) == 0)
        return 0;
    // Its title, its description and its path
    const auto GetText = [&](uint32_t which, uint32_t name, uint32_t text) {
        return True(CallMethod(ctx, base, Files(), kGetText, which, name, text));
    };
    if (!GetText(line, names::kName, title) || !GetText(line, names::kDescription, description) ||
        !GetText(Call(ctx, base, menu_list_get_data_line, list), menu::kFilename, path))
        return 0;
    // The order: whose file share, which file, and what it is called there
    Store32(words, title);
    Store64(order, Load64(screen + choosing::kOwner));
    Store32(words + 4, description);
    Call(ctx, base, ustrncpy, order + kTitleAt, title, 16u);
    Call(ctx, base, string16_to_utf8, description, order + kDescriptionAt, 128u);
    Call(ctx, base, memory_copy, order + kHeadAt, head, stored_list::kHeadSize);
    Call(ctx, base, text_narrow_256, order + kPathAt, path);
    // Name and description are checked for bad words, in the language of the console. The page's update waits for the answer
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    const uint32_t check = screen + choosing::kWordCheck;
    Call(ctx, base, text_request_set, check, language, words, 2u);
    Call(ctx, base, shared_places_add, check);
    Store32(screen + choosing::kDoes, choosing::kChecksWords);
    return 1;
})

// Goes on with giving a stored file another name, on the disk or in the file itself: waits for what the player types, begins to change the
// file, and tells if that has failed.
//   In:  r3 screen: the page, see choosing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824B39A8, choose_file_page_continue_naming, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 3424);
    constexpr uint32_t kStateOfKeyboard = 6, kTyped = 16, kGetText = 48, kLetters = 256, kRequest = 9988;
    constexpr uint32_t kWorkOnFile = 5, kPriority = 8;
    const uint32_t does = Load32(screen + choosing::kDoes), keyboard = Load32(screen + choosing::kKeyboard);
    const auto Controller = [&] { return Call(ctx, base, widget_get_first_controller, screen); };
    if ((does == choosing::kAsksForName || does == choosing::kAsksForNameInside) && keyboard != 0)
    {
        // The player still types
        if (IsGoingOn(Short(keyboard + kStateOfKeyboard)))
            return screen;
        const uint32_t details = frame.Address(0), path = frame.Address(288), typed = frame.Address(544), reference = frame.Address(1056);
        const uint32_t widePath = frame.Address(1328), name = screen + choosing::kName;
        const auto GetPath = [&] {
            const uint32_t files = Load32(screen + choosing::kFiles);
            Store16(widePath, 0);
            return True(CallMethod(ctx, base, files, kGetText, Load32(screen + choosing::kLine), menu::kFilename, widePath));
        };
        if (Short(keyboard + kStateOfKeyboard) != kHasEnded || !GetPath())
        {
            // They have changed their mind, or the file is gone
            Store32(screen + choosing::kDoes, choosing::kNothing);
            return ctx.r3.u32;
        }
        // Take away the letters that a name of a file can't have
        Store8(path, 0);
        Call(ctx, base, wide_string_copy_256, typed, Load32(screen + choosing::kKeyboard) + kTyped);
        Call(ctx, base, file_name_clean, typed);
        Call(ctx, base, text_narrow_256, path, widePath);
        // Finds the file again by its path, and keeps the new name
        const auto FindFile = [&] {
            const uint32_t controller = Controller(), file = Call(ctx, base, content_catalogue_find_by_path, StoredFilesOf(controller),
                Call(ctx, base, file_reference_make, reference, path, 0u));
            Call(ctx, base, ustrncpy, name, typed, kLetters);
            return file;
        };
        const uint32_t worked = screen + choosing::kHasWorked, finished = screen + choosing::kIsFinished, workAt = screen + choosing::kWork;
        if (const uint32_t wanted = Load32(screen + choosing::kDoes); wanted == choosing::kAsksForName)
        {
            // First the file itself gets the name, then another thread writes it into the file
            Store32(screen + choosing::kDoes, choosing::kNothing);
            const uint32_t store = StoredFilesOf(Controller());
            if (!True(Call(ctx, base, allocation_is_live, store)) || !True(Call(ctx, base, stored_file_rename, store, Controller(), typed,
                Load32(screen + kRequest))))
                return ctx.r3.u32;
            if (const uint32_t file = FindFile(); file != kNone)
            {
                const uint32_t user = Controller();
                Barrier();
                Exchange(base, worked, 0u);
                Barrier();
                Exchange(base, finished, 0u);
                Store32(details, user);
                Store32(details + 4, file);
                Store32(details + 8, name);
                Store32(details + 12, 0);
                Store32(details + 16, worked);
                Store32(details + 20, finished);
                Store32(workAt, Call(ctx, base, file_work_add, kWorkOnFile, details, kPriority, kRenameWork, finished, 1u));
            }
            if (Load32(workAt) != kNone)
                Store32(screen + choosing::kDoes, choosing::kChangesFile);
        }
        else if (wanted == choosing::kAsksForNameInside)
        {
            // Only the name in the file is changed
            if (const uint32_t file = FindFile(); file != kNone)
                Store32(workAt, Call(ctx, base, stored_file_rename_begin, Controller(), file, 0u, name, worked, finished));
            Store32(screen + choosing::kDoes, Load32(workAt) != kNone ? choosing::kChangesFile : choosing::kNothing);
        }
        return ctx.r3.u32;
    }
    if (does != choosing::kChangesFile)
        return screen;
    // Is the work over?
    const auto Read = [](uint32_t at) {
        const uint32_t value = Load32(at);
        Barrier();
        return value;
    };
    if (Read(screen + choosing::kIsFinished) == 0)
        return screen;
    Store32(screen + choosing::kDoes, choosing::kNothing);
    Store32(screen + choosing::kWork, kNone);
    if (Read(screen + choosing::kHasWorked) != 0)
    {
        // It worked: the list must be read again
        const uint32_t files = Load32(screen + choosing::kFiles);
        Store32(files + stored_list::kCount, 0);
        Store8(files + stored_list::kIsRead, 0);
        return screen;
    }
    return Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesFileRenameFailed, 0u, 0u, Controller(), 0u, 1u);
})

// Takes the page of a shared file apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(824B42B0, shared_file_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The search for friends may still go on
    constexpr uint32_t kFriends = 8308;
    Call(ctx, base, friends_search_destroy, screen + kFriends);
    // Then the page itself with all its parts
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, screen);
    return screen;
})

// Gives the page of a shared file its data: a list with only one line, the file, and whether it is the user's own.
//   In:  r3 screen: the page: {.., +6792 the viewer, +6800 the owner, .., +6816 the file}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824B4320, shared_file_page_add_data, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kListSize = 616, kFile = 6816, kFileSize = 304, kFileInList = 272, kIsOwn = 576, kBegin = 4;
    Call(ctx, base, screen_make_lists, screen);
    // Take memory for it; without memory it is left out
    const uint32_t data = Call(ctx, base, menu_memory_allocate, kListSize);
    if (data == 0)
        return 0;
    // Whoever looks at their own file may delete it, for example
    const bool isOwn = Load64(screen + choosing::kViewer) == Load64(screen + choosing::kOwner);
    const uint32_t file = frame.Address(0);
    Call(ctx, base, memory_copy, file, screen + kFile, kFileSize);
    Store32(data + 4, 0);
    Store32(data + 264, 0);
    Store32(data, kFileListFunctions);
    Call(ctx, base, memory_copy, data + kFileInList, file, kFileSize);
    Store8(data + kIsOwn, isOwn ? 1 : 0);
    Store32(data + 612, 0);
    // The page keeps the list, if it could be set up
    return KeepList(ctx, base, screen, data, CallMethod(ctx, base, data, kBegin, menu::kItem));
})

// Keeps the page of a shared file up to date: deleting it, asking whether its owner is a friend, and whether the user is still online.
//   In:  r3 screen: the page: {.., +6800 the owner, .., +6880 the title, .., +7216 the order to delete, .., +7272 1 = that goes on, ..,
//          +8304 (byte) 1 = it is being deleted, +8308 the search for friends, .., +27932 what it does, +27936 the title for loading it}
//        r4 time: the time of the menus
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824B4510, shared_file_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    constexpr uint32_t kTitle = 6880, kDeleting = 7216, kDeletingGoesOn = 7272, kIsBeingDeleted = 8304, kNewTitle = 27936, kDoes = 27932;
    // The search: {functions, .., +6 (2 bytes) its state, +8 for which user, .., +16 the friends, 196 bytes each, .., +19616 how many}
    constexpr uint32_t kSearch = 8308, kState = 6, kUser = 8, kFriends = 16, kFriendSize = 196, kFriendCount = 19616, kReset = 28;
    constexpr uint32_t kUserSize = 2512, kSetText = 140, kClose = 192, kWindowSize = 72;
    // It loads the file, or loads it under another name. Both begin with the question whether the owner is a friend
    enum Does : uint32_t { kNothing = 0, kAsksForLoading = 1, kAsksForLoadingAs = 2, kLoads = 3, kLoadsAs = 4 };
    Call(ctx, base, screen_update_and_check_user, screen, time);
    if (const uint32_t titlePart = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kTitle); titlePart != 0)
        CallMethod(ctx, base, titlePart, kSetText, screen + kTitle);
    const auto FindWaitWindow = [&] { return Call(ctx, base, widget_find_child, screen, widgets::kScreen, menu::kInProgress); };
    const auto Close = [&](uint32_t page) { return CallMethod(ctx, base, page, kClose, 0u, 1u); };
    // Is the order to delete it finished?
    Call(ctx, base, file_share_update_deleting, screen + kDeleting);
    if (Load8(screen + kIsBeingDeleted) != 0)
    {
        const uint32_t waitWindow = FindWaitWindow();
        if (Load32(screen + kDeletingGoesOn) == 0)
        {
            // The file is gone, so all pages must ask for the shared files again, and this page closes
            if (waitWindow != 0)
                Close(waitWindow);
            Store8(kFileShareIsKnown, 0);
            Store8(kFileShareIsOld, 1);
            Store32(kFileShareVersion, Load32(kFileShareVersion) + 1);
            Close(screen);
            Store8(screen + kIsBeingDeleted, 0);
        }
        else if (waitWindow == 0)
            // Open the window that tells the user to wait
            if (const uint32_t window = Call(ctx, base, menu_memory_allocate, kWindowSize); window != 0)
            {
                Call(ctx, base, wait_window_request_construct, window, 255u, 4u, menu::kFileShareDeletingTitle, menu::kFileShareDeletingMessage);
                Store32(window + 48, Load32(screen + kPageNumber));
                Call(ctx, base, menu_message_post, window);
            }
    }
    // Only friends of the owner may load the file. Has the search for friends ended?
    const uint32_t does = Load32(screen + kDoes), search = screen + kSearch;
    if ((does == kAsksForLoading || does == kAsksForLoadingAs) && !IsGoingOn(Short(search + kState)))
    {
        Store32(screen + kDoes, kNothing);
        if (const uint32_t waitWindow = FindWaitWindow(); waitWindow != 0)
            Close(waitWindow);
        const auto Tell = [&](uint32_t alert) {
            Call(ctx, base, player_message_show, kPlayerMessages, alert, 0u, 0u, Load32(search + kUser), 0u, 1u);
        };
        if (Short(search + kState) != kHasEnded)
            Tell(alerts::kContentDownloadFriendsCheckFailed);
        else
        {
            // Is the owner among them? Friends who were only asked, or who have asked, don't count (the two highest bits)
            constexpr uint32_t kFriendBits = 24, kOnlyAsked = 0xC0000000;
            const uint32_t one = frame.Address(0), count = Load32(search + kFriendCount);
            const uint64_t owner = count != 0 ? Load64(screen + choosing::kOwner) : 0;
            bool isFriend = false;
            for (uint32_t i = 0; i < count && !isFriend; ++i)
            {
                Call(ctx, base, memory_copy, one, search + kFriends + i * kFriendSize, kFriendSize);
                isFriend = Load64(one) == owner && (Load32(one + kFriendBits) & kOnlyAsked) == 0;
            }
            if (isFriend)
            {
                CopyTitle(screen + kNewTitle, screen + kTitle);
                Store32(screen + kDoes, does == kAsksForLoadingAs ? kLoadsAs : kLoads);
                Close(screen);
            }
            else
                Tell(alerts::kContentDownloadRestrictedToFriends);
        }
        CallMethod(ctx, base, search, kReset);
    }
    Call(ctx, base, shared_file_page_continue_loading, screen);
    // The page closes when the user is no longer signed in to the service with an account of their own
    const uint32_t user = kConsoleUsers + Call(ctx, base, widget_get_first_controller, screen) * kUserSize;
    if (Load8(kHasStorage) != 0 && True(Call(ctx, base, local_user_is_online, user)) && !True(Call(ctx, base, user_is_online_guest, user)))
        return ctx.r3.u32;
    return Close(screen);
})

// Handles the answers to the questions of the page of a shared file: delete it, or load it under this or another name.
//   In:  r3 screen: the page: {.., +6792 the viewer, +6800 the owner, +6808 the place, .., +6820 the path, .., +6856 the file, .., +7216 the
//          order to delete: {the viewer, +8 the owner, +16 the place, +20 the path, 33 letters, .., +60 0}, .., +8304 (byte) 1 = it is being
//          deleted, .., +27928 the keyboard, +27932 what it does, +27936 the title}
//        r4 the event: {.., +16 the user, .., +24 the answer, from 0, +28 which question}
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(824B48A0, shared_file_page_handle_answer, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4432);
    constexpr uint32_t kPath = 6820, kFile = 6856, kDeleting = 7216, kIsBeingDeleted = 8304, kKeyboard = 27928, kDoes = 27932, kTitle = 27936;
    constexpr uint32_t kGetText = 124, kClose = 192, kDestroy = 28, kNothing = 0, kAsksForName = 6;
    const auto Keyboard = [&] { return Load32(screen + kKeyboard); };
    const uint32_t question = Load32(event + 28), answer = Load32(event + 24);
    switch (question)
    {
    case questions::kFileShareConfirmDeleteFromShare:
        if (answer == 0)
        {
            // Yes: note what is to be deleted. The page's update does the rest
            const uint32_t order = screen + kDeleting, place = Load32(screen + choosing::kPlace);
            const uint64_t owner = Load64(screen + choosing::kOwner), viewer = Load64(screen + choosing::kViewer);
            Store8(screen + kIsBeingDeleted, 1);
            Store32(order + 16, place);
            Store64(order + 8, owner);
            Store64(order, viewer);
            Call(ctx, base, csstrncpy, order + 20, screen + kPath, 33u);
            Store8(order + 52, 0);
            Store32(order + 60, 0);
        }
        return 1;
    case questions::kFileShareNameConflict:
        // A file with this name is already there
        Store32(screen + kDoes, kNothing);
        if (answer == 0)
        {
            // Another name: open the keyboard on the screen, with the name that it has now
            const uint32_t title = frame.Address(288), description = frame.Address(2336);
            Store16(title, 0);
            Store16(description, 0);
            CallMethod(ctx, base, screen, kGetText, menu::kRenameFile, title);
            CallMethod(ctx, base, screen, kGetText, menu::kRenameFileDescription, description);
            Store32(Keyboard() + 8, Load32(event + 16));
            Call(ctx, base, keyboard_task_set_text, Keyboard(), screen + kTitle);
            Call(ctx, base, keyboard_task_set_title, Keyboard(), title);
            Call(ctx, base, keyboard_task_set_description, Keyboard(), description);
            // At most 16 letters, and only those that a name can have
            Store32(Keyboard() + 1680, 16);
            Store32(Keyboard() + 12, 0x4001);
            if (True(Call(ctx, base, shared_places_add, Keyboard())))
                Store32(screen + kDoes, kAsksForName);
            else
                CallMethod(ctx, base, Keyboard(), kDestroy);
        }
        else if (answer == 1)
        {
            // The same name: load it in place of the other one, and close the page
            const uint32_t file = frame.Address(16);
            Call(ctx, base, memory_copy, file, screen + kFile, 264u);
            Store8(file + 8, 1);
            CopyTitle(file + 24, screen + kTitle);
            const uint64_t viewer = Load64(screen + choosing::kViewer), owner = Load64(screen + choosing::kOwner);
            const uint32_t place = Load32(screen + choosing::kPlace);
            Store8(frame.Address(7), 0);  // the ninth argument
            Store64(file, viewer);
            Call(ctx, base, task_list_add, kFileTransfers, 2u, file, kNoSource, screen + kPath, h3::native::Whole{viewer}, h3::native::Whole{owner},
                place);
            Store32(screen + kDoes, kNothing);
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        }
        return 1;
    case questions::kNeedToSelectStorageDeviceToSave:
        if (answer == 0)
            Call(ctx, base, user_begin_sign_in_check, Load32(event + 16));
        return 1;
    default:
        return 0;
    }
})
