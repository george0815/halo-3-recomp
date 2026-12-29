// Functions for the menus of the level editor, where objects are chosen and changed, and for pictures from the internet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

// A number with a fraction as its four bytes in memory.
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208C728, menu_screen_find_front);
H3_GAME_FUNCTION(8208C9A8, menu_pages_give_controller);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(823AFE30, simulation_queue_add_forge_change);
H3_GAME_FUNCTION(8246F3A8, user_get_screen_parts);
H3_GAME_FUNCTION(82482480, menus_close_all_except);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485350, screen_close_and_free);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(824A0C88, list_find_line_by_name);
H3_GAME_FUNCTION(824A65E0, dynamic_picture_release);
H3_GAME_FUNCTION(824A81A0, forge_object_list_add_all);
H3_GAME_FUNCTION(824A85D8, forge_object_list_message_create);
H3_GAME_FUNCTION(824A8650, forge_object_message_create);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2AF8, list_widget_choose);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2D20, list_widget_choose_data_line);
H3_GAME_FUNCTION(824E2F58, list_widget_open_inner_list);
H3_GAME_FUNCTION(824EF838, dynamic_picture_make);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kLastObjectLine = 0x8272FDF4;  // the line of the list of objects that was chosen last
    constexpr uint32_t kLastObjectList = 0x828C4950;  // the list of objects that was open last

    // Functions of the lists on the screen, of the data in them, and of a page
    constexpr uint32_t kGetLine = 128, kGetChosenLine = 20, kCloseInnerList = 108, kPageClose = 192;
    enum DataFunction : uint32_t { kDestroy = 0, kSetUpWithName = 4, kCountLines = 20, kFirstLine = 24, kNextLine = 28, kLineBefore = 32,
        kGetEntry = 40, kGetNumber = 44, kGetName = 52, kSetUp = 112 };
    constexpr uint32_t kUserSize = 2512;

    // The level editor's facts about the match (tls::kGameEngineGlobals): the changed map, the money, and for each kind of object, 12 bytes:
    // {its tag, the least and the most number that the players want, how many there are now, the most there can be, (4 bytes) the price}
    constexpr uint32_t kChangedMap = 120, kMoney = 408, kSpentMoney = 412;
    enum Quota : uint32_t { kQuotaTag = 54212, kLeast = 54216, kMost = 54217, kPresent = 54218, kLimit = 54219, kPrice = 54220, kQuotaSize = 12 };

    // A change that a player wants to make to the map (see simulation_queue_add_forge_change), 64 bytes
    enum ChangeKind : uint32_t { kMakeObject = 0, kChangeNumbers = 6 };
    enum Change : uint32_t { kChangeKind = 0, kObjectTag = 4, kByPlayer = 12, kNewLeast = 20, kNewMost = 21, kPlace = 24, kChangeSize = 64 };

    // The player whom a user of this console controls, or kNone
    uint32_t PlayerOf(const PPCContext& ctx, uint32_t user)
    {
        const uint32_t place = SignedShort(kUserPlayer + user * kUserSize);
        return place != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (place + 1) * 4) : kNone;
    }

    // Is the screen of a player only a part of the whole? Then the menus are smaller. room: 8 bytes
    bool IsSplitScreen(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t room)
    {
        Store32(room, 0);
        Store32(room + 4, 0);
        Call(ctx, base, user_get_screen_parts, player, room, room + 4);
        return int32_t(Load32(room)) > 1 || int32_t(Load32(room + 4)) > 1;
    }

    // Puts a list with data behind the other lists of a page {.., +404 the lists, .., +532 how many}
    void AddList(uint32_t page, uint32_t list)
    {
        Store32(page + 404 + Load32(page + 532) * 4, list);
        Store32(page + 532, Load32(page + 532) + 1);
    }
}

// Gives the number at +1036 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824A69E8, record_get_1036_a69e8, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 1036);
})

// Hands a call on to the thing at +8 of a record: its function at 84.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A8760, part_8_call_84_a8760, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 84);
})

// Hands a call on to the thing at +8 of a record: its function at 72.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A8778, part_8_call_72_a8778, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 72);
})

// Hands a call on to the thing at +8 of a record: its function at 44.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A8790, part_8_call_44_a8790, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 44);
})

// Hands a call on to the thing at +8 of a record: its function at 40.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A87A8, part_8_call_40_a87a8, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 40);
})

// Hands a call on to the thing at +8 of a record: its function at 32.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A87C0, part_8_call_32_a87c0, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 32);
})

// Hands a call on to the thing at +8 of a record: its function at 28.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A87D8, part_8_call_28_a87d8, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 28);
})

// Hands a call on to the thing at +8 of a record: its function at 24.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A87F0, part_8_call_24_a87f0, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 24);
})

// Hands a call on to the thing at +8 of a record: its function at 20.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A8808, part_8_call_20_a8808, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 20);
})

// Hands a call on to the thing at +8 of a record: its function at 48.
//   In:  r3 the record
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(824A8820, part_8_call_48_a8820, {
    const uint32_t record = ctx.r3.u32;
    const uint32_t value = Load32(record + 8);
    return CallMethod(ctx, base, value, 48);
})

// Writes a user's settings in the form in which they are stored in the profile, 304 bytes.
//   In:  r3 settings: the user's settings (user_settings_and_looks_calls.cpp has a function for each of them)
//        r4 data: where to write them
//   Out: r3 = where they were written
// (name unconfirmed)
H3_REPLACE_INT(824A5CE0, profile_pack, {
    const uint32_t settings = ctx.r3.u32, data = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSize = 304, kVersion = 15, kLevels = 32;
    const auto Bit = [&](uint32_t number) { return (Load32(settings) >> number) & 1; };
    Call(ctx, base, memory_fill, data, 0u, kSize);
    Store32(data, kVersion);
    // The controller: swapped up and down, how to crouch, the view goes back to the middle, one unknown; buttons, sticks, how fast the view turns
    for (uint32_t i = 0; i < 4; ++i)
        Store8(data + 4 + i, Bit(i));
    Store8(data + 8, Load32(settings + 20));
    Store8(data + 9, Load32(settings + 24));
    Store8(data + 10, Load32(settings + 28));
    // The camera of films: swapped left and right, which way it moves, how fast it turns and flies, how it gains speed
    for (uint32_t i = 0; i < 5; ++i)
        Store32(data + 12 + i * 4, Load32(settings + 32 + i * 4));
    // The campaign: the last difficulty and level; for each level a byte with one bit for each difficulty on which it was finished, first
    // alone, then with others; and for both when the campaign was played last (8 bytes, seconds)
    Store32(data + 32, Load32(settings + 56));
    Store32(data + 36, SignedShort(settings + 62));
    for (uint32_t together = 0; together < 2; ++together)
    {
        for (uint32_t i = 0; i < kLevels; ++i)
        {
            const uint32_t level = together * kLevels + i;
            Store8(data + 40 + level, (Load8(data + 40 + level) & 0xF0) | (Load8(settings + 64 + level) & 0xF));
        }
        Store64(data + 104 + together * 8, Load64(settings + 128 + together * 8));
    }
    // The levels that the user has reached, one bit each, and at which of their four places they may begin
    Store32(data + 120, Load32(settings + 156));
    for (uint32_t level = 0; level < kLevels; ++level)
    {
        const uint32_t firstBit = level * 4, places = Load32(settings + 160 + firstBit / 32 * 4) >> (firstBit % 32);
        Store8(data + 124 + level, (Load8(data + 124 + level) & 0xF0) | (places & 0xF));
    }
    // The skulls, gold and silver, and the terminals: seen, and read
    Store32(data + 156, Load32(settings + 144));
    Store32(data + 160, Load32(settings + 148));
    Store16(data + 164, Load16(settings + 152));
    Store16(data + 166, Load16(settings + 154));
    // Four numbers that aren't understood
    Store32(data + 168, Load16(settings + 176));
    Store32(data + 176, Load32(settings + 184));
    Store32(data + 180, Load32(settings + 188));
    Store32(data + 172, Load32(settings + 180));
    // The looks: were they chosen, three colors, human or Elite (anything unknown becomes human), the emblem
    Store8(data + 184, Bit(4));
    Store32(data + 188, Load32(settings + 200));
    Store32(data + 192, Load32(settings + 204));
    Store32(data + 196, Load32(settings + 208));
    const uint32_t character = Load32(settings + 212);
    Store32(data + 200, character < 2 ? character : 0);
    Store64(data + 204, Load64(settings + 216));
    // The two service tags with up to three letters: for games on the internet, and for games at this console. Then two marks about them
    for (uint32_t i = 0; i < 16; i += 2)
        Store16(data + 212 + i, Load16(settings + 232 + i));
    Store8(data + 228, Load8(settings + 248));
    Store8(data + 229, Load8(settings + 249));
    // The armor: four pieces for the human and four for the Elite
    CopyBytes(data + 248, settings + 224, 8);
    // Voices: only close by, and one that isn't understood
    Store32(data + 236, Load32(settings + 256));
    Store32(data + 244, Load32(settings + 264));
    // The hints that were seen; are films kept without asking (campaign, multiplayer, level editor); grade and rank
    Copy(data + 256, settings + 288, 32);
    Store8(data + 288, Load8(settings + 276));
    Store8(data + 289, Load8(settings + 277));
    Store8(data + 290, Load8(settings + 278));
    Store32(data + 292, Load32(settings + 192));
    Store32(data + 296, Load32(settings + 196));
    return data;
})

// Makes a record for a picture that is made while the game runs.
//   In:  r3 pictures: the table of them
//        r4 width: handed on to what makes the picture
//        r5 height: the same
//        r6 kind: the same
//   Out: r3 = the picture, or kNone
// (name unconfirmed)
H3_REPLACE_INT(824A6450, dynamic_picture_new, {
    const uint32_t pictures = ctx.r3.u32, width = ctx.r4.u32, height = ctx.r5.u32, kind = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLockOfPictures = 20, kPictureSize = 148;
    // From here on, no other thread may change the table
    Call(ctx, base, lock_take, kLockOfPictures);
    uint32_t picture = Call(ctx, base, datum_new, Load32(pictures));
    if (picture != kNone)
    {
        // One user so far {.., +4 how many use it, .., +12 the picture itself}
        const uint32_t record = Load32(Load32(pictures) + 68) + uint16_t(picture) * kPictureSize;
        Store32(record + 4, 1);
        if (!True(Call(ctx, base, dynamic_picture_make, record + 12, width, height, kind)))
        {
            // No memory for it
            Call(ctx, base, dynamic_picture_release, pictures, picture);
            picture = kNone;
        }
    }
    Call(ctx, base, lock_release, kLockOfPictures);
    return picture;
})

// Somebody doesn't use a picture any more. When nobody uses it, it can go.
//   In:  r3 pictures: the table of them
//        r4 the picture
// (name unconfirmed)
H3_REPLACE_INT(824A65E0, dynamic_picture_release, {
    const uint32_t pictures = ctx.r3.u32, picture = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLockOfPictures = 20;
    // From here on, no other thread may change the table
    Call(ctx, base, lock_take, kLockOfPictures);
    // {.., +36 how large a record is, .., +56 how many places are in use, .., +68 the records}
    const uint32_t table = Load32(pictures);
    if (picture != kNone && int32_t(uint16_t(picture)) < int32_t(Load32(table + 56)))
    {
        // Is it still the same picture? The upper half of its handle has to be the number at the beginning of the record
        const uint32_t record = Load32(table + 68) + Load32(table + 36) * uint16_t(picture), salt = SignedShort(record);
        if (salt != 0 && salt == uint32_t(int32_t(picture) >> 16))
            Store32(record + 4, Load32(record + 4) - 1);
    }
    return Call(ctx, base, lock_release, kLockOfPictures);
})

// Which screen belongs to what the group is going to do.
//   In:  r3 kind: 0 to 4, or kNone
//   Out: r3 = the name of the screen
// (name unconfirmed)
H3_REPLACE_INT(824A6728, lobby_get_screen_of_kind, {
    const uint32_t kind = ctx.r3.u32;
    // Everything unknown counts as the lobby for films
    switch (kind)
    {
    case kNone: return kNone;
    case 0: return menu::kPregameLobbyCampaign;
    case 1: return menu::kPregameLobbyMatchmaking;
    case 2: return menu::kPregameLobbyMultiplayer;
    case 3: return menu::kPregameLobbyMapeditor;
    default: return menu::kPregameLobbyTheater;
    }
})

// Changes from one screen before a game to another one. The old one closes with an animation, and small windows that belong to it go
// too.
//   In:  r3 state: the state of the menus {.., +16 how long nothing was changed}
//        r4 screenName: the name of the new screen
// (name unconfirmed)
H3_REPLACE_INT(824A67B0, lobby_switch_screen, {
    const uint32_t state = ctx.r3.u32, screenName = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    enum Direction : uint32_t { kForward = 1, kSearchAndBack = 5 };
    constexpr int32_t kShortestTime = 30;  // steps between two changes
    constexpr uint32_t kAnyWindow = 4, kAnyUser = 255;
    if (int32_t(Load32(state + 16)) < kShortestTime)
        return state;
    const uint32_t front = Call(ctx, base, menu_screen_find_front);
    Store32(state + 16, 0);
    // Close the old one. Between the lobby for matchmaking and the page for the search the animation is another one
    uint32_t direction = kForward;
    if (front != 0)
    {
        if (screenName == menu::kMatchmakingSearching)
            direction = Load32(front + 64) == menu::kPregameLobbyMatchmaking ? kSearchAndBack : kForward;
        else if (screenName == menu::kPregameLobbyMatchmaking && Load32(front + 64) == menu::kMatchmakingSearching)
            direction = kSearchAndBack;
        CallMethod(ctx, base, front, kPageClose, 0u, direction);
    }
    // These windows stay open, everything else closes. The report about the last match only stays while a new one is searched for
    constexpr uint32_t kThatStay[] = {menu::kCarnageReport, menu::kSpartanMilestoneDialog, menu::kSpartanRankDialog, menu::kGuiAlertToast,
        menu::kGuiAlertNonblocking, menu::kGuiAlertIngameFull, menu::kGuiAlertIngameSplit};
    const uint32_t open = frame.Address(0);
    uint32_t count = 0;
    for (const uint32_t window : kThatStay)
        if (window != menu::kCarnageReport || screenName == menu::kMatchmakingSearching)
            Store32(open + count++ * 4, Call(ctx, base, slot_list_find_last, kMenus, kAnyWindow, window));
    Call(ctx, base, menus_close_all_except, kMenus, open, count);
    // Open the new one. (Without memory nothing opens)
    if (screenName == kNone)
        return ctx.r3.u32;
    const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u);
    if (message == 0)
        return 0;
    Call(ctx, base, screen_request_construct, message, screenName, kAnyUser, kAnyWindow, menu::kBottomMost);
    Call(ctx, base, menu_message_post, message);
    Store32(message + 24, direction);
    return ctx.r3.u32;
})

// How many lines a list of the numbers from one to another has.
//   In:  r3 list: the list {.., +268 the first number, +272 the end}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824A69F0, number_range_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 272) - Load32(list + 268);
})

// Gives a number of the list of an object's properties: the object, or what the list below it says.
//   In:  r3 list: the list {.., +8 the list that it comes from, .., +16 the object}
//        r5 column: which column
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A6B78, object_property_get_number, {
    const uint32_t list = ctx.r3.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Its own column. Everything else is the business of the list that it only passes on
    if (column != menu::kItem)
        return CallMethod(ctx, base, Load32(list + 8), kGetName);
    Store32(numberAt, Load32(list + 16));
    return 1;
})

// Lights the first line in the list of an object's properties.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(824A6BB0, object_properties_light_line, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kCreateCategoryList);
    if (list == 0)
        return 0;
    // Its first line; without data there is none
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    return Call(ctx, base, list_go_to_data_line, screen, list, data != 0 ? CallMethod(ctx, base, data, kFirstLine) : kNone, 1u, 0u);
})

// Makes the lists of the screen that changes an object in the level editor: one with all properties, and one for each property that has
// a choice.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many, .., +6792 the object}
// (name unconfirmed)
H3_REPLACE_INT(824A6C38, object_properties_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kNumberRangeFunctions = 0x82050A18, kPropertyListFunctions = 0x82050AB0;
    const uint32_t valueAt = frame.Address(0), nameAt = frame.Address(4);
    Call(ctx, base, screen_make_lists, screen);
    // The list that the designers made: a line for each property
    const uint32_t properties = FindList(screen, menu::kBudgetDatasource);
    if (properties == 0)
        return ctx.r3.u32;
    // A list that also knows the object {its functions, .., +8 the list with the lines, +12 the screen, +16 the object}
    if (const uint32_t list = Call(ctx, base, menu_memory_allocate, 20u); list != 0)
    {
        const uint32_t object = Load32(screen + 6800);
        Store32(list + 4, 0);
        Store32(list + 8, properties);
        Store32(list + 12, screen);
        Store32(list + 16, object);
        Store32(list, kPropertyListFunctions);
        KeepList(ctx, base, screen, list, CallMethod(ctx, base, list, 108));
    }
    if (Load32(screen + 6792) == kNone)
        return ctx.r3.u32;
    // For each property whose value isn't fixed a list of numbers. Which numbers, is set when its line is pressed
    for (uint32_t line = CallMethod(ctx, base, properties, kFirstLine); line != kNone; line = CallMethod(ctx, base, properties, kNextLine, line))
    {
        Store32(nameAt, kNone);
        Store32(valueAt, kNone);
        CallMethod(ctx, base, properties, kGetName, line, names::kName, nameAt);
        CallMethod(ctx, base, properties, kGetName, line, names::kValue, valueAt);
        if (const uint32_t value = Load32(valueAt); value == 0 || value == kNone)
            continue;
        const uint32_t numbers = Call(ctx, base, menu_memory_allocate, 276u);
        if (numbers != 0)
        {
            Store32(numbers + 4, 0);
            Store32(numbers + 264, 0);
            Store32(numbers, kNumberRangeFunctions);
            Store32(numbers + 272, 0);
        }
        CallMethod(ctx, base, numbers, kSetUp, Load32(nameAt), 0u, 0u);
        AddList(screen, numbers);
    }
    return ctx.r3.u32;
})

// Something happened in the screen that changes an object: it does what all screens do.
//   In:  r3 the screen
//        r4 event: what happened
// (name unconfirmed)
H3_REPLACE_INT(824A6E78, object_properties_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    return Call(ctx, base, screen_press_button, screen, event);
})

// In the level editor a button was pressed while no menu is open: opens the menu with all objects, or the one that changes the object in
// the hand or before the player's eyes.
//   In:  r3 event: what happened: {.., +16 controller, +20 which users, +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if a menu opened
// (name unconfirmed)
H3_REPLACE_INT(824A6E80, forge_open_menu_for_button, {
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kMatch = 2, kEditorRules = 5, kGetKind = 0;
    constexpr uint32_t kObjectNumber = 24, kOwnData = 340, kNoData = 0xFFFF;  // of an object: its number in the changed map, and the editor's data
    const uint32_t lookedAtAt = frame.Address(0), heldAt = frame.Address(4), placement = frame.Address(16);
    // An open menu gets the button first
    if (Call(ctx, base, menu_pages_give_controller, kMenus, Load32(event + menu_events::kController), Load32(event + 20)) != 0)
        return 0;
    // Only in a match with the editor's rules that is being played, and only for two buttons
    if (!True(Call(ctx, base, game_in_progress)) || Load32(TlsSlot(ctx, kGame) + 16) != kMatch || True(Call(ctx, base, game_is_playback))
        || !True(Call(ctx, base, engine_round_counts)))
        return 0;
    const uint32_t users = Load32(event + 20), button = Load32(event + menu_events::kButton);
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed || (button != menu_events::kB && button != menu_events::kX))
        return 0;
    const uint32_t rules = Call(ctx, base, multiplayer_engine_get);
    if (rules == 0 || CallMethod(ctx, base, rules, kGetKind) != kEditorRules)
        return 0;
    const uint32_t user = Load32(event + menu_events::kController), player = PlayerOf(ctx, user);
    if (player == kNone)
        return 0;
    const bool isSmall = IsSplitScreen(ctx, base, SignedShort(kUserPlayer + user * kUserSize), lookedAtAt);
    // Only for those who fly around as an editor. Which object do they hold, and which one do they look at?
    Store32(heldAt, kNone);
    Store32(lookedAtAt, kNone);
    if (!True(Call(ctx, base, player_is_forge_monitor, player, heldAt, lookedAtAt)))
        return 0;
    // (B does nothing here, but nobody else may have it)
    if (button != menu_events::kX)
        return 1;
    // The menu for one object, by its number in the changed map; and the list with everything that can be made
    const auto OpenObject = [&](uint32_t number) {
        if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 64u); message != 0)
        {
            Call(ctx, base, forge_object_message_create, message, user, users, 0u, number, isSmall);
            Call(ctx, base, menu_message_post, message);
        }
    };
    const auto OpenList = [&] {
        if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 64u); message != 0)
        {
            Call(ctx, base, forge_object_list_message_create, message, user, users, 0u, 0u, isSmall);
            Call(ctx, base, menu_message_post, message);
        }
    };
    const auto HasData = [&](uint32_t object) { return Load16(Data(ctx, object) + kOwnData) != kNoData; };
    // The object in the hand comes first
    const uint32_t held = Load32(heldAt), lookedAt = Load32(lookedAtAt);
    if (held != kNone && HasData(held))
        OpenObject(SignedShort(Data(ctx, held) + kObjectNumber));
    else if (lookedAt == kNone)
        OpenList();
    else if (const uint32_t number = Load16(Data(ctx, lookedAt) + kObjectNumber); number != kNoData)
    {
        // What the changed map knows about the object: {bits, .., +4 the object that stands there now, +8 the editor's own object, ..}
        Call(ctx, base, map_placement_construct, placement);
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + kChangedMap, Signed16(number), placement);
        uint32_t object = lookedAt;
        bool isMarked = false;
        if (Load32(placement + 8) == lookedAt)
        {
            // The editor's own object stands for another one, such as a place where something appears. (Bit 7 isn't understood)
            isMarked = ((Load16(placement) >> 7) & 1) != 0;
            if (Load32(placement + 4) != kNone)
                object = Load32(placement + 4);
        }
        // Something that belongs to a player can't be changed
        const bool isFree = !True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)) && HasData(object);
        if (isFree || isMarked)
            OpenObject(Signed16(number));
        else
            OpenList();
    }
    return 1;
})

// A line in the menu for a kind of object was pressed: opens the numbers that one can choose for "at least" or "at most", or asks for the
// change when such a number was pressed.
//   In:  r3 screenHandle: the screen {.., +6792 which kind of object}
//        r4 event: what happened
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if something was done
// (name unconfirmed)
H3_REPLACE_INT(824A71C0, forge_properties_press_line, {
    const uint32_t screenHandle = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t numberAt = frame.Address(0), nameAt = frame.Address(4), valueAt = frame.Address(8), change = frame.Address(16);
    const auto QuotaOf = [&](uint32_t kindOfObject) { return TlsSlot(ctx, tls::kGameEngineGlobals) + kindOfObject * kQuotaSize; };
    if (listName == menu::kCreateCategoryList)
    {
        // Which property is it, and has it a value?
        const uint32_t functions = Load32(data), line = CallMethod(ctx, base, listPart, kGetLine);
        if (!True(CallIndirect(ctx, base, Load32(functions + kGetName), data, line, names::kName, nameAt)))
            return 0;
        const uint32_t functions2 = Load32(data), line2 = CallMethod(ctx, base, listPart, kGetLine);
        if (!True(CallIndirect(ctx, base, Load32(functions2 + kGetName), data, line2, names::kValue, valueAt)))
            return 0;
        const uint32_t kind = Load32(screenHandle + 6792), property = Load32(nameAt), quota = QuotaOf(kind);
        if (kind == kNone)
            return 0;
        // Set the numbers that can be chosen: {.., +268 the first one, +272 the one behind the last}
        bool canChoose = true;
        if (property == menu::kBudgetMaximum)
        {
            if (const uint32_t numbers = FindList(screenHandle, menu::kBudgetMaximum); numbers != 0)
            {
                // At most: what can be paid with the money that is left, but never more than the level allows
                const uint32_t limit = Load8(quota + kLimit);
                uint32_t highest = limit;
                if (const double price = Real(quota + kPrice); price != Real(kZero))
                {
                    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals), spentBy = TlsSlot(ctx, tls::kGameEngineGlobals);
                    ctx.f1.f64 = Single(Single(Real(globals + kMoney) - Real(spentBy + kSpentMoney)) / price);
                    Call(ctx, base, game_floor);
                    Store32(numberAt, ToWhole(Single(ctx.f1.f64)));
                    const uint32_t wanted = Load8(quota + kMost) + Load32(numberAt);
                    highest = int32_t(wanted) > int32_t(limit) ? limit : wanted;
                }
                canChoose = highest != 0;
                if (const uint32_t present = Load8(quota + kPresent); canChoose && present <= limit)
                {
                    // At least those that stand there already
                    Store32(numbers + 268, present);
                    Store32(numbers + 272, highest + 1);
                }
                else if (canChoose)
                {
                    Store32(numbers + 268, Load8(quota + kMost));
                    Store32(numbers + 272, Load8(quota + kMost) + 1);
                }
            }
        }
        else if (property == menu::kBudgetMinumum)
            if (const uint32_t numbers = FindList(screenHandle, menu::kBudgetMinumum); numbers != 0)
            {
                // At least: from none to those that stand there
                Store32(numbers + 268, 0);
                Store32(numbers + 272, Load8(quota + kPresent) + 1);
            }
        if (Load8(quota + kPresent) == 0 || !canChoose)
        {
            Call(ctx, base, menu_play_sound, 0u, kNone);
            return 1;
        }
        // Open the numbers beside the line, and light the present one
        Call(ctx, base, list_widget_open_inner_list, Call(ctx, base, widget_find_own_list, listPart), menu::kCommonSpinner, property, 0u);
        const uint32_t spinner = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, menu::kCommonSpinner);
        const uint32_t kindNow = Load32(screenHandle + 6792);
        if (spinner == 0 || kindNow == kNone)
            return 1;
        if (property == menu::kBudgetMaximum || property == menu::kBudgetMinumum)
            if (const uint32_t numbers = FindList(screenHandle, property); numbers != 0)
                Store32(numberAt, Load8(QuotaOf(kindNow) + (property == menu::kBudgetMaximum ? kMost : kLeast)) - Load32(numbers + 268));
        Call(ctx, base, list_widget_choose_data_line, spinner, Load32(numberAt), 0u);
        return 1;
    }
    if (listName != menu::kCommonSpinner)
        return 0;
    // A number was pressed
    if (const uint32_t kind = Load32(screenHandle + 6792); kind != kNone)
    {
        const uint32_t player = PlayerOf(ctx, Load32(event + menu_events::kController)), property = Load32(data + 4), line = CallMethod(ctx, base,
            listPart, kGetChosenLine);
        // Ask for the change: both numbers, one of them new
        const uint32_t quota = QuotaOf(kind);
        SetToZero(change, kChangeSize);
        Store32(change + kObjectTag, Load32(quota + kQuotaTag));
        Store8(change + kNewLeast, Load8(quota + kLeast));
        Store8(change + kNewMost, Load8(quota + kMost));
        Store32(change + kChangeKind, kChangeNumbers);
        Store32(change + kByPlayer, uint16_t(player));
        if (property == menu::kBudgetMaximum || property == menu::kBudgetMinumum)
        {
            CallMethod(ctx, base, data, kGetNumber, line, names::kValue, nameAt);
            Store8(change + (property == menu::kBudgetMaximum ? kNewMost : kNewLeast), Load32(nameAt));
        }
        if (Load8(change + kNewMost) != Load8(quota + kMost) || Load8(change + kNewLeast) != Load8(quota + kLeast))
            Call(ctx, base, simulation_queue_add_forge_change, change);
    }
    CallMethod(ctx, base, listPart, kCloseInnerList);
    return 1;
})

// Opens the list of objects in the level editor, with the line that was chosen last.
//   In:  r3 screen: the screen {.., +6792 which list it shows}
// (name unconfirmed)
H3_REPLACE_INT(824A7780, forge_object_list_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The screen has a list for each kind of object; show the one that was open last
    Call(ctx, base, screen_open_with_script, screen);
    Call(ctx, base, screen_change_shown_part, screen, 0u, Load32(screen + 6792));
    const uint32_t lastLine = Load32(kLastObjectLine);
    if (lastLine == kNone)
        return ctx.r3.u32;
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(screen + 6792));
    return list != 0 ? Call(ctx, base, list_widget_choose, list, lastLine, 1u) : 0;
})

// Makes the lists of objects in the level editor, one for each kind: weapons, vehicles, equipment and so on.
//   In:  r3 screen: the screen {.., +404 its lists, .., +532 how many, .., +6792 the shown list}
// (name unconfirmed)
H3_REPLACE_INT(824A77F8, forge_object_list_make_lists, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kObjectListFunctions = 0x820509A8;
    const uint32_t nameAt = frame.Address(0);
    Call(ctx, base, screen_make_lists, screen);
    // For each kind of object a list of its objects
    const uint32_t kinds = FindList(screen, menu::kCategoriesDatasource);
    for (uint32_t line = CallMethod(ctx, base, kinds, kFirstLine); line != kNone; line = CallMethod(ctx, base, kinds, kNextLine, line))
    {
        CallMethod(ctx, base, kinds, kGetName, line, names::kName, nameAt);
        const uint32_t list = Call(ctx, base, menu_memory_allocate, 1044u);
        if (list == 0)
            continue;
        // {its functions, name, .., +264, +268 the lines, .., +1036 how many, +1040 which kind of object}
        const uint32_t kind = Load32(nameAt);
        Store32(list + 4, 0);
        Store32(list + 264, 0);
        Store32(list, kObjectListFunctions);
        Store32(list + 1036, 0);
        Store32(list + 1040, kind);
        KeepList(ctx, base, screen, list, CallMethod(ctx, base, list, kSetUpWithName, Load32(nameAt)));
    }
    // Light the kind that was open last
    if (const uint32_t lastKind = Load32(kLastObjectList); lastKind != 0)
        if (const uint32_t line = Call(ctx, base, list_find_line_by_name, kinds, names::kName, lastKind); line != kNone)
            if (True(CallMethod(ctx, base, kinds, kGetName, line, names::kName, screen + 6792)))
                if (const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory); list != 0)
                    return Call(ctx, base, list_widget_choose_data_line, list, line, 0u);
    return ctx.r3.u32;
})

// A button was pressed in the list of objects: X opens the menu for the lit kind of object, the bumpers go to the next list or back.
//   In:  r3 screen: the screen {.., +6792 the shown list}
//        r4 event: what happened: {.., +16 controller, +20 which users, +24 13 = pressed, +28 which button}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824A79E8, forge_object_list_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kBudgetPageFunctions = 0x82050A9C, kEntrySize = 12;
    const uint32_t shownList = screen + 6792, button = Load32(event + menu_events::kButton);
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed)
        return Call(ctx, base, screen_press_button, screen, event);
    if (button == menu_events::kX)
    {
        // How many of them there may be. The lit line: {name, the object's tag, price}
        const uint32_t entry = frame.Address(8);
        const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, Load32(shownList));
        const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
        if (data == 0 || int32_t(CallMethod(ctx, base, data, kCountLines)) <= 0)
            return 1;
        const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, list);
        if (!True(CallIndirect(ctx, base, Load32(functions + kGetEntry), data, line, entry, kEntrySize)))
            return 1;
        const uint32_t quota = Call(ctx, base, map_variant_find_quota, TlsSlot(ctx, tls::kGameEngineGlobals) + kChangedMap, Load32(entry + 4));
        if (quota == kNone)
            return 1;
        const uint32_t user = Load32(event + menu_events::kController), room = frame.Address(0);
        Store32(room, 0);
        Store32(room + 4, 0);
        const bool isSmall = user != kNone && IsSplitScreen(ctx, base, SignedShort(kUserPlayer + user * kUserSize), room);
        // Without memory for the message nothing opens
        const uint32_t users = Load32(event + 20), message = Call(ctx, base, menu_memory_allocate, 72u);
        if (message == 0)
            return 1;
        const uint32_t objectName = Load32(entry), below = Load32(screen + 64);
        Call(ctx, base, screen_request_construct, message, isSmall ? menu::kSandboxBudgetScreenSplitscreen : menu::kSandboxBudgetScreen,
            Load32(event + menu_events::kController), users, menu::kTopMost);
        Store32(message + 60, quota);
        Store32(message + 64, below);
        Store32(message + 68, objectName);
        Store32(message, kBudgetPageFunctions);
        Store32(message + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, message);
        return 1;
    }
    if (button != menu_events::kLeftBumper && button != menu_events::kRightBumper)
        return Call(ctx, base, screen_press_button, screen, event);
    // The bumpers. (The left one goes to the next list, the right one to the one before)
    const uint32_t kinds = FindList(screen, menu::kCategoriesDatasource);
    if (kinds == 0)
        return 1;
    const uint32_t oldList = Load32(shownList), oldLine = Call(ctx, base, list_find_line_by_name, kinds, names::kName, oldList);
    uint32_t line = 0;
    if (button == menu_events::kLeftBumper)
    {
        // After the last one comes the first
        line = CallMethod(ctx, base, kinds, kNextLine, oldLine);
        if (line == kNone)
            line = CallMethod(ctx, base, kinds, kFirstLine);
    }
    else if (line = CallMethod(ctx, base, kinds, kLineBefore, oldLine); line == kNone)
    {
        // Before the first one comes the last: go on until there is no next one
        line = oldLine;
        for (uint32_t next = CallMethod(ctx, base, kinds, kNextLine, oldLine); next != kNone; next = CallMethod(ctx, base, kinds, kNextLine, next))
            line = next;
    }
    // Show that list, and light its name in the list of kinds
    if (!True(CallMethod(ctx, base, kinds, kGetName, line, names::kName, shownList)))
        Store32(shownList, oldList);
    else if (const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kCategory); list != 0)
        Call(ctx, base, list_widget_choose_data_line, list, line, 0u);
    return 1;
})

// Closes the list of objects and remembers which one was open.
//   In:  r3 the screen
// (name unconfirmed)
H3_REPLACE_INT(824A7F10, forge_object_list_close, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_close_and_free, screen);
    Store32(kLastObjectList, Load32(screen + 6792));
    return result;
})

// An object was chosen in the list of objects: asks the game to make it, if it can be paid for and there aren't too many of them.
//   In:  r3 screen: the screen {.., +6792 the shown list}
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the objects
//   Out: r3 = 1 if it was done
// (name unconfirmed)
H3_REPLACE_INT(824A7F48, forge_object_list_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kEntrySize = 12;
    // Where the monitor of each player points at: 12 bytes each
    constexpr uint32_t kPointedAt = 0xE18C + 140;
    const uint32_t entry = frame.Address(0), change = frame.Address(16);
    // The pressed line: {name, the object's tag, price}
    const uint32_t functions = Load32(data), line = CallMethod(ctx, base, listPart, kGetChosenLine);
    CallIndirect(ctx, base, Load32(functions + kGetEntry), data, line, entry, kEntrySize);
    const uint32_t object = Load32(entry + 4), globals = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t quota = Call(ctx, base, map_variant_find_quota, globals + kChangedMap, object);
    // Too expensive? Then only if it was paid for already: there are fewer than wanted
    if (Single(Real(TlsSlot(ctx, tls::kGameEngineGlobals) + kSpentMoney) + Real(entry + 8)) > Real(TlsSlot(ctx, tls::kGameEngineGlobals) + kMoney))
    {
        const uint32_t numbers = TlsSlot(ctx, tls::kGameEngineGlobals) + quota * kQuotaSize, present = Load8(numbers + kPresent);
        if (Load8(numbers + kMost) <= present || Load8(numbers + kLimit) <= present)
            return 0;
    }
    if (const uint32_t player = PlayerOf(ctx, Load32(event + menu_events::kController)); player != kNone)
    {
        // Ask for the object, at the place that the player points at. The console that leads the game decides
        SetToZero(change, kChangeSize);
        Store32(change + kChangeKind, kMakeObject);
        Store32(change + kObjectTag, object);
        Store32(change + kByPlayer, uint16_t(player));
        Copy(change + kPlace, TlsSlot(ctx, tls::kGameEngineGlobals) + kPointedAt + uint16_t(player) * 12, 12);
        Call(ctx, base, simulation_queue_add_forge_change, change);
    }
    // Remember the line for the next time, and close the list
    const uint32_t listFunctions = Load32(listPart);
    Store32(kLastObjectList, Load32(screen + 6792));
    const uint32_t chosen = CallIndirect(ctx, base, Load32(listFunctions + kGetChosenLine), listPart), screenFunctions = Load32(screen);
    Store32(kLastObjectLine, chosen);
    CallIndirect(ctx, base, Load32(screenFunctions + kPageClose), screen, 0u, 1u);
    return 1;
})

// Gives the data of a line of the list of objects.
//   In:  r3 list: the list {.., +268 12 bytes for each line}
//        r4 line: which line
//        r5 to: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A8158, forge_object_line_copy, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, to, line * 12 + list + 268, 12u);
    return 1;
})

// Adds all objects of one kind that the level has to the list of objects, but only those that fit the game's kind.
//   In:  r3 list: the list {.., +268 lines {name, object, price}, .., +1036 how many}
//        r4 objects: the level's objects of this kind, 48 bytes each
// (name unconfirmed)
H3_REPLACE_INT(824A81A0, forge_object_list_add_all, {
    const uint32_t list = ctx.r3.u32, objects = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEntrySize = 48, kAllRules = 0x3FF, kLineSize = 12;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(objects)); ++i)
    {
        // {.., +12 the object's tag, +16 its name, .., +24 price, ..}
        const uint32_t entry = Load32(objects + 4) + i * kEntrySize;
        const uint32_t object = Load32(entry + 12), name = Load32(entry + 16);
        const double price = Real(entry + 24);
        // The object may be meant only for some rules: one bit each, and none or all bits mean all rules
        const uint32_t definition = TagData(object);
        if (int32_t(Load32(definition + 236)) > 0)
        {
            const uint32_t rules = Load16(Load32(definition + 240)), present = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 404);
            if ((rules & kAllRules) != 0 && rules != kAllRules && (present == 10 || (ShiftBit(present) & rules) == 0))
                continue;
        }
        // A new line: {name, tag, price}
        const uint32_t line = list + 268 + Load32(list + 1036) * kLineSize;
        Store32(list + 1036, Load32(list + 1036) + 1);
        Store32(line, name);
        Store32(line + 4, object);
        Store32(line + 8, RealAsWord(price));
    }
    return ctx.r3.u32;
})

// Fills a list of objects with those that the level offers. Which kind it shows depends on its name.
//   In:  r3 list: the list {.., +1040 its name}
//        r4 name: how the screen calls it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A82C0, forge_object_list_fill, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kCategoryGoals = 0x10543;  // the game's own name
    Store32(list + 4, name);
    const uint32_t level = Load32(kScenario);
    if (level == 0)
        return 1;
    Store32(list + 1036, 0);
    // Where the level's tag has the objects of each kind (their official names are "map variant vehicle palette" and so on)
    uint32_t at = 0;
    switch (Load32(list + 1040))
    {
    case menu::kCategoryVehicles: at = 488; break;
    case menu::kCategoryWeapons: at = 500; break;
    case menu::kCategoryEquipment: at = 512; break;
    case menu::kCategoryScenery: at = 524; break;
    case menu::kCategoryTeleporters: at = 536; break;
    case kCategoryGoals: at = 548; break;
    case menu::kCategorySpawners: at = 560; break;
    default: return 1;
    }
    Call(ctx, base, forge_object_list_add_all, list, level + at);
    return 1;
})

// Gives how many objects of a line can still be made.
//   In:  r3 list: the list {.., +268 12 bytes for each line, .., +1036 how many}
//        r4 line: which line
//        r5 column: which column; only 0x10546
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A8380, forge_object_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 1036)) || column != menu::kItemsLeft)
        return 0;
    // The line knows the object's tag; the changed map has the numbers for it
    const uint32_t quota = Call(ctx, base, map_variant_find_quota, TlsSlot(ctx, tls::kGameEngineGlobals) + kChangedMap,
        Load32(list + 268 + line * 12 + 4));
    const uint32_t numbers = TlsSlot(ctx, tls::kGameEngineGlobals) + quota * kQuotaSize;
    Store32(numberAt, quota != kNone ? Load8(numbers + kLimit) - Load8(numbers + kPresent) : kNone);
    return 1;
})

// Gives the name of the object in a line.
//   In:  r3 list: the list {.., +268 12 bytes for each line, .., +1036 how many}
//        r4 line: which line
//        r5 column: which column; only 668
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A8518, forge_object_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != names::kName || int32_t(line) < 0 || int32_t(line) >= int32_t(Load32(list + 1036)))
        return 0;
    // A line: {name, the object's tag, price}
    Store32(nameAt, Load32(list + 268 + line * 12));
    return 1;
})

// Makes a list of the numbers from one to another.
//   In:  r3 the list
//        r4 name: its name
//        r5 first: the first number
//        r6 the end
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A8560, number_range_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, first = ctx.r5.u32, end = ctx.r6.u32;
    // Only the ends are kept; the numbers between them come from the number of the line
    Store32(list + 4, name);
    Store32(list + 272, end);
    Store32(list + 268, first);
    return 1;
})

// A list of numbers has no columns.
//   In:  r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824A8578, number_range_list_get_columns, {
    const uint32_t countAt = ctx.r5.u32;
    Store32(countAt, 0);
    return ctx.r3.u32;
})

// Gives the number in a line of a list of numbers.
//   In:  r3 list: the list {.., +268 the first number}
//        r4 line: which line
//        r5 to: where to put it
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824A8588, number_range_list_get_line, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, to = ctx.r5.u32;
    Store32(to, Load32(list + 268) + line);
    return 1;
})

// Gives the number in a line of a list of numbers, if there is such a line.
//   In:  r3 list: the list {.., +268 the first number, +272 the end}
//        r4 line: which line
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A85A0, number_range_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, numberAt = ctx.r6.u32;
    const uint32_t first = Load32(list + 268), end = Load32(list + 272);
    if (int32_t(line) < 0 || int32_t(line) >= int32_t(end - first))
        return 0;
    // The first line has the first number
    Store32(numberAt, first + line);
    return 1;
})

// Sets up the message that opens the list of objects in the level editor.
//   In:  r3 the message
//        r4 controller: whose controller
//        r5 users: which users
//        r8 isSmall: 1 when the screen is divided
// (name unconfirmed)
H3_REPLACE_INT(824A85D8, forge_object_list_message_create, {
    const uint32_t message = ctx.r3.u32, controller = ctx.r4.u32, users = ctx.r5.u32, isSmall = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kObjectListRequest = 0x8204E4DC;
    // There is a narrower one for a divided screen
    Call(ctx, base, screen_request_construct, message, True(isSmall) ? menu::kSandboxObjectsMenuSplitscreen : menu::kSandboxObjectsMenu, controller,
        users, menu::kTopMost);
    Store32(message, kObjectListRequest);
    // It begins with the weapons
    Store32(message + 60, menu::kCategoryWeapons);
    return message;
})

// The message that opens the list of objects tells it which kind to show.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(824A8640, forge_object_list_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 6792, Load32(message + 60));
    return ctx.r3.u32;
})

// Sets up the message that opens the menu for one object in the level editor.
//   In:  r3 the message
//        r4 controller: whose controller
//        r5 users: which users
//        r7 object: which object
//        r8 isSmall: 1 when the screen is divided
// (name unconfirmed)
H3_REPLACE_INT(824A8650, forge_object_message_create, {
    const uint32_t message = ctx.r3.u32, controller = ctx.r4.u32, users = ctx.r5.u32, object = ctx.r7.u32, isSmall = ctx.r8.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kObjectRequest = 0x82050A8C;
    // There is a narrower one for a divided screen
    Call(ctx, base, screen_request_construct, message,
        True(isSmall) ? menu::kSandboxObjectPropertiesPanelSplitscreen : menu::kSandboxObjectPropertiesPanel, controller, users, menu::kTopMost);
    // Which object it is about
    Store32(message + 60, object);
    Store32(message, kObjectRequest);
    return message;
})

// The message that opens the menu for a kind of object tells it which one it is.
//   In:  r3 the message
//        r4 the screen
// (name unconfirmed)
H3_REPLACE_INT(824A86C0, forge_kind_message_apply, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    Store32(screen + 6792, Load32(message + 60));
    Store32(screen + 6796, Load32(message + 64));
    Store32(screen + 6800, Load32(message + 68));
    return ctx.r3.u32;
})
