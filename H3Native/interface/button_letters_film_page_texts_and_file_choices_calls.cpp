// Letters that look like the controller's buttons, a text of the page for film cameras, and what one can do with a shared file.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_menus.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(8220E3E8, buttons_set_usual);
H3_GAME_FUNCTION(822F5E40, storage_get_facts);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824B4FD0, shared_file_page_send_texts);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    using namespace h3::native::vars;

    // The page of a shared file: copies the file's name to where the name for loading is
    void TakeName(uint8_t* base, uint32_t screen)
    {
        constexpr uint32_t kFileName = 6880, kLoadName = 27936, kMostLetters = 17;
        for (uint32_t i = 0; i < kMostLetters; ++i)
        {
            const uint32_t letter = Load16(screen + kFileName + i * 2);
            Store16(screen + kLoadName + i * 2, letter);
            if (letter == 0)
                break;
        }
    }
}

// Writes the letter that looks like a button of the controller into a text: the button that does a certain thing for this user. The two
// bumpers (or triggers) in the middle blink through three pictures.
//   In:  r3 controller: the settings of its user count
//        r4 letter: which thing: 0xE443 to 0xE460
//        r5 text: where to write
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82494060, fill_in_button_picture, {
    enum { kStart = 10, kLeftOfMiddle = 8, kRightOfMiddle = 9 };      // buttons
    enum : int8_t { kJumpOrUse = -1, kNothing = -2 };                      // not one of the things a user can set
    constexpr uint32_t kFirstLetter = 0xE443, kSettingsSize = 52, kUnknown = '?', kHowBumpersWork = 16;
    // For each letter which of the settings says the button
    static constexpr int8_t kThings[30] = { 0, 1, 3, 2, 5, 17, 7, 8, 11, 12, 13, 14, 15, 16, 18, 19, kNothing, kNothing, kNothing, kNothing,
                                            kNothing, kNothing, kNothing, kNothing, kJumpOrUse, 3, 3, 4, 26, 6 };
    // The pictures of the buttons in the font. The two that blink have three each
    static constexpr uint16_t kPictures[16] = { 0xE106, 0xE107, 0xE108, 0xE109, 0xE10A, 0xE10B, 0xE10C, 0xE10D, 0xE133, 0xE136, 0xE100,
                                                0xE101, 0xE102, 0xE103, 0xE104, 0xE105 };
    const uint32_t letter = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2240 - 80);
    const uint32_t picture = frame.Address(0), blinking = frame.Address(4), settings = frame.Address(16), copy = frame.Address(80);
    const uint32_t user = Call(ctx, base, signed_in_user_find, ctx.r3.u32);
    // The user's settings, or the usual ones
    Store16(copy, 0);
    if (user != kNone)
        Call(ctx, base, memory_copy, settings, user * kSettingsSize + kButtonSettings, kSettingsSize);
    else
        Call(ctx, base, buttons_set_usual, settings);
    Store16(picture + 2, 0);
    Store16(picture, kUnknown);

    const int8_t thing = letter - kFirstLetter < std::size(kThings) ? kThings[letter - kFirstLetter] : int8_t(kNothing);
    uint32_t button = kNone;
    if (thing == kJumpOrUse)
        button = Load8(settings + kHowBumpersWork) != 1 ? 1 : 0;
    else if (thing != kNothing)
        button = Load8(settings + 8 + uint32_t(thing));
    if (button == kLeftOfMiddle || button == kRightOfMiddle)
    {
        // Three pictures, one after the other, twice in a second
        const uint32_t time = Load32(kMenuTime) % 500;
        Store16(blinking, kPictures[button] + (time < 166 ? 0 : time < 333 ? 1 : 2));
        Store16(blinking + 2, 0);
        Call(ctx, base, wchar_string_copy_1024, copy, blinking);
        Store16(picture, Load16(copy));
    }
    else if (button < std::size(kPictures))
    {
        Store16(picture, kPictures[button]);
    }
    return Call(ctx, base, wchar_string_copy_1024, text, picture);
})

// Gets the text that describes the line that is chosen on the page for the cameras of a film.
//   In:  r3 page: {.., +216 the part that has the attention, +220 (byte) it doesn't count, ..}
//        r4 to: gets the text
//        r5 capacity: the letters that fit
//   Out: r3 = 1 if there is a text
H3_REPLACE_INT(824BE670, film_camera_page_get_text, {
    constexpr uint32_t kList = 7, kFirstPart = 0x101F5, kParts = 5, kTextOfLine = 670, kMostLetters = 1024;
    const uint32_t page = ctx.r3.u32, to = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2240 - 80);
    const uint32_t value = frame.Address(0), buffer = frame.Address(16);
    // Which list is in use: the large one of the page, or one of the smaller ones?
    const uint32_t attention = Load8(page + 220) == 0 ? Load32(page + 216) : 0;
    const uint32_t active = attention != 0 ? Call(ctx, base, widget_find_own_list, attention) : 0;
    const uint32_t mainList = Call(ctx, base, widget_find_child, page, kList, menu::kSidebar);
    uint32_t data = mainList != 0 ? Call(ctx, base, list_widget_get_data, mainList) : 0, line = kNone;
    if (active == mainList && data != 0)
    {
        line = Call(ctx, base, menu_list_get_data_line, mainList);
    }
    else
    {
        // Or one of the five smaller lists: the first one that is in use
        uint32_t parts[kParts];
        for (uint32_t i = 0; i < kParts; ++i)
            parts[i] = Call(ctx, base, widget_find_child, page, kList, kFirstPart + i);
        uint32_t used = 0;
        for (uint32_t i = 0; i < kParts && used == 0; ++i)
            if (parts[i] != 0 && True(CallMethod(ctx, base, parts[i], 60)))
                used = parts[i];
        if (used == 0)
            return 0;
        data = Call(ctx, base, list_widget_get_data, used);
        line = Call(ctx, base, menu_list_get_data_line, used);
        if (data == 0 || line == kNone)
            return 0;
    }
    // Which text belongs to the line, and then the text itself
    if (!True(CallMethod(ctx, base, data, 52, line, kTextOfLine, value)) || Load32(value) == kNone)
        return 0;
    const uint32_t which = Load32(value);
    Store16(buffer, 0);
    if (!True(CallMethod(ctx, base, page, 124, which, buffer)))
        return 0;
    // As many letters as the caller has room for, but not more than there are here
    Call(ctx, base, ustrncpy, to, buffer, std::min(capacity, kMostLetters));
    return 1;
})

// Does what the chosen line of the page of a shared file says: recommend it, delete it, or load it under this or another name.
//   In:  r3 screen: the page: {.., +64 the window, .., +200 who asked for it, .., +6880 the name, .., +7072 (8 bytes) how big the file
//          is, .., +27932 what it does, .., +27936 the name to load it under}
//        r4 event: {.., +16 the user}
//        r5 list: which list was pressed
//        r6 button: the line that was pressed
//        r7 data: what the list shows
//   Out: r3 = 1 if it was handled
H3_REPLACE_INT(824B4AF8, shared_file_page_press_item, {
    // what the lines stand for
    enum { kLoad = menu::kDownload, kRecommend = menu::kRecommend, kDelete = menu::kDelete, kLoadUnderName = menu::kScreenshotsPreview };
    enum { kLoading = 3, kAsksForName = 4 };                                                       // what the page does then
    constexpr uint32_t kActionOfLine = 668, kUserSize = 72, kNoDisk = 0xCACACACA, kDiskNumbers = kStoredFilesAreReady + 2696;
    constexpr uint32_t kOneMegabyte = 0x100000;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, button = ctx.r6.u32, data = ctx.r7.u32;
    if (ctx.r5.u32 != menu::kItem)
        return 0;
    GuestFrame frame(ctx, base, 432 - 80);
    const uint32_t actionAt = frame.Address(0), kindOfDisk = frame.Address(16), sizeAt = frame.Address(24), freeAt = frame.Address(8);
    const uint32_t diskName = frame.Address(32);
    const uint32_t dataFunctions = Load32(data);
    // Which action belongs to the line that was pressed?
    const uint32_t line = CallMethod(ctx, base, button, 20);
    if (!True(CallIndirect(ctx, base, Load32(dataFunctions + 52), data, line, kActionOfLine, actionAt)))
        return 1;
    const uint32_t user = Load32(event + 16);
    const bool isSignedIn = Load8(kSignedInPlayers + 4 + user * kUserSize) != 0;
    const auto Say = [&](uint32_t text) { Call(ctx, base, player_message_show, kPlayerMessages, text, 0u, 0u, user, 0u, 1u); };
    // Where the user keeps their files: {which disk, ..}. Asks them to choose one if there is none
    const uint32_t disk = kStoredFiles + user * 672;
    const auto HasDisk = [&] {
        if (True(Call(ctx, base, allocation_is_live, disk)))
            return true;
        Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
        return false;
    };

    switch (Load32(actionAt))
    {
    case kLoad:
    {
        const uint64_t needed = Load64(screen + 7072) + kOneMegabyte;
        if (!HasDisk())
            return 1;
        uint64_t isFree = 0;
        if (True(Call(ctx, base, allocation_is_live, disk)))
        {
            const uint32_t which = Load32(disk);
            const uint32_t device = which <= 3 ? Load32(kDiskNumbers + which * 40 + 4) : kNoDisk;
            if (True(Call(ctx, base, storage_get_facts, device, kindOfDisk, sizeAt, freeAt, diskName, 128u)))
                isFree = Load64(freeAt);
        }
        // The file itself and one megabyte more must fit there
        if (isFree < needed)
        {
            Say(alerts::kOnlineFilesNotEnoughSpaceForDownload);
        }
        else if (!isSignedIn)
        {
            Say(alerts::kContentDownloadNotAllowed);
        }
        else
        {
            TakeName(base, screen);
            Store32(screen + 27932, kLoading);
        }
        return 1;
    }
    case kRecommend:
        Call(ctx, base, shared_file_page_send_texts, screen);
        CallMethod(ctx, base, screen, 192, 0u, 1u);  // closes the page
        return 1;
    case kDelete:
    {
        // Ask first
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 76u);
        if (memory == 0)
            return 1;
        const uint32_t kindOfMenu = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
        const uint32_t question = Call(ctx, base, question_request_construct, memory, user, window, kindOfMenu,
            questions::kFileShareConfirmDeleteFromShare, kindOfMenu);
        if (question != 0)
        {
            Store32(question + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, question);
        }
        return 1;
    }
    case kLoadUnderName:
        if (!HasDisk())
            return 1;
        if (!isSignedIn)
        {
            Say(alerts::kContentDownloadNotAllowed);
            return 1;
        }
        TakeName(base, screen);
        Store32(screen + 27932, kAsksForName);
        return 1;
    default:
        return 1;
    }
})
