// Menus: the messages that go to them, how a screen is opened and closed, what happens when a button is pressed or a stick is moved, and
// the memory that all of it uses.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208B188, text_list_find_by_number);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8219FB40, shared_state_set_last_network_kind);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(82285C70, memory_pool_new);
H3_GAME_FUNCTION(82285CD8, memory_pool_dispose);
H3_GAME_FUNCTION(8231A598, object_apply_description);
H3_GAME_FUNCTION(82331088, object_placement_describe);
H3_GAME_FUNCTION(82349560, object_parts_call_60);
H3_GAME_FUNCTION(82349608, object_parts_call_64);
H3_GAME_FUNCTION(82354DE0, player_model_apply_customization);
H3_GAME_FUNCTION(82478C48, guest_notice_handle_answer);
H3_GAME_FUNCTION(82479300, lobby_set_network_kind);
H3_GAME_FUNCTION(82479B58, join_notice_handle_answer);
H3_GAME_FUNCTION(8247F008, menu_play_sound_for_event);
H3_GAME_FUNCTION(82482078, menu_find_screen);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483A10, menu_find_player_figure);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(824853E8, screen_remove_lists);
H3_GAME_FUNCTION(82485D20, screen_remove_leaving_parts);
H3_GAME_FUNCTION(82486340, screen_move_player_figure);
H3_GAME_FUNCTION(824872E0, fill_in_forget);
H3_GAME_FUNCTION(82487390, text_draw_with_fonts);
H3_GAME_FUNCTION(82489610, menu_part_place);
H3_GAME_FUNCTION(82489738, widget_close);
H3_GAME_FUNCTION(8248BBC0, widget_add_child);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824C1308, question_page_load);
H3_GAME_FUNCTION(824E82B0, player_figure_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kMenuEventFunctions = 0x8204E480;
    constexpr uint32_t kQuestionFunctions = 0x8204E4AC;
    constexpr uint32_t kProgressFunctions = 0x8204E4BC;
    constexpr uint32_t kNumberFormat = 0x8204E624;
    constexpr uint32_t kFillInFunctions = 0x82050578;
    constexpr uint32_t kNoText = 0x820587A8;
    constexpr uint32_t kMenuPoolMemory = 0x827C1B80;
    constexpr uint32_t kMenuPoolSize = 0x828C4930;
    constexpr uint32_t kWantedNetwork = 0x8314BFE0;
}

// Gives an open screen by its number.
//   In:  r3 menusAt: where the list of the open screens is noted
//        r4 screenNumber: its number in that list
//   Out: r3 = the screen, or 0 if it isn't open any more
// (name unconfirmed)
H3_REPLACE_INT(82482078, menu_find_screen, {
    const uint32_t menusAt = ctx.r3.u32, screenNumber = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMenusLock = 37;
    const uint32_t isLockedAt = frame.Address(0);
    Store8(isLockedAt, 0);
    // Only one thread may look at once. A thread that has no place for letters yet gets it here, too; that shows later that it has the lock
    if (TlsSlot(ctx, tls::kFontCache) == 0)
    {
        Call(ctx, base, lock_take, kMenusLock);
        Store8(isLockedAt, 1);
        Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
    }
    uint32_t screen = 0;
    // {.., +4 the screen}
    if (const uint32_t menus = Load32(menusAt); menus != 0)
        if (const uint32_t entry = Call(ctx, base, datum_try_and_get, menus, screenNumber); entry != 0)
            screen = Load32(entry + 4);
    Call(ctx, base, font_lock_release, isLockedAt);
    return screen;
})

// Does what belongs to the answer to a question, for the questions that no screen handles itself.
//   In:  r3 event: +12 which question, +16 the user, +24 which answer, +28 which message, +32 the screen
//        r5 third: only handed on
//        r6 fourth: only handed on
//        r7 fifth: only handed on
//        r8 sixth: only handed on
// (name unconfirmed)
H3_REPLACE_INT(82482698, menu_handle_answer, {
    const uint32_t event = ctx.r3.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t question = Load32(event + 12);
    if (int32_t(question) > int32_t(menu::kJoiningMessage))
    {
        // Shall the user sign in?
        if (question == menu::kControllerNoStorageDeviceChosen)
        {
            if (Load32(event + 24) == 0)
                Call(ctx, base, user_begin_sign_in_check, Load32(event + 16));
            return 1;
        }
    }
    else
    {
        if (question == menu::kJoiningMessage)
        {
            // A message about joining
            return Call(ctx, base, join_notice_handle_answer, event);
        }
        if (question == menu::kNetworking)
        {
            // A message about guests
            return Call(ctx, base, guest_notice_handle_answer, event, 0u, third, fourth, fifth, sixth);
        }
        // Shall the lobby change to another network? Then the screen that asked is closed
        if (question == menu::kPregameSetupManager)
        {
            if (Load32(event + 24) != 0)
                return 1;
            Call(ctx, base, lobby_set_network_kind, Load32(kWantedNetwork));
            const uint32_t network = Load32(kWantedNetwork);
            if (network == 0 || network == 1 || network == 2)
                Call(ctx, base, shared_state_set_last_network_kind, network);
            const uint32_t screenNumber = Load32(event + 32);
            if (screenNumber == kNone)
                return 1;
            const uint32_t screen = Call(ctx, base, menu_find_screen, kMenus, screenNumber);
            if (screen != 0)
                CallMethod(ctx, base, screen, 192, 0u, 1u);
            return 1;
        }
    }
    return 0;
})

// Makes an event for the menus: a button was pressed or a stick moved.
//   In:  r3 event: filled in here {functions, +4 when, +8 kind of event, +12 for which screen, +16 which controller, +20 the place on the
//          screen, +24 what was done, +28 which button, +32 how far, +36 (byte)}, see menu_events.h
//        r4 screenName: for which screen
//        r5 controller
//        r6 window: the place on the screen
//        r7 kindOfInput: what was done
//        r8 button
//        r9 amount: how far a stick was moved
//   Out: r3 = the event
// (name unconfirmed)
H3_REPLACE_INT(82483130, menu_event_construct_button, {
    const uint32_t event = ctx.r3.u32, screenName = ctx.r4.u32, controller = ctx.r5.u32, window = ctx.r6.u32, kindOfInput = ctx.r7.u32,
                   button = ctx.r8.u32, amount = ctx.r9.u32;
    constexpr uint32_t kIsButton = 1;
    // The functions that all events for the menus have
    Store32(event, kMenuEventFunctions);
    // With the time, if a game runs
    const uint32_t time = TlsSlot(ctx, kGameTime);
    Store32(event + 4, time != 0 && Load8(time) != 0 ? Load32(time + 12) : 0);
    Store32(event + 12, screenName);
    Store32(event + 16, controller);
    Store32(event + 20, window);
    Store32(event + 24, kindOfInput);
    Store32(event + 28, button);
    Store32(event + 8, kIsButton);
    Store32(event + 32, amount);
    Store8(event + 36, 0);
    return ctx.r3.u32;
})

// Makes an event for the menus: the console has a notice.
//   In:  r3 event: filled in here {functions, +4 when, +8 kind of event, +12 to +20 for nobody in particular, +24 which notice, +28 a number
//          for it}
//        r5 notice: which one
//        r6 noticeValue: the number
//   Out: r3 = the event
// (name unconfirmed)
H3_REPLACE_INT(824831C0, menu_event_construct_notice, {
    const uint32_t event = ctx.r3.u32, notice = ctx.r5.u32, noticeValue = ctx.r6.u32;
    constexpr uint32_t kIsNotice = 2;
    // The functions that all events for the menus have
    Store32(event, kMenuEventFunctions);
    // With the time, if a game runs
    const uint32_t time = TlsSlot(ctx, kGameTime);
    Store32(event + 4, time != 0 && Load8(time) != 0 ? Load32(time + 12) : 0);
    Store32(event + 24, notice);
    Store32(event + 28, noticeValue);
    Store32(event + 8, kIsNotice);
    Store32(event + 12, kNone);
    Store32(event + 16, kNone);
    Store32(event + 20, kNone);
    return ctx.r3.u32;
})

// Gives a new page the data with which it was asked for.
//   In:  r3 request: +60 the data, 1060 bytes
//        r4 page
// (name unconfirmed)
H3_REPLACE_INT(824832E8, roster_request_apply, {
    const uint32_t request = ctx.r3.u32, page = ctx.r4.u32;
    if (Load8(page + 6788) != 0)
        return request;
    return Call(ctx, base, memory_copy, page + 6792, request + 60, 1060u);
})

// Does nothing; what it was given comes back.
// (name unconfirmed)
H3_REPLACE_INT(82483308, menu_request_step_nothing, {
    return ctx.r3.u32;
})

// Makes the request for a page that asks the player a question.
//   In:  r3 request: filled in here
//        r4 user
//        r5 kindOfMenu
//        r6 owner
//        r7 question: which text
//        r8 answerTo
// (name unconfirmed)
H3_REPLACE_INT(82483310, question_request_construct, {
    const uint32_t request = ctx.r3.u32, user = ctx.r4.u32, kindOfMenu = ctx.r5.u32, owner = ctx.r6.u32, question = ctx.r7.u32;
    const uint32_t answerTo = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get);
    // Which page: a question with a third answer (+24) needs the larger one
    uint32_t pageName = kNone;
    if (globals != 0)
    {
        const uint32_t questions = Load32(globals + 156);
        // Look for the question in the list of all questions {which one, .., +24 the third answer, ..}, 40 bytes each
        for (uint32_t index = 0; int32_t(index) < int32_t(Load32(globals + 152)); ++index)
        {
            const uint32_t entry = questions + index * 40;
            if (Load32(entry) != question)
                continue;
            pageName = Load32(entry + 24) != kNone ? menu::kGuiDialogFourItems : menu::kGuiDialogTwoItems;
            break;
        }
    }
    Call(ctx, base, screen_request_construct, request, pageName, user, kindOfMenu, owner);
    // Which question it is, and which screen gets the answer
    Store32(request + 60, question);
    Store32(request + 64, answerTo);
    Store32(request, kQuestionFunctions);
    Store8(request + 68, 0);
    Store32(request + 72, kNone);
    return request;
})

// Gives a new page the question that it asks.
//   In:  r3 request
//        r4 page
// (name unconfirmed)
H3_REPLACE_INT(824833D0, question_request_apply, {
    const uint32_t request = ctx.r3.u32, page = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(page + 6788) != 0)
        return request;
    // The question itself, and then what goes with it
    const uint32_t last = Call(ctx, base, question_page_load, page, Load32(request + 60));
    Store32(page + 6796, Load32(request + 64));
    Store8(page + 6840, Load8(request + 68));
    Store32(page + 6844, Load32(request + 72));
    return last;
})

// Makes the request for a page that says that something is going on, such as storing a file.
//   In:  r3 request: filled in here
//        r4 pageName: which page
//        r5 user
//        r7 title: the name of its title
//        r8 message: the name of its text
//   Out: r3 = the request
// (name unconfirmed)
H3_REPLACE_INT(824834A0, progress_request_construct, {
    const uint32_t request = ctx.r3.u32, pageName = ctx.r4.u32, user = ctx.r5.u32, title = ctx.r7.u32, message = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    // It is a request for a screen, like others, in the middle of the picture and above all others
    Call(ctx, base, screen_request_construct, request, pageName, user, 4u, menu::kTopMost);
    // What it says, and that it stays until it is closed
    Store32(request + 60, title);
    Store32(request + 64, message);
    Store8(request + 69, 1);
    Store32(request, kProgressFunctions);
    Store8(request + 68, 0);
    Store8(request + 56, 1);
    return request;
})

// Gives a new page what it needs to show how far something is.
//   In:  r3 request
//        r4 page
// (name unconfirmed)
H3_REPLACE_INT(82483510, progress_request_apply, {
    const uint32_t request = ctx.r3.u32, page = ctx.r4.u32;
    const uint32_t owner = Load32(request + 60);
    Store32(page + 6796, Load32(request + 64));
    Store32(page + 6792, owner);
    const uint32_t isShared = Load8(request + 68);
    // Only for this user
    if (isShared == 0)
        Store8(page + 249, isShared);
    Store8(page + 6800, Load8(request + 69));
    return ctx.r3.u32;
})

// Gives a new page what it needs to show how far something is, and shows or hides it.
//   In:  r3 request
//        r4 page
// (name unconfirmed)
H3_REPLACE_INT(82483540, progress_request_apply_and_show, {
    const uint32_t request = ctx.r3.u32, page = ctx.r4.u32;
    const uint32_t owner = Load32(request + 60);
    Store32(page + 6796, Load32(request + 64));
    Store32(page + 6792, owner);
    const uint32_t isShared = Load8(request + 68);
    // Only for this user
    if (isShared == 0)
        Store8(page + 249, isShared);
    Store8(page + 6800, Load8(request + 69));
    return Call(ctx, base, widget_set_alternative_look, page, uint32_t(Load8(request + 72)));
})

// Gives a new page the four numbers with which it was asked for.
//   In:  r3 request
//        r4 page
// (name unconfirmed)
H3_REPLACE_INT(82483578, file_request_apply, {
    const uint32_t request = ctx.r3.u32, page = ctx.r4.u32;
    // The four numbers one behind the other: +60 of the request goes to +6792 of the page, and so on
    const uint32_t third = Load32(request + 68);
    const uint32_t second = Load32(request + 64);
    const uint32_t first = Load32(request + 60);
    Store32(page + 6804, Load32(request + 72));
    Store32(page + 6800, third);
    Store32(page + 6796, second);
    Store32(page + 6792, first);
    return ctx.r3.u32;
})

// Gives a text for a menu, with its signs for buttons and names filled in.
//   In:  r3 replacedText: goes here
//        r4 user
//        r5 textName
//        r6 wideRoom: how many letters there is room for
//        r7 only handed on
//   Out: r3 = 1 if there is such a text
// (name unconfirmed)
H3_REPLACE_INT(82483608, menu_get_text, {
    const uint32_t replacedText = ctx.r3.u32, user = ctx.r4.u32, textName = ctx.r5.u32, wideRoom = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 2112);
    // Room for the text as it is stored, with marks in it
    Store16(frame.Address(16), 0);
    const uint32_t text = Call(ctx, base, string_id_get_text, textName, frame.Address(16));
    // First the names, then the signs
    if (!True(text))
        return 0;
    const uint32_t isDrawn = Call(ctx, base, text_draw_with_fonts, frame.Address(16), wideRoom, fifth, frame.Address(0), user);
    if (!True(isDrawn))
        return 0;
    const uint32_t isReplaced = Call(ctx, base, text_replace_special_characters, replacedText, wideRoom, fifth);
    if (True(isReplaced))
        return 1;
    return 0;
})

// Gives the figure of a player in the menu its armor and its colors, and puts it where the map wants it.
//   In:  r3 player
// (name unconfirmed)
H3_REPLACE_INT(82483C40, player_figure_place_again, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 432);
    // Only in the menu (3)
    if (Load32(TlsSlot(ctx, kGame) + 16) != 3)
        return player;
    const uint32_t figure = Call(ctx, base, menu_find_player_figure, player);
    if (figure == kNone)
        return figure;
    const uint32_t scenario = Load32(kScenario);
    const uint32_t placeNumber = SignedShort(Data(ctx, figure) + 22);
    if (placeNumber == kNone)
        return figure;
    const uint32_t kindEntry = Load32(kObjectTypes);
    const uint32_t listOffset = SignedShort(kindEntry + 10);
    uint32_t placement = 0;
    // The place in the map
    // Each kind of object has a list of its places in the level
    if (int32_t(placeNumber) >= 0)
    {
        const uint32_t list = listOffset + scenario;
        if (int32_t(placeNumber) < int32_t(Load32(list)))
            placement = SignedShort(kindEntry + 14) * placeNumber + Load32(list + 4);
    }
    const uint32_t namesOffset = Load16(kindEntry + 12);
    // Describe the object anew from its place
    Store16(frame.Address(340), 0);
    Store8(frame.Address(347), 0);
    const uint32_t isDescribed = Call(ctx, base, object_placement_describe, 0u, placeNumber, placement, Signed16(namesOffset) + scenario,
        1u, 0u, frame.Address(0));
    if (!True(isDescribed))
        return isDescribed;
    if (Load32(frame.Address(0)) == kNone)
        return isDescribed;
    // How the player looks
    Call(ctx, base, player_model_apply_customization, player, frame.Address(0));
    // Its parts end and begin again with the new look
    Call(ctx, base, object_parts_call_64, figure);
    Call(ctx, base, object_apply_description, figure, frame.Address(0));
    return Call(ctx, base, object_parts_call_60, figure, placement);
})

// A user can't store something yet: asks them to choose a memory unit for it, or says that they need a profile.
//   In:  r3 user
//        r4 screenName: the screen that gets the answer
//        r5 noteTo: goes into the request {.., +48}
// (name unconfirmed)
H3_REPLACE_INT(82483D68, online_ask_to_sign_in, {
    const uint32_t user = ctx.r3.u32, screenName = ctx.r4.u32, noteTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUserBytes = 2512, kIsGuest = 4;
    const uint32_t entry = kConsoleUsers + user * kUserBytes;
    const auto IsGuest = [entry] { return (Load16(entry) & kIsGuest) != 0; };
    // Nobody is there
    if (const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, entry); !True(isSignedIn) && !IsGuest())
        return isSignedIn;
    // Somebody with a profile of their own: ask whether they want to choose a memory unit for it
    if (True(Call(ctx, base, user_is_signed_in, entry)) && !True(Call(ctx, base, user_is_online_guest, entry)) && !IsGuest())
    {
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 76u);
        if (request == 0)
            return 0;
        const uint32_t question =
            Call(ctx, base, question_request_construct, request, user, 4u, screenName, questions::kNeedToSelectStorageDeviceToSave, screenName);
        if (question == 0)
            return 0;
        Store32(question + 48, noteTo);
        return Call(ctx, base, menu_message_post, question);
    }
    // A guest can't store anything
    return Call(ctx, base, player_message_show, kPlayerMessages, alerts::kContentNeedProfileToSave, 0u, 0u, user, 0u, 1u);
})

// Gives the name of a rank.
//   In:  r3 rank: 0 to 13
//        r4 grade: 0 to 3
//        r5 text: goes here
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82483FA8, rank_get_text, {
    const uint32_t rank = ctx.r3.u32, grade = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t line = rank <= 13 && grade <= 3 ? Load32(kRankTable + (((rank << 2) + grade) << 2)) : kNone;
    const uint32_t table = Call(ctx, base, text_list_find_by_number, menu::kPlayerRank);
    Store32(frame.Address(0), kNone);
    // The names stand in a table of the menus
    if (table == 0 || line == kNone)
        return 0;
    const uint32_t isThere = CallMethod(ctx, base, table, 52, line, names::kName, frame.Address(0));
    if (True(isThere))
        return Call(ctx, base, string_id_get_text, Load32(frame.Address(0)), text);
    return 0;
})

// Gives the name of a grade in a rank, the short or the long one.
//   In:  r3 rank: 0 to 13
//        r4 grade: 0 to 3
//        r5 isShort: 1 = the short name
//        r6 mayBeEmpty: 1 if an empty text is right when there is none
//        r7 text: goes here
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82484068, rank_get_grade_text, {
    const uint32_t rank = ctx.r3.u32, grade = ctx.r4.u32, isShort = ctx.r5.u32, mayBeEmpty = ctx.r6.u32, text = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLastRank = 13, kLastGrade = 3;
    // The table says in which line of the list of texts each grade is
    const uint32_t line = rank <= kLastRank && grade <= kLastGrade ? Load32(kRankTable + (rank * 4 + grade) * 4) : kNone, nameAt = frame.Address(0);
    const uint32_t list = Call(ctx, base, text_list_find_by_number, menu::kPlayerRank);
    Store32(nameAt, kNone);
    if (list != 0 && line != kNone)
        if (True(CallMethod(ctx, base, list, 52, line, True(isShort) ? menu::kPlayerGradeShort : menu::kPlayerGrade, nameAt)))
            return Call(ctx, base, string_id_get_text, Load32(nameAt), text);
    // Not every rank has grades
    if (!True(mayBeEmpty))
        return 0;
    Call(ctx, base, wchar_string_copy_1024, text, kNoText);
    return 1;
})

// Gives the day of a date as text.
//   In:  r3 date: +12 the day, +16 the month from 0, +20 the year from 1900
//        r4 text: goes here
//        r5 textSize
// (name unconfirmed)
H3_REPLACE_INT(82484C40, date_get_day_text, {
    const uint32_t date = ctx.r3.u32, text = ctx.r4.u32, textSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The day as a number
    Call(ctx, base, wide_text_print, text, textSize, kNumberFormat, Load32(date + 12));
    return 1;
})

// Gives the month of a date as text.
//   In:  r3 date: +12 the day, +16 the month from 0, +20 the year from 1900
//        r4 text: goes here
//        r5 textSize
// (name unconfirmed)
H3_REPLACE_INT(82484C80, date_get_month_text, {
    const uint32_t date = ctx.r3.u32, text = ctx.r4.u32, textSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The month counts from 0
    Call(ctx, base, wide_text_print, text, textSize, kNumberFormat, Load32(date + 16) + 1);
    return 1;
})

// Gives the last two digits of the year of a date as text.
//   In:  r3 date: +12 the day, +16 the month from 0, +20 the year from 1900
//        r4 text: goes here
//        r5 textSize
// (name unconfirmed)
H3_REPLACE_INT(82484CC0, date_get_short_year_text, {
    const uint32_t date = ctx.r3.u32, text = ctx.r4.u32, textSize = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t year = Load32(date + 20) + 1900;
    // The rest of a division by 100. (What is given besides is only what the original has left in the registers)
    const uint32_t inCentury = uint32_t(int32_t(year) % 100);
    Call(ctx, base, wide_text_print, text, textSize, kNumberFormat, inCentury);
    return 1;
})

// Gets memory for the menus.
//   In:  r4 size
//   Out: r3 = where it is, or 0
H3_REPLACE_INT(82484D90, menu_pool_take, {
    const uint32_t size = ctx.r4.u32;
    return Call(ctx, base, menu_memory_allocate, size);
})

// Gives memory of the menus back.
//   In:  r4 memory
H3_REPLACE_INT(82484DA0, menu_pool_give_back, {
    const uint32_t memory = ctx.r4.u32;
    return Call(ctx, base, menu_memory_free, memory);
})

// Makes the memory for the menus. It is much smaller while a level is played.
//   In:  r3 stageOfMemory: 4 to 6 while a level is played
//   Out: r3 = the memory, or 0
H3_REPLACE_INT(82484DA8, menu_pool_make, {
    const uint32_t stageOfMemory = ctx.r3.u32;
    constexpr uint32_t kName = 0x8204E630;  // "ui memory pool"
    GuestFrame frame(ctx, base, 32);
    // 512 KB while a level is played, otherwise 13 MB
    const uint32_t size = stageOfMemory >= 4 && stageOfMemory <= 6 ? 0x80000 : 0xD00000;
    const uint32_t pool = Call(ctx, base, memory_pool_new, kName, size, 0u, kMenuPoolMemory);
    Store32(kMenuMemory, pool);
    Store32(kMenuPoolSize, size + 84);  // with its head
    if (pool == 0)
        return 0;
    // What these two settings of a pool do isn't known
    Store8(pool + 60, 1);
    Store8(pool + 61, 1);
    return pool;
})

// Gives the whole memory of the menus back.
H3_REPLACE_INT(82484E50, menu_pool_delete, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t pool = Load32(kMenuMemory);
    if (pool == 0)
        return 0;
    const uint32_t last = Call(ctx, base, memory_pool_dispose, pool);
    Store32(kMenuMemory, 0);
    return last;
})

// Takes a screen down: forgets its lists and its lines.
//   In:  r3 screen
// (name unconfirmed)
H3_REPLACE_INT(82485118, screen_dispose, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Fourteen lists of eight bytes, and the part that has the light
    Call(ctx, base, memory_fill, screen + 80, 0u, 112u);
    Store32(screen + 216, 0);
    // Two sets of three numbers
    for (uint32_t i = 0; i < 2; ++i)
    {
        Store32(screen + 224 + i * 4, 0);
        Store32(screen + 232 + i * 4, 0);
        Store32(screen + 240 + i * 4, kNone);
    }
    Call(ctx, base, screen_remove_leaving_parts, screen);
    return Call(ctx, base, menu_delete_parts, screen);
})

// Opens a screen: gets memory for its lists, reads what it consists of, and puts it in its place.
//   In:  r3 screen
H3_REPLACE_INT(82485190, screen_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t listsSize = CallMethod(ctx, base, screen, 128);
    const uint32_t lists = Call(ctx, base, menu_memory_allocate, listsSize);
    Store32(screen + 620, lists);
    // Everything in it is empty at first
    if (lists != 0)
    {
        Call(ctx, base, memory_fill, lists, 0u, listsSize);
        Store32(screen + 624, listsSize);
    }
    CallMethod(ctx, base, screen, 144);
    Call(ctx, base, menu_part_place, screen);
    return CallMethod(ctx, base, screen, 140);
})

// Makes the lists that a screen has according to its definition.
//   In:  r3 screen: +328 how many lists, +404 the lists, +532 how many there are now
// (name unconfirmed)
H3_REPLACE_INT(82485230, screen_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t leftover = Call(ctx, base, screen_remove_lists, screen);
    // One list after the other: 16 bytes for each in the definition of the screen, +12 its tag
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(screen + 328)); ++i)
    {
        const uint32_t listTag = Load32(Load32(screen + 332) + i * 16 + 12);
        if (listTag == kNone)
            continue;
        // A list has 272 bytes {its functions, +4, .., +264, +268 its tag}. Without memory it is left out
        const uint32_t definition = TagData(listTag), list = Call(ctx, base, menu_memory_allocate, 272u);
        leftover = list;
        if (list == 0)
            continue;
        Store32(list + 4, 0);
        Store32(list + 264, 0);
        Store32(list, kFillInFunctions);
        Store32(list + 268, listTag);
        // The name of the list: its own one, or the one of the screen. Function 1 reads its lines
        const uint32_t ownName = Load32(definition), listName = ownName == kNone || ownName == 0 ? Load32(screen + 64) : ownName;
        const uint32_t isGood = CallMethod(ctx, base, list, 4, listName);
        if (True(isGood))
        {
            // Keep it in the table of the screen. (There is room for 32; the original doesn't check that)
            Store32(screen + 404 + Load32(screen + 532) * 4, list);
            Store32(screen + 532, Load32(screen + 532) + 1);
            leftover = isGood;
        }
        else
        {
            // It doesn't work: delete it
            CallMethod(ctx, base, list, 0, 0u);
            leftover = Call(ctx, base, menu_memory_free, list);
        }
    }
    return leftover;
})

// Closes a screen: gives its lists, its fill-ins and its memory back.
//   In:  r3 screen
H3_REPLACE_INT(82485350, screen_close_and_free, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t fillInCountAt = screen + 616, fillIns = screen + 536;
    Call(ctx, base, widget_close, screen);
    // The memory for the lines of its lists
    if (const uint32_t lists = Load32(screen + 620); lists != 0)
        Call(ctx, base, menu_memory_free, lists);
    Call(ctx, base, screen_remove_lists, screen);
    // One fill-in after the other: these put names and numbers into texts. Texts must forget each before its memory goes
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(fillInCountAt)); ++i)
    {
        const uint32_t at = fillIns + i * 4;
        Call(ctx, base, fill_in_forget, Load32(at), Load32(screen + 200));
        const uint32_t fillIn = Load32(at);
        CallMethod(ctx, base, fillIn, 4, 0u);
        Call(ctx, base, menu_memory_free, fillIn);
        Store32(at, 0);
    }
    Store32(fillInCountAt, 0);
    return ctx.r3.u32;
})

// Notes that a screen must be drawn again.
//   In:  r3 screen
// (name unconfirmed)
H3_REPLACE_INT(82485630, screen_note_read, {
    const uint32_t screen = ctx.r3.u32;
    Store8(screen + 248, 1);
    return ctx.r3.u32;
})

// Makes one more part of a screen: a group, or a button with help text.
//   In:  r3 screen
//        r4 definitionData
//        r5 kindOfPart: 0 or 1
//        r6 which
//   Out: r3 = the part, or 0
// (name unconfirmed)
H3_REPLACE_INT(82485640, screen_make_part, {
    const uint32_t screen = ctx.r3.u32, definitionData = ctx.r4.u32, kindOfPart = ctx.r5.u32, which = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // A group
    if (kindOfPart == 0)
    {
        // Is there a group with this number?
        if (int32_t(which) < 0)
            return 0;
        if (int32_t(which) >= int32_t(Load32(definitionData + 72)))
            return 0;
        const uint32_t groups = Load32(definitionData + 76);
        const uint32_t functions = which * 108;
        const uint32_t group = functions + groups;
        // Make it, put it into the screen, and fill it in
        const uint32_t part = CallMethod(ctx, base, screen, 72, group + 16);
        if (part == 0)
            return 0;
        Call(ctx, base, widget_add_child, screen, part);
        CallMethod(ctx, base, part, 128, group, 1u);
        return part;
    }
    if (kindOfPart != 1)
        return 0;
    // Is there a button with this number?
    if (int32_t(which) < 0)
        return 0;
    if (int32_t(which) >= int32_t(Load32(definitionData + 84)))
        return 0;
    // Its definition is in a file of its own
    const uint32_t buttons = Load32(definitionData + 88);
    const uint32_t buttonOffset = which << 4;
    const uint32_t button = buttons + buttonOffset;
    const uint32_t definition = TagData(Load32(button + 12));
    // A button
    if (definition == 0)
        return 0;
    const uint32_t buttonNow = CallMethod(ctx, base, screen, 76, definition, kindOfPart);
    if (buttonNow != 0)
    {
        Call(ctx, base, widget_add_child, screen, buttonNow);
        CallMethod(ctx, base, buttonNow, 132, button, 1u);
    }
    return buttonNow;
})

// Hands an event to a screen: a button was pressed, or something else has happened.
//   In:  r3 screen
//        r4 event: +8 which kind of event
//   Out: r3 = 1 if it was used
H3_REPLACE_INT(824860A0, screen_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kindOfEvent = Load32(event + 8);
    if (kindOfEvent != 1)
    {
        if (kindOfEvent != 6)
            return 0;
        return CallMethod(ctx, base, screen, 176);
    }
    const uint32_t isUsed = CallMethod(ctx, base, screen, 172, event);
    // It was used: with a sound
    if (True(isUsed))
        Call(ctx, base, menu_play_sound_for_event, Load32(screen + 364), Load32(event + 24), Load32(event + 28));
    return isUsed;
})

// Hands a button to the part of a screen that is lit, and does what is left of it.
//   In:  r3 screen: +216 the lit part, +220 whether nothing can be lit
//        r4 event: +24 what was moved or pressed, +28 which button
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(82486130, screen_press_button, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    // Functions of a part of a screen: for the B button, for the A button, for a direction and for the rest. Then of the screen itself
    constexpr uint32_t kPressB = 108, kPressA = 112, kMove = 116, kUseOther = 120, kPressedA = 164, kClose = 192;
    constexpr uint32_t kCannotClose = 1 << 3;
    GuestFrame frame(ctx, base, 48);
    const uint32_t input = Load32(event + menu_events::kInput), button = Load32(event + menu_events::kButton), litPart = Load32(screen + 216);
    uint32_t isUsed = 0;
    if (Load8(screen + 220) == 0 && litPart != 0)
    {
        if (input >= menu_events::kUp && input <= menu_events::kRight)
            isUsed = CallMethod(ctx, base, litPart, kMove, event);
        else if (input >= 5 && input <= 8)  // the right stick turns the player's figure
            isUsed = Call(ctx, base, screen_move_player_figure, screen, event);
        else if (input >= 9 && input <= 12)
            isUsed = CallMethod(ctx, base, litPart, kUseOther, event);
        else if (input == menu_events::kButtonPressed)
        {
            // Only a few buttons mean something here. The two triggers turn the pages of a list
            if (button == menu_events::kA)
            {
                // The part, and then the screen
                const uint32_t usedByPart = CallMethod(ctx, base, litPart, kPressA, event);
                isUsed = (CallMethod(ctx, base, screen, kPressedA, event, litPart) | usedByPart) & 0xFF;
            }
            else if (button == menu_events::kB && litPart != screen)
                isUsed = CallMethod(ctx, base, litPart, kPressB, event);
            else if (button == menu_events::kLeftTrigger || button == menu_events::kRightTrigger)
                isUsed = CallMethod(ctx, base, litPart, kMove, event);
        }
    }
    // Nobody wanted the B button: it closes the screen, if that can be closed
    const bool isB = Load32(event + menu_events::kInput) == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kB;
    if (True(isUsed) || !isB || (Load32(CallMethod(ctx, base, screen, 36)) & kCannotClose) != 0)
        return isUsed;
    CallMethod(ctx, base, screen, kClose, 1u, 1u);
    return 1;
})

// Turns the figure of the player in the lit part of a screen with the other stick, or moves the camera nearer to it.
//   In:  r3 screen: the screen {.., +216 the part that is lit, +220 (byte) 1 if none is}
//        r4 event: +24 the direction, 5 to 8
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82486340, screen_move_player_figure, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kMinusOneValue = 0x82032938;  // -1
    enum Direction : uint32_t
    {
        kUp = 5,
        kLeft = 6,
        kDown = 7,
        kRight = 8
    };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (Load8(screen + 220) != 0)
        return 0;
    const double minusOne = Real(kMinusOneValue), zero = Real(kZero), one = Real(kOne);
    // The lit part and all in which it lies
    for (uint32_t part = Load32(screen + 216); part != 0; part = Call(ctx, base, triple_value_get, part + 16))
    {
        const uint32_t figure = Call(ctx, base, widget_find_child_by_type, part, widgets::kModel);
        if (figure == 0)
            continue;
        // One step in one of four directions
        const uint32_t direction = Load32(event + 24);
        ctx.f1.f64 = direction == kLeft ? minusOne : direction == kRight ? one : zero;
        ctx.f2.f64 = direction == kUp ? minusOne : direction == kDown ? one : zero;
        Call(ctx, base, player_figure_move, figure);
    }
    return 0;
})

// Lets a user sign in if they have answered yes to the question for that.
//   In:  r4 answerEvent: +16 the user, +24 which answer, +28 which question
//   Out: r3 = 1 if it was this question
// (name unconfirmed)
H3_REPLACE_INT(82486448, screen_handle_sign_in_answer, {
    const uint32_t answerEvent = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Another question?
    if (Load32(answerEvent + 28) != questions::kNeedToSelectStorageDeviceToSave)
        return 0;
    // They have said yes
    if (Load32(answerEvent + 24) == 0)
        Call(ctx, base, user_begin_sign_in_check, Load32(answerEvent + 16));
    return 1;
})
