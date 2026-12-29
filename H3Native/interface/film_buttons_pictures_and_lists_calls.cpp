// Functions for the buttons that steer a film, for the page that stores a picture from the game, for the page with a recorded clip, and
// for the lists that all menus use.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <iterator>
#include <algorithm>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E16F0, film_request_jump);
H3_GAME_FUNCTION(821E1750, film_begin_clip);
H3_GAME_FUNCTION(821E1848, film_save_clip);
H3_GAME_FUNCTION(821E1948, film_clip_save_with_name);
H3_GAME_FUNCTION(821E1A58, film_clip_delete);
H3_GAME_FUNCTION(821E1B58, film_end_if_playing);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(821E2300, film_begin_again);
H3_GAME_FUNCTION(821E2DA0, film_set_speed);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(822110C8, file_upload_end);
H3_GAME_FUNCTION(82280698, film_clip_end);
H3_GAME_FUNCTION(82280770, film_clip_go_back);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8245EE28, picture_format_to_system);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82483D68, online_ask_to_sign_in);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(824865F8, ui_find_child_by_key);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82487390, text_draw_with_fonts);
H3_GAME_FUNCTION(82489610, menu_part_place);
H3_GAME_FUNCTION(82489BF8, widget_read_layout);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B6D0, widget_find_outer_group);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B808, menu_part_get_color);
H3_GAME_FUNCTION(8248BAF0, widget_call_parent_116);
H3_GAME_FUNCTION(8248BC60, widget_remove_child);
H3_GAME_FUNCTION(82493258, wide_text_has_symbols);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(824E0718, picture_store_page_make_name);
H3_GAME_FUNCTION(824E08D8, picture_store_page_make_description);
H3_GAME_FUNCTION(824E1460, menu_make_parts);
H3_GAME_FUNCTION(824E1668, list_widget_find_inner_list);
H3_GAME_FUNCTION(824E1E70, list_widget_move_in_field);
H3_GAME_FUNCTION(824E2118, list_widget_move);
H3_GAME_FUNCTION(824E2788, menu_list_count);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2AF8, list_widget_choose);
H3_GAME_FUNCTION(824E2D20, list_widget_choose_data_line);
H3_GAME_FUNCTION(824E2FD8, list_widget_make_inner_list);
H3_GAME_FUNCTION(824E3600, list_description_initialize);
H3_GAME_FUNCTION(824EF958, dynamic_picture_set_memory);
H3_GAME_FUNCTION(824EFD98, dynamic_picture_pack);
H3_GAME_FUNCTION(824EFFF8, dynamic_picture_forget);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x82000A74;  // an empty text
    constexpr uint32_t kPictureOwner = 0x82F02DA8;  // whose picture it is
    constexpr uint32_t kPictureUsers = 0x82F02DAC;  // how many use it

    constexpr uint32_t kGetChosenLine = 20;                                     // a function of a list on the screen
    enum ListFunction : uint32_t { kCountLines = 20, kFirstLine = 24, kNextLine = 28, kGetNumber = 44, kGetName = 52 };  // of a list with data
    constexpr uint32_t kPageGetText = 124, kPageClose = 192;                      // functions of a page
    constexpr uint32_t kUserSize = 2512, kStoredFilesSize = 672;

    // Which line of a list was pressed: the name in its column "item", or kNone. room: 4 bytes for the answer
    uint32_t PressedItem(PPCContext& ctx, uint8_t* base, uint32_t listPart, uint32_t data, uint32_t room)
    {
        Store32(room, kNone);
        const uint32_t line = CallMethod(ctx, base, listPart, kGetChosenLine);
        return True(CallMethod(ctx, base, data, kGetName, line, menu::kItem, room)) ? Load32(room) : kNone;
    }

    // Hands a text over to the page, if there is one
    uint32_t GiveText(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from, uint32_t size)
    {
        if (int32_t(Call(ctx, base, wide_text_get_length, from)) <= 0)
            return 0;
        Call(ctx, base, ustrncpy, to, from, size);
        return 1;
    }

    // Where a user's stored files are. (The game goes from the user's record back to the number of the user)
    uint32_t StoredFilesOf(uint32_t user) { return kStoredFiles + Divide(user * kUserSize, kUserSize) * kStoredFilesSize; }

    // Something with the film didn't work: the player is told so. what: which problem
    void NoteFilmProblem(uint32_t what)
    {
        if (Load8(kFilmHasProblem) != 0)
            return;
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, what);
    }

    // What is being done with a piece of a film (kClipState)
    enum ClipState : uint32_t { kIsRecorded = 3, kIsThere = 4, kIsPlayed = 6 };
}

// One of the buttons that steer a film was pressed: one part back or on, begin or end a clip, play, stand still, leave, begin again.
//   In:  r3 screen: the bar
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DEFD0, film_bar_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (listName != menu::kButtonList)
        return 0;
    // What more than one button needs
    const uint32_t user = Load32(event + menu_events::kController);
    const auto NotPossible = [&] { Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364)); };
    const auto StopFilm = [&](uint32_t second) {
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, film_set_speed, 0u, 1u);
    };
    const auto SetSpeed = [&](uint32_t speed) {
        ctx.f1.f64 = Real(speed);
        Call(ctx, base, film_request_speed);
    };
    // The buttons that only steer the film are done at once
    switch (PressedItem(ctx, base, listPart, data, frame.Address(0)))
    {
    case menu::kSkipBack: Call(ctx, base, film_request_jump, 1u); return 1;
    case menu::kSkipForward: Call(ctx, base, film_request_jump, 2u); return 1;
    case menu::kPlayFilm: SetSpeed(kOne); return 1;
    case menu::kPauseFilm: SetSpeed(kZero); return 1;
    case menu::kReplayFilm: Call(ctx, base, film_begin_again); return 1;
    case menu::kRecordClip:
        // Only for users who can store it
        if (Load8(kHasStorage) != 0 && True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * kUserSize)))
            Call(ctx, base, film_begin_clip);
        else
            NotPossible();
        return 1;
    case menu::kStopRecording:
        if (Call(ctx, base, film_clip_get_state) != kIsRecorded)
            return 1;
        if (True(Call(ctx, base, film_is_watched)) && Load32(kClipState) == kIsRecorded)
        {
            // The film stands still while the player thinks about what to do with the piece
            if (const uint32_t isGood = Call(ctx, base, film_clip_end); True(isGood))
                StopFilm(isGood);
            else
                NoteFilmProblem(5);
        }
        return 1;
    case menu::kEndPreview:
        if (Call(ctx, base, film_clip_get_state) != kIsPlayed)
            return 1;
        if (True(Call(ctx, base, film_is_watched)) && Load32(kClipState) == kIsPlayed)
            // (it must have begun)
            if (const uint32_t begin = Call(ctx, base, game_or_film_position_get); int32_t(Load32(kFilmTick)) > int32_t(begin))
            {
                Store32(kClipState, kIsThere);
                StopFilm(begin);
            }
        return 1;
    case menu::kEject: AskQuestion(ctx, base, screen, user, questions::kInGameExitFilmPlayback, true); return 1;
    case menu::kTakeScreenshot:
    case menu::kTakeScreenshotUpload: break;
    default: return 0;  // the buttons that can't be used now
    }
    // Take a picture. It is stored among the user's files, so they must be signed in, and no other file may be on its way
    const uint32_t userRecord = kConsoleUsers + user * kUserSize;
    if (!True(Call(ctx, base, allocation_is_live, StoredFilesOf(user))))
    {
        Call(ctx, base, online_ask_to_sign_in, user, Load32(screen + 64), Load32(screen + 200));
        return 1;
    }
    // Signed in, but there is nothing that the picture could be stored on
    if (Load8(kHasStorage) == 0 || !True(Call(ctx, base, user_is_signed_in, userRecord)))
    {
        NotPossible();
        return 1;
    }
    const uint32_t helper = Load32(kNetworkHelper);
    if (helper == 0 || Load32(helper + 3020) != 0)
        return 1;
    // The page that takes the picture replaces this one. (Without memory nothing happens)
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
    if (message == 0)
        return 1;
    const uint32_t controller = Load32(event + menu_events::kController), window = Call(ctx, base, screen_get_window, screen);
    Call(ctx, base, screen_request_construct, message, menu::kSavedFilmTakeScreenshot, controller, window, menu::kTopMost);
    Call(ctx, base, menu_message_post, message);
    CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
    return 1;
})

// The answer to the question whether to leave the film. If a new film is still being recorded, one more question follows.
//   In:  r3 screen: the bar
//        r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824DF458, film_bar_handle_answer, {
    const uint32_t screen = ctx.r3.u32, answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t question = Load32(answerHandle + 28);
    uint32_t chosen = 0;
    if (question == questions::kInGameExitFilmPlayback)
    {
        if (Load32(answerHandle + 24) == 0)
        {
            const uint32_t recorder = Load32(kNetworkHelper);
            // The recorder holds something: ask about it.
            if (recorder != 0 && Load32(recorder + 3020) != 0)
                AskQuestion(ctx, base, screen, Load32(answerHandle + 16), questions::kScreenshotUploadingEndSession, false);
            else
                Call(ctx, base, film_end_if_playing);
        }
        chosen = 1;
    }
    else
    {
        // Leave the film.
        if (question == questions::kScreenshotUploadingEndSession)
        {
            if (Load32(answerHandle + 24) == 0)
            {
                Call(ctx, base, file_upload_end, Load32(kNetworkHelper));
                Call(ctx, base, film_end_if_playing);
            }
            chosen = 1;
        }
    }
    uint32_t answer = chosen;
    if (!True(chosen))
    {
        answer = 0;
        // The question about signing in.
        if (Load32(answerHandle + 28) == questions::kNeedToSelectStorageDeviceToSave)
        {
            if (Load32(answerHandle + 24) == 0)
                Call(ctx, base, user_begin_sign_in_check, Load32(answerHandle + 16));
            return 1;
        }
    }
    return answer;
})

// Writes the difficulty of the mission.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DF578, picture_store_page_fill_difficulty, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t itsText = frame.Address(0);
    uint32_t name = names::kNormal;
    // The difficulty of the game that is running. Everything unknown counts as normal
    switch (SignedShort(TlsSlot(ctx, kGame) + 332))
    {
    case 0: name = names::kEasy; break;
    case 2: name = names::kHeroic; break;
    case 3: name = names::kLegendary; break;
    default: break;
    }
    WriteSharedText(ctx, base, itsText, name);
    // Hand it over in the language of the console
    return GiveText(ctx, base, text, itsText, size);
})

// Writes what is played: the campaign, or the kind of game.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DF6A8, picture_store_page_fill_game_kind, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2080);
    enum GameMode : uint32_t { kCampaign = 1, kAgainstOthers = 2 };
    // The kinds of games, from 1 on
    constexpr uint32_t kKinds[] = {names::kCaptureTheFlag, names::kSlayer, names::kOddball, names::kKingOfTheHill, names::kSandbox, names::kVip,
        names::kJuggernaut, names::kTerritories, names::kAssault, names::kInfection};
    const uint32_t itsText = frame.Address(0);
    Store16(itsText, 0);
    const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
    if (mode == kCampaign)
        WriteSharedText(ctx, base, itsText, menu::kCoop);
    else if (mode == kAgainstOthers)
    {
        // The kind stands at the beginning of the rules
        const uint32_t kind = Load32(TlsSlot(ctx, kGame) + 568);
        WriteSharedText(ctx, base, itsText, kind >= 1 && kind <= std::size(kKinds) ? kKinds[kind - 1] : names::kUnknown);
    }
    return GiveText(ctx, base, text, itsText, size);
})

// Writes the name of the mission or of the map.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824DF940, picture_store_page_fill_map, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2976);
    enum GameMode : uint32_t { kCampaign = 1, kAgainstOthers = 2 };
    const uint32_t level = frame.Address(0), itsName = frame.Address(864);
    const uint32_t scenario = Load32(kScenario);
    Store16(itsName, 0);
    // The missions and the maps have lists of their own, with the names in the language of the console {.., +8 the name, ..}
    const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
    const uint32_t levels = mode == kCampaign ? kCampaignLevels : mode == kAgainstOthers ? kMatchLevels : 0;
    if (levels != 0 && True(Call(ctx, base, level_table_find, Load32(levels), Load32(scenario + 8), level)))
        Call(ctx, base, wchar_string_copy_1024, itsName, level + 8);
    // Without a name the text stays as it was
    return GiveText(ctx, base, text, itsName, size);
})

// Makes the four pieces of text that the page for storing a picture fills in.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DFA78, picture_store_page_make_fill_ins, {
    constexpr uint32_t kDifficultyInfoWord = 0x820500D4, kGameInfoWord = 0x820501AC, kMapInfoWord = 0x820501EC, kTimestampInfoWord = 0x82055D04,
        kPictureStorePageFillDifficulty = 0x824DF578, kPictureStorePageFillGameKind = 0x824DF6A8, kPictureStorePageFillMap = 0x824DF940,
        kDateGetTextNow = 0x824DFA10;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Texts of the page can contain these words. For each of them a function writes what stands there in the end
    AddFillIn(ctx, base, screen, kDifficultyInfoWord, kPictureStorePageFillDifficulty);
    AddFillIn(ctx, base, screen, kGameInfoWord, kPictureStorePageFillGameKind);
    AddFillIn(ctx, base, screen, kMapInfoWord, kPictureStorePageFillMap);
    return AddFillIn(ctx, base, screen, kTimestampInfoWord, kDateGetTextNow);
})

// Closes the page for storing a picture, lets go of the picture, and lights the button for pictures in the film's bar.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824DFBF0, picture_store_page_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, screen_close_and_free, screen);
    // The last one who needs the picture lets it go
    if (Load32(kStoredPicture) != 0)
    {
        const uint32_t usersLeft = Load32(kPictureUsers) - 1;
        Store32(kPictureUsers, usersLeft);
        if (usersLeft == 0)
            Store32(kPictureOwner, 0);
        Store32(kStoredPicture, 0);
    }
    Store32(kStoredPictureStart, 0);
    Store32(kStoredPictureData, 0);
    Store32(kSmallPicture, 0);
    // Open the film's bar again, with the light on the button for pictures. (Without memory it stays closed)
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
    if (message == 0)
        return 0;
    Call(ctx, base, screen_request_construct, message, menu::kSavedFilmControlPad, 255u, 4u, Load32(screen + 64));
    Store32(message + 32, menu::kButtonList);
    Store32(message + 40, menu::kItem);
    Store32(message + 44, menu::kTakeScreenshot);
    return Call(ctx, base, menu_message_post, message);
})

// A line of the page for storing a picture was pressed: store it, store it with the user's own texts, or leave.
//   In:  r3 screen: the page {.., +6792 what goes on, +6796 the user}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824E05A0, picture_store_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    enum State : uint32_t { kWaitsForChoice = 2, kAsksForName = 3, kStores = 7 };
    if (listName != menu::kScreenshotOptionList)
        return 0;
    const uint32_t state = screen + 6792, user = screen + 6796;
    switch (PressedItem(ctx, base, listPart, data, frame.Address(0)))
    {
    case menu::kSaveAs:
        // With texts that the user writes
        if (Load32(state) == kWaitsForChoice)
        {
            Store32(user, Load32(event + menu_events::kController));
            Store32(state, kAsksForName);
        }
        return 1;
    case menu::kSaveAuto:
        // With the texts that the game thinks of
        if (Load32(state) == kWaitsForChoice)
        {
            Store32(user, Load32(event + menu_events::kController));
            Call(ctx, base, picture_store_page_make_name, screen);
            Call(ctx, base, picture_store_page_make_description, screen);
            Store32(state, kStores);
        }
        return 1;
    case menu::kDiscard:
        if (Load32(state) == kWaitsForChoice)
        {
            CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
            // The button was meant for this page, not for the film behind it
            if (const uint32_t controller = Load32(event + menu_events::kController); controller != kNone)
                Store8(kButtonAIsUsed + (controller << 8), Load8(kButtonAIsUsed + (controller << 8)) | 1);
        }
        return 1;
    default: return 0;
    }
})

// Thinks of a name for a picture: from the kind of game, with a number that isn't used yet.
//   In:  r3 screen: the page {.., +6796 the user, .., +7060 the name, 16 letters}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E0718, picture_store_page_make_name, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2112);
    constexpr uint32_t kLetters = 16, kPictureKind = 13;
    // The patterns by the mode of the game. (A mission has mode 1 and so gets the name of a multiplayer game; that is how the original does it)
    constexpr uint32_t kPatterns[] = {
        menu::kDefaultTitleCampaign, menu::kDefaultTitleMultiplayer, menu::kDefaultTitleMultiplayer, menu::kDefaultTitleEditor};
    const uint32_t isTooLong = frame.Address(0), pattern = frame.Address(16), name = screen + 7060;
    Store16(pattern, 0);
    const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
    bool isGood = false;
    if (mode < std::size(kPatterns))
    {
        Store8(isTooLong, 0);
        SetToZero(name, kLetters * 2);
        CallMethod(ctx, base, screen, kPageGetText, kPatterns[mode], pattern);
        // Drawing the text without a place for it fills in the words of the pattern, and says whether it fits
        isGood = True(Call(ctx, base, text_draw_with_fonts, pattern, name, kLetters, isTooLong, Load32(screen + 200))) && Load8(isTooLong) == 0
            && True(Call(ctx, base, wide_text_has_symbols, name)) && True(Call(ctx, base, text_replace_special_characters, kNone, name, kLetters));
        if (isGood)
            Call(ctx, base, stored_file_make_name_free, Load32(screen + 6796), kPictureKind, name, kLetters);
    }
    // It didn't work: an empty name
    if (!isGood)
        CopyText(name, kEmptyText, kLetters);
    return ctx.r3.u32;
})

// Thinks of a description for a picture, from the kind of game.
//   In:  r3 screen: the page {.., +7092 the description, 128 letters}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E08D8, picture_store_page_make_description, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2112);
    constexpr uint32_t kLetters = 128;
    // (see picture_store_page_make_name)
    constexpr uint32_t kPatterns[] = {menu::kDefaultDescriptionCampaign, menu::kDefaultDescriptionMultiplayer,
        menu::kDefaultDescriptionMultiplayer, menu::kDefaultDescriptionEditor};
    const uint32_t isTooLong = frame.Address(0), pattern = frame.Address(16), description = screen + 7092;
    Store16(pattern, 0);
    Store8(isTooLong, 1);
    const uint32_t mode = Load32(TlsSlot(ctx, kGame) + 16);
    bool isGood = false;
    if (mode < std::size(kPatterns))
    {
        Call(ctx, base, memory_fill, description, 0u, kLetters * 2);
        CallMethod(ctx, base, screen, kPageGetText, kPatterns[mode], pattern);
        // Fill in the words of the pattern
        Call(ctx, base, text_draw_with_fonts, pattern, description, kLetters, isTooLong, Load32(screen + 200));
        // If it has special letters, texts are put in their place. (Most descriptions have none, and are good as they are)
        const bool hasSymbols = True(Call(ctx, base, wide_text_has_symbols, description));
        isGood = Load8(isTooLong) == 0;
        if (isGood && hasSymbols)
            isGood = True(Call(ctx, base, text_replace_special_characters, kNone, description, kLetters));
    }
    // It didn't work: an empty one
    if (!isGood)
        CopyText(description, kEmptyText, kLetters);
    return ctx.r3.u32;
})

// Makes a small copy of the taken picture for the page, and packs it like a picture file.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824E0BE0, picture_store_page_make_small_picture, {
    GuestFrame frame(ctx, base, 224);
    constexpr uint32_t kLockOfPictures = 20, kFormat = 11;  // the format: 4 bytes for each point
    // A picture that is made while the game runs {.., +4 where from, .., +60 (byte) 1 = has memory, .., +68 (byte) 1 = is loaded, .., +84 the
    // console's record}. It is empty at first
    const uint32_t picture = frame.Address(32), consoleRecord = picture + 84;
    const uint32_t width = SignedShort(kSmallPictureWidth), size = Load32(kStoredPictureSize), pixels = Load32(kStoredPictureData);
    SetToZero(picture, 8);
    Store8(picture + 8, 0);
    Store8(picture + 60, 0);
    Store8(picture + 68, 0);
    SetToZero(picture + 72, 12);
    Store32(picture + 52, kNone);
    Store32(picture + 64, kNone);
    const uint32_t height = SignedShort(kSmallPictureHeight);
    // The picture chip's part of the program must not touch the memory now
    Call(ctx, base, lock_take, kLockOfPictures);
    const uint32_t systemFormat = Call(ctx, base, picture_format_to_system, kFormat, 0u, 0u);
    // (the rest of the arguments is on the stack)
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(4), 0);
    Store8(picture + 8, 0);
    Store32(frame.Address(12), consoleRecord);
    // The console wants a width that divides by 64
    const uint32_t wideEnough = (width + 63) & ~63u;
    if (Call(ctx, base, texture_describe_flat, wideEnough, height, 1u, 4u, systemFormat, 0u, 0u, kNone) != 0)
    {
        Call(ctx, base, dynamic_picture_set_memory, picture, wideEnough, height, pixels, size);
        Store8(picture + 68, 1);
    }
    Call(ctx, base, lock_release, kLockOfPictures);
    // Pack it, with memory for the work
    const uint32_t file = Load32(kSmallPicture) + 328, fileRoom = Load32(kSmallPictureRoom);
    const uint32_t workMemory = Load32(kPackedPicture), workSize = Load32(kPackedPictureRoom);
    Call(ctx, base, lock_take, kLockOfPictures);
    const uint32_t isPacked = Call(ctx, base, dynamic_picture_pack, picture, 0u, 0u, file, fileRoom, workMemory, workSize, kPackedPictureSize);
    Call(ctx, base, lock_release, kLockOfPictures);
    Store8(kPackedPictureIsThere, isPacked);
    return Call(ctx, base, dynamic_picture_forget, picture);
})

// Makes the lists for the page with a recorded clip.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824E0F58, clip_page_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    return Call(ctx, base, screen_make_lists, screen);
})

// Closes the page with a recorded clip, and lights the right button in the film's bar.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824E0F60, clip_page_close, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kIsPreviewed = 5;
    Call(ctx, base, screen_close_and_free, screen);
    // Open the film's bar again. (Without memory it stays closed)
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
    if (message == 0)
        return message;
    Call(ctx, base, screen_request_construct, message, menu::kSavedFilmControlPad, 255u, 4u, Load32(screen + 64));
    // The light goes to what the player will want next: end the look at the clip, or stop or play the film
    const uint32_t state = Call(ctx, base, film_clip_get_state);
    const bool isClipShown = state == kIsPreviewed || state == kIsPlayed;
    Store32(message + 44, isClipShown ? menu::kEndPreview : Real(kFilmSpeed) > Real(kZero) ? menu::kPauseFilm : menu::kPlayFilm);
    Store32(message + 32, menu::kButtonList);
    Store32(message + 40, menu::kItem);
    return Call(ctx, base, menu_message_post, message);
})

// Keeps the page with a recorded clip up to date.
//   In:  r3 screen: the page
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824E1040, clip_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// A button was pressed on the page with a recorded clip; two of them are left to the film.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824E1048, clip_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    const uint32_t button = Load32(event + menu_events::kButton);
    if (button != menu_events::kB && button != menu_events::kY)
        return Call(ctx, base, screen_press_button, screen, event);
    // B and Y belong to the film
    return 0;
})

// A line of the page with a recorded clip was pressed: throw it away, watch it, or store it.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824E1080, clip_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (listName != menu::kSnippetOptionList)
        return 0;
    // All but the last case close the page afterwards
    switch (PressedItem(ctx, base, listPart, data, frame.Address(0)))
    {
    case menu::kSnippetDiscard: Call(ctx, base, film_clip_delete); break;
    case menu::kSnippetPreview:
        // Look at it once more: go back to its beginning, and wait there
        if (True(Call(ctx, base, film_is_watched)) && Load32(kClipState) == kIsThere)
        {
            if (const uint32_t isGood = Call(ctx, base, film_clip_go_back); True(isGood))
            {
                ctx.f1.f64 = Real(kZero);
                Call(ctx, base, film_set_speed, isGood, 1u);
            }
            else
                NoteFilmProblem(6);
        }
        break;
    case menu::kSaveAs: Call(ctx, base, film_clip_save_with_name, Load32(event + menu_events::kController)); break;
    case menu::kSaveAuto: Call(ctx, base, film_save_clip, Load32(event + menu_events::kController)); break;
    default: return 0;
    }
    // Whatever was chosen, this page is done
    CallMethod(ctx, base, screen, kPageClose, 0u, 1u);
    return 1;
})

// Calls function 84 of the screen that a list lies in.
//   In:  r3 list: the list on the screen
//        r4 only handed on
// (name unconfirmed)
H3_REPLACE_INT(824E1628, list_widget_call_screen_84, {
    const uint32_t list = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t textChild = Call(ctx, base, widget_find_own_screen, list);
    return CallMethod(ctx, base, textChild, 84, second);
})

// Looks for a list that opens inside of this one, in the designers' description.
//   In:  r3 list: the list on the screen {.., +252 how many lines are described, +256 the descriptions, 128 bytes each}
//        r4 name: the inner list's name
//        r5 to: where to put its description, 128 bytes
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E1668, list_widget_find_inner_list, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // the bits have the official names "override template flags", "submenu list"
    constexpr uint32_t kSize = 128, kOwnBitsOnly = 2, kIsInnerList = 8;
    if (name == kNone || name == 0)
        return 0;
    const uint32_t count = Load32(list + 252);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // {.., +12 the tag that it is made from (template), +16 bits, +20 its name}. Its own bits can replace those of the tag, or are added
        const uint32_t entry = Load32(list + 256) + i * kSize;
        uint32_t bits = Load32(entry + 16);
        if (const uint32_t model = Load32(entry + 12); (bits & kOwnBitsOnly) == 0 && model != kNone)
            bits |= Load32(TagData(model));
        if ((bits & kIsInnerList) != 0 && Load32(entry + 20) == name)
        {
            Call(ctx, base, memory_copy, to, entry, kSize);
            return 1;
        }
    }
    return 0;
})

// Gives a list what the designers have described for it, and its place.
//   In:  r3 list: the list on the screen {.., +8 kind, .., +200 the settings, .., +264, +268, +272, +276, +280, +284 parts of the
//          description, .., +300 a name}
//        r4 the description: {.., +12 its tag}
//        r5 makesParts: 1 to make the parts in it as well
// (name unconfirmed)
H3_REPLACE_INT(824E1750, list_widget_apply_description, {
    const uint32_t list = ctx.r3.u32, description = ctx.r4.u32, makesParts = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (const uint32_t tag = description != 0 ? Load32(description + 12) : kNone; tag != kNone)
    {
        const uint32_t data = TagData(tag), color = frame.Address(0);
        // The color comes from the part of the page around it
        Call(ctx, base, menu_part_get_color, Call(ctx, base, triple_value_get, list + 16), color);
        Call(ctx, base, widget_read_layout, Load32(list + 8), data, list + 200, color, 0u);
        // Two blocks of the tag, if there is something in them
        for (const auto& [from, to] : {std::pair{60u, 264u}, std::pair{72u, 276u}})
            if (int32_t(Load32(data + from)) > 0 && Load32(data + from + 4) != 0)
                Copy(list + to, data + from, 12);
        if (const uint32_t itsName = Load32(data + 56); itsName != kNone && itsName != 0)
            Store32(list + 300, itsName);
    }
    if (True(makesParts))
        Call(ctx, base, menu_make_parts, list);
    Store32(list + 64, Load32(list + 204));
    return Call(ctx, base, menu_part_place, list);
})

// The stick or a button was used while a list is in use: goes to another line. Lists can go down, to the side, or be a field of several
// rows; two buttons turn a whole page.
//   In:  r3 list: the list on the screen {.., +200 bits; 16 = it goes to the side, .., +260 how many rows a field has, .., +312 the list
//        inside of it that is open, or 0}
//        r4 event: what happened: {.., +24 1 up, 2 left, 3 down, 4 right, 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824E1CB8, list_widget_handle_event, {
    const uint32_t list = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    enum Way : uint32_t { kNext = 1, kBefore = 2, kPageForward = 3, kPageBack = 4 };
    constexpr uint32_t kIsHorizontal = 0x10, kMayBeUsed = 28, kLineKind = 5;
    const uint32_t page = Call(ctx, base, widget_find_own_screen, list);
    // The lit part of the page, unless the page is locked
    const uint32_t lit = Load8(page + 220) == 0 ? Load32(page + 216) : 0;
    uint32_t isUsed = 0;
    if (Load32(list + 312) == 0 && True(CallMethod(ctx, base, list, kMayBeUsed, event)) && lit != 0 && Load32(lit + 8) == kLineKind
        && Call(ctx, base, widget_find_own_list, lit) == list)
    {
        const uint32_t rows = Load32(list + 260), input = Load32(event + menu_events::kInput), button = Load32(event + menu_events::kButton);
        const bool isHorizontal = (Load32(list + 200) & kIsHorizontal) != 0;
        const bool turnsPage = input == menu_events::kButtonPressed && !isHorizontal
            && (button == menu_events::kLeftTrigger || button == menu_events::kRightTrigger);
        const uint32_t pageWay = button == menu_events::kLeftTrigger ? kPageBack : kPageForward;
        if (rows > 1)
        {
            // A field
            if (turnsPage)
                Call(ctx, base, list_widget_move, list, lit, pageWay);
            isUsed = Call(ctx, base, list_widget_move_in_field, list, lit, input);
        }
        else if (turnsPage)
            isUsed = Call(ctx, base, list_widget_move, list, lit, pageWay);
        else if (input == (isHorizontal ? menu_events::kLeft : menu_events::kUp))
            isUsed = Call(ctx, base, list_widget_move, list, lit, kBefore);
        else if (input == (isHorizontal ? menu_events::kRight : menu_events::kDown))
            isUsed = Call(ctx, base, list_widget_move, list, lit, kNext);
    }
    // What the list doesn't use goes on to the part around it
    return True(isUsed) ? isUsed : Call(ctx, base, widget_call_parent_116, list, event);
})

// Goes to another line in a list that is a field of rows and columns. At the end of a row or column it may begin again on the other side.
//   In:  r3 list: the list on the screen {.., +200 bits; 32 = it begins again, .., +260 how many rows, .., +304 the first line that can be
//        seen}
//        r4 line: the lit line
//        r5 eventKind: 1 up, 2 left, 3 down, 4 right
//   Out: r3 = 1 if it went to another line
// (name unconfirmed)
H3_REPLACE_INT(824E1E70, list_widget_move_in_field, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, eventKind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    using namespace menu_events;  // kUp ..
    constexpr uint32_t kWraps = 0x20, kGetPlace = 128;
    // How many places the field has, and how many of them show something
    const uint32_t places = Call(ctx, base, menu_list_count, list, 1u), shown = Call(ctx, base, menu_list_count, list, 0u);
    const uint32_t rows = Load32(list + 260);
    if (int32_t(shown) <= 1 || Remainder(places, rows) != 0)
        return 0;
    const uint32_t width = Divide(places, rows);
    int32_t row = int32_t(Divide(CallMethod(ctx, base, line, kGetPlace), width));
    int32_t column = int32_t(Remainder(CallMethod(ctx, base, line, kGetPlace), width));
    uint32_t lineCount = 0;
    if (Call(ctx, base, list_widget_get_data, list) != 0)
        lineCount = CallMethod(ctx, base, Call(ctx, base, list_widget_get_data, list), kCountLines);
    switch (eventKind)
    {
    case kUp: --row; break;
    case kDown: ++row; break;
    case kLeft: --column; break;
    case kRight: ++column; break;
    default: break;
    }
    if ((Load32(list + 200) & kWraps) != 0)
    {
        // Beyond the end? Then go to the other side. The last row can be shorter than the others
        const int32_t most = int32_t(shown), wide = int32_t(width), lastRow = int32_t(Divide(shown, width));
        const int32_t used = std::min(most, wide), place = row * wide + column;
        const bool isInside = row >= 0 && row <= lastRow && column >= 0 && column < used && place >= 0 && place < most;
        if (!isInside)
            switch (eventKind)
            {
            case kUp: row = lastRow * wide + column >= most ? lastRow - 1 : lastRow; break;
            case kDown: row = 0; break;
            case kLeft: column = row * wide + used - 1 >= most ? int32_t(Remainder(shown, width)) - 1 : used - 1; break;
            case kRight: column = 0; break;
            default: break;
            }
    }
    // Down from the last full row: to the last line, if the row below has one at all
    uint32_t newLine = Load32(list + 304) + uint32_t(row) * width + uint32_t(column);
    if (const uint32_t last = lineCount - 1; eventKind == kDown && int32_t(newLine) >= int32_t(lineCount)
        && int32_t(newLine) < int32_t((Divide(last, width) + 1) * width))
        newLine = last;
    if (CallMethod(ctx, base, line, kGetPlace) + Load32(list + 304) == newLine || column < 0 || column >= int32_t(width))
        return 0;
    if (Call(ctx, base, list_widget_get_data, list) == 0 || int32_t(newLine) < 0 || int32_t(newLine) >= int32_t(lineCount))
        return 0;
    Call(ctx, base, list_widget_choose, list, newLine, 1u);
    return 1;
})

// Tells under which number the page knows a list's data.
//   In:  r3 list: the list on the screen {.., +284 the name of its data}
//   Out: r3 = the number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824E2A28, list_widget_get_name_key, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = frame.Address(0);
    Store32(number, kNone);
    // Look among the parts of the page for the one with this name
    const uint32_t page = Call(ctx, base, widget_find_own_screen, list);
    if (page == 0 || Call(ctx, base, ui_find_child_by_key, page, Load32(list + 284), number) == 0)
        return kNone;
    return Load32(number);
})

// Lights the line of a list that shows a given line of the data.
//   In:  r3 list: the list on the screen
//        r4 dataLine: which line of the data
//        r5 tell
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E2D20, list_widget_choose_data_line, {
    const uint32_t list = ctx.r3.u32, dataLine = ctx.r4.u32, tell = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    if (data == 0)
        return 0;
    // The lines of the data have numbers of their own, which needn't follow one another. The list on the screen just counts them
    uint32_t line = CallMethod(ctx, base, data, kFirstLine);
    uint32_t count = CallMethod(ctx, base, data, kCountLines);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // Found: choose the line at the same place on the screen
        if (line == dataLine)
            return Call(ctx, base, list_widget_choose, list, i, tell);
        line = CallMethod(ctx, base, data, kNextLine, line);
        count = CallMethod(ctx, base, data, kCountLines);
    }
    return 0;
})

// Lights the line of a list that has a given number in a given column.
//   In:  r3 list: the list on the screen
//        r4 column: which column
//        r5 the number
//        r6 tell
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E2DE8, list_widget_choose_by_number, {
    const uint32_t list = ctx.r3.u32, column = ctx.r4.u32, number = ctx.r5.u32, tell = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list), itsNumber = frame.Address(0);
    if (data == 0)
        return 0;
    // Go through all lines
    for (uint32_t line = CallMethod(ctx, base, data, kFirstLine); line != kNone; line = CallMethod(ctx, base, data, kNextLine, line))
        if (True(CallMethod(ctx, base, data, kGetNumber, line, column, itsNumber)) && Load32(itsNumber) == number)
        {
            Call(ctx, base, list_widget_choose_data_line, list, line, tell);
            return 1;
        }
    return 0;
})

// Opens a list inside of a list: the choices for the lit line.
//   In:  r3 list: the list on the screen
//        r4 name: the inner list's name
//        r5 key: which entry of it gets the light, or 0 or kNone for the one that it has already
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824E2F58, list_widget_open_inner_list, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, key = ctx.r5.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t description = frame.Address(0);
    const uint32_t outer = Call(ctx, base, widget_find_outer_group, list);
    Call(ctx, base, list_description_initialize, description);
    // (the designers must have described such a list)
    if (outer == 0 || !True(Call(ctx, base, list_widget_find_inner_list, outer, name, description)))
        return 0;
    return Call(ctx, base, list_widget_make_inner_list, list, description, key);
})

// Takes an inner list from the screen and deletes it.
//   In:  r4 the inner list
// (name unconfirmed)
H3_REPLACE_INT(824E3188, list_widget_remove_inner_list, {
    const uint32_t innerList = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, triple_value_get, innerList + 16);
    Call(ctx, base, widget_remove_child, result, innerList);
    CallMethod(ctx, base, innerList, 4, 0u);
    return Call(ctx, base, menu_memory_free, innerList);
})
