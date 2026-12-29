// Functions for the page with the wishes for the search for players, for the page that is seen after a match against players that the
// search has found, and for the page with a player's results and medals.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "interface/menu_events.h"
#include "interface/widget_kinds.h"
#include "interface/list_columns.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(8239E078, user_show_friends_page);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B1F10, lobby_set_kind);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(8246B2B8, after_match_other_leads);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C298, after_match_find_player_who_stays);
H3_GAME_FUNCTION(8246C5E0, lobby_get_player_entry);
H3_GAME_FUNCTION(8246C698, network_session_get_player_entry);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(824792B0, lobby_ask_to_start);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485230, screen_make_lists);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82491EB0, picture_widget_create_2);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824954F8, session_get_known_number);
H3_GAME_FUNCTION(824955B0, match_statistics_update_2);
H3_GAME_FUNCTION(824CB120, search_preference_page_hide_line);
H3_GAME_FUNCTION(824CB200, search_preference_page_show_picture);
H3_GAME_FUNCTION(824CBE70, after_match_page_show_state);
H3_GAME_FUNCTION(824CBF70, after_match_player_wants_to_stay);
H3_GAME_FUNCTION(824CBFF0, after_match_page_update_countdown);
H3_GAME_FUNCTION(824CC938, player_page_message_new);
H3_GAME_FUNCTION(824CCAD8, player_action_list_new);
H3_GAME_FUNCTION(824CCB70, player_action_list_set_player);
H3_GAME_FUNCTION(824CCBE8, player_actions_make);
H3_GAME_FUNCTION(824CD368, medal_list_make);
H3_GAME_FUNCTION(824CDD28, player_results_page_fill);
H3_GAME_FUNCTION(824CE890, player_find_record);
H3_GAME_FUNCTION(824CF410, player_results_page_show_medal);
H3_GAME_FUNCTION(824CFF88, results_find_player);
H3_GAME_FUNCTION(824E1958, list_widget_initialize);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E6438, text_widget_create);
H3_GAME_FUNCTION(824EA728, player_list_widget_construct);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::menu_lists::AddColumns;
    using h3::native::objects::Single;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kMedalNames = 0x82033C10;  // the names of the texts with the names of the 58 medals
    constexpr uint32_t kMedalDescriptions = 0x82033CF8;  // the names of the texts that describe the 58 medals
}

// Tells how many lines the list with what can be done with a player has.
//   In:  r3 record: the list {.., +592 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824CCAD0, player_action_list_get_count, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 592);
})

// Makes the four pieces of text that the page for the search preference fills in: each has a name in the texts, such as "<hopper-name/>".
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CAD88, search_preference_page_make_fill_ins, {
    constexpr uint32_t kHopperNameWord = 0x82054430, kHopperPopulationWord = 0x8205444C, kSearchPreferenceWord = 0x82054474,
        kSearchPreferenceDescriptionWord = 0x8205449C, kFillHopperName = 0x824CB660, kFillHopperPopulation = 0x824CB6D8, kFillName = 0x824CB790,
        kFillDescription = 0x824CB858;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Each piece has 20 bytes: {functions, +4 its name in the texts, +8 0, +12 the page, +16 the function that writes it}.
    // Without memory the screen gets 0, and the text stays as it is
    AddFillIn(ctx, base, screen, kHopperNameWord, kFillHopperName);
    // The playlist, and how many people play it now
    AddFillIn(ctx, base, screen, kHopperPopulationWord, kFillHopperPopulation);
    // What matters most in the search, with a longer text about it
    AddFillIn(ctx, base, screen, kSearchPreferenceWord, kFillName);
    AddFillIn(ctx, base, screen, kSearchPreferenceDescriptionWord, kFillDescription);
    return Call(ctx, base, screen_open, screen);
})

// Opens the page where the player chooses what matters most in the search. The choice that counts now is lit.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CAEF8, search_preference_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_open_with_script, screen);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSearchPreference);
    uint32_t data = 0;
    if (list != 0)
        data = Call(ctx, base, list_widget_get_data, list);
    // One line only appears for ranked playlists
    const uint32_t leftOfHiding = Call(ctx, base, search_preference_page_hide_line, screen);
    uint32_t left = 0;
    // Go through all lines: which one stands for the choice that counts now?
    if (list == 0 || data == 0)
        return leftOfHiding;
    const uint32_t firstLine = CallMethod(ctx, base, data, 24);
    if (firstLine == kNone)
        return firstLine;
    uint32_t line = firstLine;
    do
    {
        const uint32_t hasValue = CallMethod(ctx, base, data, 44, line, names::kValue, frame.Address(0));
        if (True(hasValue))
        {
            // 0 nothing, 1 the skill, 2 the connection, 3 the language
            const uint32_t preference = Call(ctx, base, session_get_known_number);
            if (preference == Load32(frame.Address(0)))
                Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
        }
        const uint32_t nextLine = CallMethod(ctx, base, data, 28, line);
        line = nextLine;
        left = nextLine;
    } while (line != kNone);
    return left;
})

// Keeps the page for the search preference up to date. Only the leader of the group can change it.
//   In:  r3 screen: the page {.., +110872 what the players may do}
//        r4 time: the time of the menus
// (name unconfirmed)
H3_REPLACE_INT(824CAFF8, search_preference_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto FindChoices = [&] { return Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSearchPreference); };
    // For everybody but the leader the list is only to look at
    const uint32_t isHost = Call(ctx, base, network_session_is_host), choices = FindChoices();
    if (choices != 0)
        CallMethod(ctx, base, choices, 32, isHost);
    Call(ctx, base, search_preference_page_hide_line, screen);
    // The text for the line that is lit: function 13 of the data gives its name. Without one the text says what the choice is about
    const uint32_t name = frame.Address(0), sameChoices = FindChoices(),
                   data = sameChoices != 0 ? Call(ctx, base, list_widget_get_data, sameChoices) : 0;
    Store32(name, kNone);
    const bool hasHelp =
        data != 0 && True(CallMethod(ctx, base, data, 52, Call(ctx, base, menu_list_get_data_line, sameChoices), names::kDescription, name));
    Call(ctx, base, widget_give_to_child, screen, names::kDescription, hasHelp ? Load32(name) : menu::kSearchPreferenceValueDescription);
    Call(ctx, base, search_preference_page_show_picture, screen);
    Call(ctx, base, match_statistics_update_2, screen + 0x1B118, screen + 0x1C164, screen + 0x1C15C);
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Takes the line "skill" from the list when the playlist isn't ranked: skill counts only in ranked matches.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many}
// (name unconfirmed)
H3_REPLACE_INT(824CB120, search_preference_page_hide_line, {
    const uint32_t screen = ctx.r3.u32;
    constexpr uint32_t kLists = 404, kListCount = 532, kName = 4;  // on the screen; of a list
    constexpr uint32_t kShowAll = 92, kHide = 96, kIsRanked = 82;  // functions of a list; in a playlist
    GuestFrame frame(ctx, base, 112);
    // The list with the preferences
    uint32_t list = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(screen + kListCount)) && list == 0; ++i)
        if (const uint32_t one = Load32(screen + kLists + i * 4); Load32(one + kName) == menu::kSearchPreference)
            list = one;
    if (list == 0)
        return screen;
    // First all lines are shown again. In a ranked playlist everything can be chosen; in the others the skill doesn't count
    const uint32_t playlistNumber = Call(ctx, base, session_get_game_list_number), playlist = frame.Address(0);
    CallMethod(ctx, base, list, kShowAll);
    const uint32_t isFound = Call(ctx, base, session_find_game_list, playlistNumber, playlist);
    if (True(isFound) && Load8(playlist + kIsRanked) != 0)
        return isFound;
    return CallMethod(ctx, base, list, kHide, names::kName, menu::kSearchPreferenceSkill);
})

// What matters most in the search was chosen: it counts from now on, and the page closes.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824CB4C0, search_preference_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    if (listName != menu::kSearchPreference)
        return 0;
    const uint32_t isHost = Call(ctx, base, network_session_is_host);
    // Only the one who leads the lobby can change it.
    if (True(isHost))
    {
        const uint32_t searchPreferenceList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSearchPreference);
        if (searchPreferenceList == 0)
            return 1;
        const uint32_t listFunctions = Load32(listPart);
        const uint32_t dataFunctions = Load32(data);
        const uint32_t getLine = Load32(listFunctions + 20);
        Store32(frame.Address(0), kNone);
        const uint32_t line = CallIndirect(ctx, base, getLine, listPart, 0u, 0u, listPart, menu::kSearchPreference, 0u, 0u, kNone);
        const uint32_t hasValue = CallIndirect(ctx, base, Load32(dataFunctions + 44), data, line, names::kValue, frame.Address(0));
        if (True(hasValue))
        {
            const uint32_t preference = Load32(frame.Address(0));
            // 0 nothing, 1 the skill, 2 the connection, 3 the language
            if (preference <= 3)
                Call(ctx, base, lobby_set_kind, preference);
        }
        CallMethod(ctx, base, screen, 192, 0u, 1u);
        return 1;
    }
    // The others get a message.
    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kPartyLeaderOnly, 0u, 0u, Load32(event + 16), 0u, 1u);
    return 1;
})

// Makes a part for the page for the search preference: the picture "statistics" is of its own kind, all others are texts.
//   In:  r4 definition: how the designers describe the part: {.., +4 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824CB5D8, search_preference_page_make_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 4) == menu::kStatistics)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 1112u);
        if (memory == 0)
            return 0;
        return Call(ctx, base, picture_widget_create_2, memory);
    }
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 288u);
    if (memory2 != 0)
        return Call(ctx, base, text_widget_create, memory2);
    return 0;
})

// Writes the text "<hopper-name/>": the name of the chosen playlist.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CB660, search_preference_page_fill_hopper_name, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 640);
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    const uint32_t isFound = Call(ctx, base, session_find_game_list, gameListNumber, frame.Address(0));
    // It begins with its name
    if (!True(isFound))
        return 0;
    Store16(frame.Address(96), 0);
    Call(ctx, base, wide_string_copy_256, frame.Address(96), frame.Address(0));
    const uint32_t mostLetters = size > 256 ? 256 : size;
    Call(ctx, base, ustrncpy, text, frame.Address(96), mostLetters);
    return 1;
})

// Writes the text "<search-preference/>": what matters most in the search.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824CB790, search_preference_page_fill_name, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    enum Preference : uint32_t { kNothing = 0, kSkill = 1, kConnection = 2 };  // else the language
    constexpr uint32_t kFindText = 124, kRoom = 1024;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t found = frame.Address(0);
    Store16(found, 0);
    // The page looks the text up
    const uint32_t preference = Call(ctx, base, session_get_known_number);
    const uint32_t name = preference == kNothing ? menu::kSearchPreferenceNone
        : preference == kSkill ? menu::kSearchPreferenceSkill
        : preference == kConnection ? menu::kSearchPreferenceConnection : menu::kSearchPreferenceLanguage;
    if (!True(CallMethod(ctx, base, screen, kFindText, name, found)))
        return 0;
    Call(ctx, base, ustrncpy, text, found, size < kRoom ? size : kRoom);
    return 1;
})

// Writes the text "<search-preference-description/>": what it means that this matters most in the search.
//   In:  r3 screen: the page
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is something to write
// (name unconfirmed)
H3_REPLACE_INT(824CB858, search_preference_page_fill_description, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    enum Preference : uint32_t { kNothing = 0, kSkill = 1, kConnection = 2 };  // else the language
    constexpr uint32_t kFindText = 124, kRoom = 1024;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t found = frame.Address(0);
    Store16(found, 0);
    // The page looks the text up
    const uint32_t preference = Call(ctx, base, session_get_known_number);
    const uint32_t name = preference == kNothing ? menu::kSearchPreferenceNoneDescription
        : preference == kSkill ? menu::kSearchPreferenceSkillDescription
        : preference == kConnection ? menu::kSearchPreferenceConnectionDescription : menu::kSearchPreferenceLanguageDescription;
    if (!True(CallMethod(ctx, base, screen, kFindText, name, found)))
        return 0;
    Call(ctx, base, ustrncpy, text, found, size < kRoom ? size : kRoom);
    return 1;
})

// Makes the four pieces of text that the page after a match fills in: each has a name in the texts, such as "<hopper-name/>".
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CB9A0, after_match_page_make_fill_ins, {
    constexpr uint32_t kHopperNameWord = 0x82054430, kHopperPopulationWord = 0x8205444C, kPartyLeaderWord = 0x820545A8,
        kCurrentPlayersWord = 0x820545C4, kFillHopperName = 0x824CC6E0, kFillHopperPopulation = 0x824CC770, kFillPartyLeader = 0x824CC818,
        kFillCurrentPlayers = 0x824CC880;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Each piece has 20 bytes: {functions, +4 its name in the texts, +8 0, +12 the page, +16 the function that writes it}.
    // Without memory the screen gets 0, and the text stays as it is
    AddFillIn(ctx, base, screen, kHopperNameWord, kFillHopperName);
    // The playlist, and how many people play it now
    AddFillIn(ctx, base, screen, kHopperPopulationWord, kFillHopperPopulation);
    // Who leads the group, and how many players there are
    AddFillIn(ctx, base, screen, kPartyLeaderWord, kFillPartyLeader);
    return AddFillIn(ctx, base, screen, kCurrentPlayersWord, kFillCurrentPlayers);
})

// Opens the page that is seen after a match.
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CBB18, after_match_page_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, screen_open_with_script, screen);
    // The lobby doesn't begin a new search by itself after this match
    Store8(kLobbyMustSearch, 0);
    return result;
})

// Makes a list for the page after a match; the one with the players is of its own kind.
//   In:  r4 definition: how the designers describe the part: {.., +20 its name}
//   Out: r3 = the part, or 0 when there is no memory
// (name unconfirmed)
H3_REPLACE_INT(824CBB48, after_match_page_make_list_part, {
    const uint32_t definition = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(definition + 20) == menu::kRoster)
    {
        // Take memory for it; without memory it is left out
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 584u);
        if (memory == 0)
            return 0;
        return Call(ctx, base, player_list_widget_construct, memory, 1u);
    }
    const uint32_t memory2 = Call(ctx, base, menu_memory_allocate, 320u);
    if (memory2 != 0)
        return Call(ctx, base, list_widget_initialize, memory2);
    return 0;
})

// Keeps the page after a match up to date: its state, how many players there are, and the help texts. A sound is heard when one more
// wants to stay together.
//   In:  r3 screen: the page {.., +10952 what is told about the time after the match, 248 bytes (with +11052 who stays, +11056 it is decided),
//        .., +11204 playlist, .., +11212 how many people play it, .., +11220 who wanted to stay before}
//        r4 now: the time
// (name unconfirmed)
H3_REPLACE_INT(824CBBD8, after_match_page_update, {
    const uint32_t screen = ctx.r3.u32, now = ctx.r4.u32;
    constexpr uint32_t kState = 10952, kStateSize = 248, kWhoStays = kState + 100, kIsDecided = kState + 104;  // in the page
    constexpr uint32_t kPopulation = 11204, kStayedBefore = 11220;  // for which playlist, .., +8 how many people play it; who wanted to stay before
    constexpr uint32_t kAfterMatch = 5;                             // what goes on just now
    constexpr uint32_t kOneMoreStays = 19;                          // a sound
    GuestFrame frame(ctx, base, 400);
    const uint32_t playlist = frame.Address(0), state = frame.Address(96);
    if (const uint32_t players = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kRoster); players != 0)
        Store8(players + 323, 1);
    if (True(Call(ctx, base, session_find_game_list, Call(ctx, base, session_get_game_list_number), playlist)))
    {
        // How many people play it now? Only if the number was fetched for the chosen playlist, and is more than 0
        uint32_t playersOnline = kNone;
        if (const uint32_t fetched = Load16(screen + kPopulation); fetched != 0xFFFF)
            if (fetched == uint16_t(Call(ctx, base, session_get_game_list_number)) && int32_t(Load32(screen + kPopulation + 8)) > 0)
                playersOnline = Load32(screen + kPopulation + 8);
        // What goes on? The page keeps the last thing that was told about the time after the match
        Call(ctx, base, session_describe_state, state);
        Call(ctx, base, memory_copy, kSearchDescription, state, kStateSize);
        if (Load32(state) == kAfterMatch)
            Call(ctx, base, memory_copy, screen + kState, state, kStateSize);
        Call(ctx, base, after_match_page_show_state, screen, 0u, playlist, screen + kState);
        Call(ctx, base, after_match_page_update_countdown, screen, now, 0u, 0u, screen + kState);

        // The tip depends on whether there were teams (bit 0 at +260 of the rules), and whether the playlist counts for the rank (+82)
        const uint32_t rules = Call(ctx, base, active_session_get_rules);
        const bool hasTeams = rules != 0 && (Load8(rules + 260) & 1) != 0, isRanked = Load8(playlist + 82) != 0;
        const uint32_t tip = isRanked ? (hasTeams ? menu::kMatchmakingPostgameTipRankedTeam : menu::kMatchmakingPostgameTipRankedFfa)
                          : (hasTeams ? menu::kMatchmakingPostgameTipUnrankedTeam : menu::kMatchmakingPostgameTipUnrankedFfa);
        Call(ctx, base, widget_give_to_child, screen, menu::kTips, tip);
        // Who leads the group is only shown if there is more than one player
        const auto IsGroup = [&] { return int32_t(Call(ctx, base, session_get_player_count)) > 1; };
        ShowPart(ctx, base, screen, widgets::kText, menu::kPartyLeader, IsGroup());
        ShowPart(ctx, base, screen, widgets::kPicture, menu::kPartyLeaderUnderline, IsGroup());
        // The sign that the next match is prepared
        ShowPart(ctx, base, screen, widgets::kGroup, menu::kPreparingForRematch, Load8(screen + kIsDecided));
        Call(ctx, base, widget_give_to_child, screen, menu::kHopperName, playersOnline == kNone ? menu::kHopperName : menu::kHopperWithPopulation);
        // One more wants to stay: a sound
        const uint32_t count = Call(ctx, base, bit_count, Load32(screen + kWhoStays));
        if (count > Call(ctx, base, bit_count, Load32(screen + kStayedBefore)))
        {
            Call(ctx, base, menu_play_sound, kOneMoreStays, Load32(screen + 364));
            Store32(screen + kStayedBefore, Load32(screen + kWhoStays));
        }
    }
    Call(ctx, base, match_statistics_update_2, screen + 6792, screen + kPopulation, screen + kPopulation + 4);
    return Call(ctx, base, screen_update_and_check_user, screen, now);
})

// Writes the state after a match: whether the players may stay together, and whether this one wants to.
//   In:  r3 screen: the page
//        r5 gameList: the list of games {.., +82 whether it is ranked}
//        r6 state: the state {.., +88, +89 the steps, .., +104 the players stay together}
// (name unconfirmed)
H3_REPLACE_INT(824CBE70, after_match_page_show_state, {
    const uint32_t screen = ctx.r3.u32, gameList = ctx.r5.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // +88 the playlist allows it, +89 there is room for it, +104 it was decided: the players stay together
    const uint32_t isHost = Call(ctx, base, network_session_is_host);
    const uint32_t wantsToStay = Call(ctx, base, after_match_player_wants_to_stay, state);
    const uint32_t isStaying = Load8(state + 104);
    uint32_t textName = 0;
    // Not decided yet: tell what the players can do, or what they wait for.
    // Not decided yet
    if (isStaying == 0)
    {
        if (Load8(state + 88) == 0)
            textName = menu::kMatchmakingPostgameStatusRematchDisabled;
        else if (Load8(state + 89) == 0)
            textName = menu::kMatchmakingPostgameStatusPrepareToDeploy;
        // Is it already asked for by this group?
        else if (True(wantsToStay))
            textName = menu::kMatchmakingPostgameStatusPartyHasVotedToJoin;
        // Only the leader can ask for it, with the button X
        else if (True(isHost))
        {
            if (Load8(gameList + 82) == 0)
                textName = menu::kMatchmakingPostgameStatusPressXToJoinUnranked;
            else
                textName = menu::kMatchmakingPostgameStatusPressXToJoinRanked;
        }
        else
            textName = menu::kMatchmakingPostgameStatusPartyLeaderCanJoin;
    }
    // It is decided. (The original asks for all of the above once more here, but one of the next two questions is always true)
    else if (True(wantsToStay))
        textName = menu::kMatchmakingPostgameStatusPreparingForRematchVoted;
    else
        textName = menu::kMatchmakingPostgameStatusPreparingForRematch;
    // Show the text at the bottom of the page.
    return Call(ctx, base, widget_give_to_child, screen, menu::kStatus, textName);
})

// Tells whether the player at this console wants to stay together with the others after the match.
//   In:  r3 state: the state {.., +96 one bit for each player}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(824CBF70, after_match_player_wants_to_stay, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Nobody plays at this console, or the lobby doesn't know the player: no
    const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
    if (firstPlayerHere == kNone)
        return 0;
    const uint32_t player = Call(ctx, base, lobby_get_player_entry, firstPlayerHere);
    if (player == 0)
        return 0;
    // Only those who follow somebody else are asked at all
    const uint32_t somebodyElseLeads = Call(ctx, base, after_match_other_leads);
    if (!True(somebodyElseLeads))
        return 0;
    // (The bits belong to the players of the match, not to those of the group: so the number is another one)
    const uint32_t playerNumber = Call(ctx, base, after_match_find_player_who_stays, player);
    if (playerNumber != kNone)
        return ((ShiftBit(playerNumber) & Load32(state + 96)) != 0 ? 1u : 0u);
    return 0;
})

// The answer to a question that the page after a match asked: whether to leave.
//   In:  r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824CC260, after_match_page_handle_answer, {
    const uint32_t answer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const bool isYes = Load32(answer + 24) == 0;
    switch (Load32(answer + 28))
    {
    // Leave the group
    case questions::kLeavePostgameLobby:
        if (isYes)
            Call(ctx, base, network_request_leaving, 0u);
        return 1;
    // The player has voted to stay with the others, and wants to go on alone all the same
    case questions::kPostGameLeaveVotedToPartyUp:
        if (isYes)
            Call(ctx, base, lobby_ask_to_start);
        return 1;
    // The player has to choose first where to store
    case questions::kNeedToSelectStorageDeviceToSave:
        if (isYes)
            Call(ctx, base, user_begin_sign_in_check, Load32(answer + 16));
        return 1;
    default:
        return 0;
    }
})

// A button was pressed on the page after a match: B asks whether to leave, X says that the player wants to stay together with the
// others.
//   In:  r3 screen: the page {.., +10952 the state}
//        r4 event: what happened: {.., +16 controller, .., +24 13 = pressed, +28 which button}
//        r5 to r10: only handed on
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824CC310, after_match_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kBackButton = 13;
    GuestFrame frame(ctx, base, 64);
    const uint32_t controllerAt = event + menu_events::kController;
    if (Load32(event + menu_events::kInput) != menu_events::kButtonPressed)
        return Call(ctx, base, screen_press_button, screen, event);
    switch (Load32(event + menu_events::kButton))
    {
    case menu_events::kB:
        // The leader takes the whole group along. After a vote to stay with the others there is a question first
        if (!True(Call(ctx, base, network_session_is_host)))
            AskQuestion(ctx, base, screen, Load32(controllerAt), questions::kLeavePostgameLobby, true);
        else if (True(Call(ctx, base, after_match_player_wants_to_stay, screen + 0x2AC8)))
            AskQuestion(ctx, base, screen, Load32(controllerAt), questions::kPostGameLeaveVotedToPartyUp, true);
        else
            Call(ctx, base, lobby_ask_to_start);
        return 1;
    case menu_events::kX:
        // This player wants to stay together with the others. They are only told if this is new
        if (True(Call(ctx, base, network_session_is_host)))
        {
            const uint32_t controller = Load32(controllerAt), wantsAt = kUserWantsParty + controller * 28;
            const bool wantedBefore = Load8(wantsAt) == 1;
            Store8(wantsAt, 1);
            if (!wantedBefore)
                Call(ctx, base, user_send_looks, controller);
            return 1;
        }
        break;
    case menu_events::kY:
        // The friends of the user
        if (True(Call(ctx, base, console_is_online)))
            Call(ctx, base, user_show_friends_page, Load32(controllerAt));
        break;
    case kBackButton:
        // The page with the statistics of the match, if there are any
        if (Call(ctx, base, match_statistics_get) != 0)
        {
            const uint32_t request = Call(ctx, base, menu_memory_allocate, 60u);
            if (request == 0)
                return 1;
            const uint32_t ownName = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
            Call(ctx, base, screen_request_construct, request, menu::kCarnageReport, 255u, window, ownName);
            Call(ctx, base, menu_message_post, request);
            return 1;
        }
        break;
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// A player in the list was pressed: opens the page with that player.
//   In:  r3 screen: the page
//        r4 event: what happened: {.., +16 which controller}
//        r5 listName: the list's name
//        r6 listPart: the list on the screen
//        r7 data: the list with the lines
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824CC598, after_match_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t isUsed = 0;
    // Only the list of the players
    if (listName == menu::kRoster)
    {
        const uint32_t listFunctions = Load32(listPart);
        const uint32_t dataFunctions = Load32(data);
        Store32(frame.Address(0), kNone);
        // Which line is chosen, and which player it stands for
        const uint32_t chosenLine = CallIndirect(ctx, base, Load32(listFunctions + 20), listPart);
        const uint32_t isPlayer = CallIndirect(ctx, base, Load32(dataFunctions + 44), data, chosenLine, menu::kPlayerIndex, frame.Address(0));
        // A player was chosen: open the page about that player.
        if (True(isPlayer))
        {
            const uint32_t localPlayer = Call(ctx, base, session_find_local_player, Load32(event + 16));
            if (localPlayer != kNone)
            {
                const uint32_t self = Call(ctx, base, network_session_get_player_entry, localPlayer);
                const uint32_t other = Call(ctx, base, network_session_get_player_entry, Load32(frame.Address(0)));
                // Both must still be in the session. If not, only a sound says that nothing happens
                if (self != 0 && other != 0)
                {
                    // Take memory for it; without memory it is left out
                    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 360u);
                    if (memory != 0)
                    {
                        const uint32_t place = Load32(screen + 64);
                        const uint32_t user = Load32(event + 16);
                        const uint32_t window = Call(ctx, base, screen_get_window, screen);
                        const uint32_t message = Call(ctx, base, player_page_message_new, memory, menu::kPlayerSelect, user, window, place, self,
                            other);
                        if (message != 0)
                        {
                            Store32(message + 48, Load32(screen + 200));
                            Call(ctx, base, menu_message_post, message);
                        }
                    }
                }
                else
                    Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
            }
        }
        isUsed = 1;
    }
    return !True(isUsed) ? 0 : isUsed;
})

// Writes the text "<hopper-name/>": the name of the playlist that was played.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CC6E0, after_match_page_fill_hopper_name, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t gameListNumber = Call(ctx, base, session_get_game_list_number);
    // Without a playlist there is no name
    if ((gameListNumber & 0xFFFF) == 0xFFFF || !True(Call(ctx, base, session_find_game_list, gameListNumber, frame.Address(0))))
        return 0;
    // The playlist begins with its name. Letter by letter, with the 0 at the end. (A long name gets one letter more than fits)
    for (uint32_t i = 0; int32_t(i) <= int32_t(size); ++i)
    {
        const uint32_t letter = Load16(frame.Address(0) + i * 2);
        Store16(text + i * 2, letter);
        if (letter == 0)
            break;
    }
    return 1;
})

// Writes the text "<party-leader/>": the name of the first player who plays at this console, if no match goes on.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CC818, after_match_page_fill_party_leader, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    if (!True(isInSession))
        return 0;
    const uint32_t firstPlayerHere = Call(ctx, base, session_find_first_player_here);
    if (firstPlayerHere == kNone)
        return 0;
    // The name lies at +200 of what is known about a player
    const uint32_t player = Call(ctx, base, squad_player_get, firstPlayerHere);
    if (player != 0)
    {
        Call(ctx, base, ustrncpy, text, player + 200, size);
        return 1;
    }
    return 0;
})

// Makes the message that opens the page with a player: who looks, at whom, and that player's numbers.
//   In:  r3 message: the message {.., +60 who looks, +68 at whom, .., +80 the player's numbers, 272 bytes, .., +352 they are there, +353
//          1}
//        r4 screenName: which page
//        r5 controller: the user
//        r6 place: where on the screen
//        r7 above: the screen it is for
//        r8 self: who looks, 8 bytes
//        r9 other: at whom, 8 bytes
// (name unconfirmed)
H3_REPLACE_INT(824CC938, player_page_message_new, {
    constexpr uint32_t kOpenPlayerPageFunctions = 0x82054910;
    const uint32_t message = ctx.r3.u32, screenName = ctx.r4.u32, controller = ctx.r5.u32, place = ctx.r6.u32, above = ctx.r7.u32;
    const uint32_t self = ctx.r8.u32, other = ctx.r9.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, screen_request_construct, message, screenName, controller, place, above);
    Store32(message, kOpenPlayerPageFunctions);
    // Who looks
    CopyBytes(message + 60, self, 8);
    // At whom
    CopyBytes(message + 68, other, 8);
    const uint32_t numbers = message + 80;
    Call(ctx, base, memory_fill, numbers, 0u, 200u);
    Call(ctx, base, memory_fill, message + 280, 0u, 72u);
    Store32(message + 316, kNone);
    Store32(message + 312, kNone);
    Store8(message + 352, 0);
    Store8(message + 353, 1);
    // All that is known about that player: from the lobby, the match, the last match or the users of this console
    const uint32_t record = Call(ctx, base, player_find_record, other);
    Call(ctx, base, memory_fill, numbers, 0u, 272u);
    if (record != 0)
    {
        Call(ctx, base, memory_copy, numbers, record, 272u);
        Store8(message + 352, 1);
    }
    return message;
})

// Hands the page with a player what the message says.
//   In:  r3 message: the message {.., +60 who looks, +68 at whom, .., +80 the player's numbers, .., +352 they are there, +353 its
//          buttons are seen}
//        r4 screen: the page {.., +6792, +6800, +6808, .., +7080, +7081}
// (name unconfirmed)
H3_REPLACE_INT(824CCA30, player_page_message_fill_page, {
    const uint32_t message = ctx.r3.u32, screen = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    CopyBytes(screen + 6792, message + 60, 8);
    // Who looks (+6792), at whom (+6800), and the numbers (+6808)
    CopyBytes(screen + 6800, message + 68, 8);
    const uint32_t left = Call(ctx, base, memory_copy, screen + 6808, message + 80, 272u);
    Store8(screen + 7080, Load8(message + 352));
    Store8(screen + 7081, Load8(message + 353));
    return left;
})

// Makes the list with what can be done with a player.
//   In:  r3 list: the list {.., +268 controller, +272 who looks, .., +288 the player's numbers, .., +592 how many lines}
//        r4 controller: the user
//        r5 self: who looks, 8 bytes
// (name unconfirmed)
H3_REPLACE_INT(824CCAD8, player_action_list_new, {
    constexpr uint32_t kActionListFunctions = 0x820549E8;
    const uint32_t list = ctx.r3.u32, controller = ctx.r4.u32, self = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(list + 268, controller);
    Store32(list, kActionListFunctions);
    Store32(list + 4, 0);
    Store32(list + 264, 0);
    // Who looks. The rest is filled in later (player_action_list_set_player)
    CopyBytes(list + 272, self, 8);
    // Begin with everything 0
    Call(ctx, base, memory_fill, list + 288, 0u, 200u);
    Call(ctx, base, memory_fill, list + 488, 0u, 72u);
    Store32(list + 524, kNone);
    Store32(list + 520, kNone);
    Store32(list + 592, 0);
    return list;
})

// Hands the list the player whom it is about, and fills it.
//   In:  r3 list: the list {.., +280 the player, +288 the player's numbers}
//        r4 the player, 8 bytes
//        r5 numbers: the player's numbers, 272 bytes
// (name unconfirmed)
H3_REPLACE_INT(824CCB70, player_action_list_set_player, {
    const uint32_t list = ctx.r3.u32, player = ctx.r4.u32, numbers = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Nobody, or nothing known
    if (player == 0)
        return list;
    if (numbers == 0)
        return list;
    CopyBytes(list + 280, player, 8);
    Call(ctx, base, memory_copy, list + 288, numbers, 272u);
    return Call(ctx, base, player_actions_make, list);
})

// Gives the name of the text for a line of the list with what can be done with a player.
//   In:  r3 list: the list {.., +560 the lines, .., +592 how many}
//        r4 line: which line
//        r5 column: which column; only 668
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CD2C0, player_action_list_get_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 592)))
        return 0;
    // The lines have nothing but a name
    if (column != names::kName)
        return 0;
    Store32(nameAt, Load32(((line + 140) << 2) + list));
    return 1;
})

// How many kinds of medals the player has got.
//   In:  r3 list: the list {.., +500 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824CD358, medal_list_get_count, {
    const uint32_t list = ctx.r3.u32;
    return SignedShort(list + 500);
})

// Tells which columns the list of medals has: how often, picture, name and description.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824CD4B0, medal_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    // How often the medal was won, its picture, its name and what it is for
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kCount, names::kImage });
    // (The original counts in memory after each one)
    AddColumns(columns, countAt, { names::kMedalName, names::kMedalDescription });
    return ctx.r3.u32;
})

// Looks up a number of a medal: its picture, or how often the player has got it.
//   In:  r3 list: the list {.., +268 the medals, 4 bytes each {which one, how often}, .., +500 how many}
//        r4 line: which line
//        r5 column: "image" for the picture, "count" for how often
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CD518, medal_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // No such line
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= Short(list + 500))
        return 0;
    // A picture is one of a row: the number of the medal says which
    if (column != names::kImage)
    {
        if (column != names::kCount)
            return 0;
        Store32(numberAt, SignedShort((line << 2) + list + 270));
        return 1;
    }
    Store32(numberAt, SignedShort(((line + 67) << 2) + list));
    return 1;
})

// Gives the name of a text for a medal: its name or its description.
//   In:  r3 list: the list {.., +268 the medals, 4 bytes each {which one, how often}, .., +500 how many}
//        r4 line: which line
//        r5 column: "medal_name" or "medal_description"
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824CD580, medal_list_get_text_name, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, nameAt = ctx.r6.u32;
    // No such line
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= Short(list + 500))
        return 0;
    if (column != names::kMedalName)
    {
        if (column != names::kMedalDescription)
            return 0;
        const uint32_t medal = SignedShort(((line + 67) << 2) + list);
        if (int32_t(medal) < 0)
            return 0;
        // There are 58 medals, each with a name for its two texts
        if (int32_t(medal) >= 58)
            return 0;
        Store32(nameAt, Load32(kMedalDescriptions + (medal << 2)));
        return 1;
    }
    const uint32_t medalNow = SignedShort(((line + 67) << 2) + list);
    if (int32_t(medalNow) < 0)
        return 0;
    if (int32_t(medalNow) >= 58)
        return 0;
    Store32(nameAt, Load32(kMedalNames + (medalNow << 2)));
    return 1;
})

// Makes the twenty pieces of text that the page with a player's results fills in: each has a name in the texts, such as "<kills/>".
//   In:  r3 screen: the page
// (name unconfirmed)
H3_REPLACE_INT(824CD6B8, player_results_page_make_fill_ins, {
    constexpr uint32_t kTargetPlayerNameWord = 0x820546B0, kPlayerRankWord = 0x820546D8, kPlayerGradeWord = 0x820546F4, kXpValueWord = 0x82054710,
        kSkillValueWord = 0x82054724,
        kRankedValueWord = 0x82054740, kSocialValueWord = 0x8205475C, kCustomValueWord = 0x82054778, kKillsWord = 0x82054794,
            kDeathsWord = 0x820547A4,
        kKdRatioWord = 0x820547B4, kHeadshotsWord = 0x820547C8, kBestSpreeWord = 0x820547E0, kImplementNameWord = 0x820547F8,
            kImplementCountWord = 0x82054818, kMostKilledNameWord = 0x8205483C, kMostKilledCountWord = 0x82054860, kMostKilledByNameWord = 0x82054888,
            kMostKilledByCountWord = 0x820548B4, kRematchTimerWord = 0x820548E0,
        kFillPlayerName = 0x824D0010, kFillRank = 0x824D00A0, kFillGrade = 0x824D0138,
        kFillExperience = 0x824D01D8, kFillSkill = 0x824D0278, kFillRanked = 0x824D0310,
        kFillSocial = 0x824D03B0, kFillCustom = 0x824D0450, kFillKills = 0x824D04F0,
        kFillDeaths = 0x824D05C8, kFillKillSpread = 0x824D06A0, kFillImplementName = 0x824D07B0,
        kFillHeadshots = 0x824D08C8, kFillBestSpree = 0x824D09C8,
        kFillImplementKills = 0x824D0AA0, kFillMostKilledName = 0x824D0B90,
        kFillMostKilledCount = 0x824D0C68, kFillKilledMostByName = 0x824D0CE0,
        kFillKilledMostByCount = 0x824D0DB8, kFillRematchTimer = 0x824D0E30;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open, screen);
    // Each piece has 20 bytes: {functions, +4 its name in the texts, +8 0, +12 the page, +16 the function that writes it}.
    // Without memory the screen gets 0, and the text stays as it is
    AddFillIn(ctx, base, screen, kTargetPlayerNameWord, kFillPlayerName);
    // The rank, and the grade in it
    AddFillIn(ctx, base, screen, kPlayerRankWord, kFillRank);
    // The grade in the rank
    AddFillIn(ctx, base, screen, kPlayerGradeWord, kFillGrade);
    // The experience and the skill, which make the rank
    AddFillIn(ctx, base, screen, kXpValueWord, kFillExperience);
    // The skill in the playlist
    AddFillIn(ctx, base, screen, kSkillValueWord, kFillSkill);
    // How many matches: ranked ones, social ones, and with own rules
    AddFillIn(ctx, base, screen, kRankedValueWord, kFillRanked);
    // Social matches
    AddFillIn(ctx, base, screen, kSocialValueWord, kFillSocial);
    AddFillIn(ctx, base, screen, kCustomValueWord, kFillCustom);
    // The last match: kills, deaths, and the difference of both
    AddFillIn(ctx, base, screen, kKillsWord, kFillKills);
    AddFillIn(ctx, base, screen, kDeathsWord, kFillDeaths);
    AddFillIn(ctx, base, screen, kKdRatioWord, kFillKillSpread);
    // Hits into the head, and the most kills without dying
    AddFillIn(ctx, base, screen, kHeadshotsWord, kFillHeadshots);
    AddFillIn(ctx, base, screen, kBestSpreeWord, kFillBestSpree);
    // The weapon that has killed most, and how many
    AddFillIn(ctx, base, screen, kImplementNameWord, kFillImplementName);
    AddFillIn(ctx, base, screen, kImplementCountWord, kFillImplementKills);
    // Whom the player has killed most, and how often
    AddFillIn(ctx, base, screen, kMostKilledNameWord, kFillMostKilledName);
    AddFillIn(ctx, base, screen, kMostKilledCountWord, kFillMostKilledCount);
    // By whom the player was killed most, and how often
    AddFillIn(ctx, base, screen, kMostKilledByNameWord, kFillKilledMostByName);
    AddFillIn(ctx, base, screen, kMostKilledByCountWord, kFillKilledMostByCount);
    // How long until the next match
    AddFillIn(ctx, base, screen, kRematchTimerWord, kFillRematchTimer);
    return Call(ctx, base, player_results_page_fill, screen);
})

// Fills the page with a player's results: the weapon that has killed most, whom the player has killed most, and by whom the player was
// killed most.
//   In:  r3 screen: the page {.., +6800 the player, .., +7081 its buttons are seen, +7084 the weapon, +7088 whom and +7092 how often, +7096 by
//          whom and +7100 how often}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824CDD28, player_results_page_fill, {
    // The statistics of a match: +96 whether there were teams; players with 304 bytes from +1072 on {(byte) was there, .., +248 the team}, with
    // 1,048 bytes from +6000 on for their numbers, in them from +318 on 12 bytes for each kind of weapon; and from +22768 on 4 bytes for each
    // two players {how often killed, how often killed by}. All counts are kept doubled: the lowest bit says that a number was changed
    constexpr uint32_t kPlayersOfMatch = 16, kPlayers = 1072, kPlayerBytes = 304, kTeam = 248, kCounts = 6000, kCountBytes = 1048;
    constexpr uint32_t kWeapons = 318, kWeaponBytes = 12, kPairs = 22768;
    constexpr int32_t kKindsOfWeapons = 61;
    const uint32_t screen = ctx.r3.u32, playerAt = screen + 6800;
    GuestFrame frame(ctx, base, 80);
    const auto Text = [&](uint32_t name) { return Call(ctx, base, widget_find_child, screen, widgets::kText, name); };
    const auto Picture = [&](uint32_t name) { return Call(ctx, base, widget_find_child, screen, widgets::kPicture, name); };
    const auto Show = [&](uint32_t part, bool isVisible) {
        if (part != 0)
            Call(ctx, base, widget_set_visible, part, isVisible ? 1u : 0u);
    };

    // The weapon with the most kills
    const uint32_t weaponPicture = Picture(menu::kImplementImage);
    const uint32_t results = weaponPicture != 0 ? Call(ctx, base, match_statistics_get) : 0;
    const int32_t player = results != 0 ? int16_t(Call(ctx, base, results_find_player, results, playerAt)) : -1;
    if (player != -1)
    {
        int32_t best = -1, mostKills = 0;
        for (int32_t i = 0; i < kKindsOfWeapons; ++i)
        {
            const int32_t kills = Load16(results + kCounts + uint32_t(player) * kCountBytes + kWeapons + uint32_t(i) * kWeaponBytes) >> 1;
            if (kills > mostKills)
            {
                best = i;
                mostKills = kills;
            }
        }
        if (best != -1)
        {
            // Its picture is one of a row: +84 of the picture's tag tells how many sets it has, the first one has their number at +52
            const uint32_t tag = TagData(Load32(weaponPicture + 264));
            uint32_t count = 0;
            if (tag != 0)
                count = Signed16(Load32(tag + 84) != 0 ? Load32(Load32(tag + 88) + 52) : Load32(tag + 96));
            Store32(weaponPicture + 204, uint32_t(best) - Divide(uint32_t(best), count) * count);
            Store32(screen + 7084, uint32_t(best));
        }
        Show(weaponPicture, best != -1);
        const uint32_t title = Text(menu::kImplement), name = Text(menu::kImplementName);
        Show(title, best != -1);
        Show(name, best != -1);
    }
    // The list with what can be done begins with its first line
    if (const uint32_t actions = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kPlayerSelect); actions != 0)
        Call(ctx, base, list_go_to_data_line, screen, actions, 0u, 0u, 0u);
    Call(ctx, base, player_results_page_show_medal, screen, kNone);

    // Whom the player has killed most, and by whom the player was killed most
    struct Rival
    {
        uint32_t title, name, emblem, image, count;  // the parts of the page
        uint32_t numberInPair;                       // 0 or 2 (bytes)
        uint32_t keptAt;                             // in the page
    };
    uint32_t match = 0;
    int32_t own = -1;
    const auto ShowRival = [&](const Rival& parts) {
        const uint32_t title = Text(parts.title), name = Text(parts.name);
        // The statistics of the last match, if they are there. They are looked for once, before the first of the two
        if (parts.numberInPair == 0)
        {
            const bool isThere = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 && Load8(kStatisticsAreValid) != 0;
            match = isThere ? kMatchStatistics : 0;
            own = match != 0 ? int16_t(Call(ctx, base, results_find_player, match, playerAt)) : -1;
        }
        if (title == 0)
            return;
        const uint32_t emblem = Picture(parts.emblem);
        uint32_t rival = kNone;
        int32_t most = 0;
        // All others who were in the match. With teams only players of another team count
        for (uint32_t i = 0; own != -1 && i < kPlayersOfMatch; ++i)
        {
            const uint32_t other = match + kPlayers + i * kPlayerBytes, self = match + kPlayers + uint32_t(own) * kPlayerBytes;
            if (i == uint32_t(own) || Load8(other) == 0)
                continue;
            const int32_t kills = Load16(match + kPairs + (uint32_t(own) * kPlayersOfMatch + i) * 4 + parts.numberInPair) >> 1;
            if (kills > most && (Load8(match + 96) == 0 || Load32(other + kTeam) != Load32(self + kTeam)))
            {
                rival = i;
                most = kills;
            }
        }
        // If there is nobody, all parts about it are hidden
        const bool hasRival = rival != kNone;
        if (hasRival)
        {
            Store32(screen + parts.keptAt, rival);
            Store16(screen + parts.keptAt + 4, uint32_t(most));
        }
        const uint32_t image = Picture(parts.image), count = Text(parts.count);
        Show(image, hasRival);
        Show(emblem, hasRival);
        Show(name, hasRival);
        Show(title, hasRival);
        Call(ctx, base, widget_set_visible, count, hasRival ? 1u : 0u);
    };
    ShowRival({menu::kKilled, menu::kKilledMostName, menu::kKilledEmblem, menu::kKilledImage, menu::kKilledCount, 0, 7088});
    ShowRival({menu::kKilledBy, menu::kKilledMostByName, menu::kKilledByEmblem, menu::kKilledByImage, menu::kKilledByCount, 2, 7096});

    // When one only looks, the numbers of the player's record are hidden
    if (Load8(screen + 7081) == 0)
    {
        const uint32_t captions = Text(menu::kCaptionColumn), values = Text(menu::kValueColumn);
        Show(captions, false);
        Show(values, false);
    }
    return ctx.r3.u32;
})

// Makes the two lists of the page with a player: what can be done with the player, and the medals.
//   In:  r3 screen: the page {.., +404 its lists, .., +532 how many, .., +6792 who looks, +6800 at whom, +6808 that player's numbers,
//          .., +7080 they are there}
// (name unconfirmed)
H3_REPLACE_INT(824CE330, player_results_page_make_lists, {
    constexpr uint32_t kMedalListFunctions = 0x82054A58, kMedalListHasName = 0x82054A5C;
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_make_lists, screen);
    // What can be done with the player, if anything is known about that one
    if (Load8(screen + 7080) != 0)
    {
        const uint32_t memory = Call(ctx, base, menu_memory_allocate, 600u);
        if (memory != 0)
        {
            const uint32_t firstController = Call(ctx, base, widget_get_first_controller, screen);
            const uint32_t actionList = Call(ctx, base, player_action_list_new, memory, firstController, screen + 6792);
            if (actionList != 0)
            {
                // Is it the list for this name? Then it is one of the lists of the page (from +404 on), otherwise it is given back
                const uint32_t isNamed = CallMethod(ctx, base, actionList, 4, menu::kPlayerSelect);
                if (True(isNamed))
                {
                    Call(ctx, base, player_action_list_set_player, actionList, screen + 6800, screen + 6808);
                    Store32(((Load32(screen + 532) + 101) << 2) + screen, actionList);
                    Store32(screen + 532, Load32(screen + 532) + 1);
                }
                else
                {
                    CallMethod(ctx, base, actionList, 0, 0u);
                    Call(ctx, base, menu_memory_free, actionList);
                }
            }
        }
    }
    // The list with the medals.
    const uint32_t medalList = Call(ctx, base, menu_memory_allocate, 504u);
    uint32_t left = medalList;
    if (medalList == 0)
        return left;
    Store32(medalList, kMedalListFunctions);
    Store32(medalList + 4, 0);
    Store32(medalList + 264, 0);
    Store16(medalList + 500, 0);
    // The same question for the list with the medals
    const uint32_t isNamedToo = CallIndirect(ctx, base, Load32(kMedalListHasName), medalList, menu::kMedalsList);
    if (True(isNamedToo))
    {
        const uint32_t newMedalList = Call(ctx, base, medal_list_make, medalList, h3::native::Whole{Load64(screen + 6800)});
        Store32(((Load32(screen + 532) + 101) << 2) + screen, medalList);
        Store32(screen + 532, Load32(screen + 532) + 1);
        return newMedalList;
    }
    CallMethod(ctx, base, medalList, 0, 0u);
    return Call(ctx, base, menu_memory_free, medalList);
})

// Keeps the countdown to the next match up to date, on the page after a match: the seconds, the bar, and the ticking of the last ones.
//   In:  r3 screen: the page {.., +364 its sounds, .., +10952 the state, .., +11056 (byte) they stay together, which hides
//        the countdown, .., +11200 the seconds that were left the last time, .., +11216 the most seconds so far}; r4 the time now; r7 the
//        state {5 = waits for the next match, .., +80 (byte) there is a countdown, +84 how many seconds are left}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824CBFF0, after_match_page_update_countdown, {
    // The game's own names of these parts and texts: progress, timer, timer_next_match, timer_waiting; and of the number "warn"
    constexpr uint32_t kNumberForm = 0x82000C80;       // "%d"
    constexpr uint32_t kBarMilliseconds = 0x82058AF8;  // 999: how long the bar's animation is
    constexpr uint32_t kState = 10952, kStateSeconds = kState + 84, kLastSeconds = 11200, kMostSeconds = 11216, kWaitsForMatch = 5;
    const uint32_t screen = ctx.r3.u32, now = ctx.r4.u32, state = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2144);
    const uint32_t text = frame.Address(32);

    const uint32_t bar = Call(ctx, base, widget_find_child, screen, widgets::kGroup, menu::kProgress);
    const uint32_t isCounting = Load32(screen + kState) == kWaitsForMatch && Load8(state + 80) != 0 && Load8(screen + 11056) == 0 ? 1 : 0;
    const uint32_t seconds = isCounting != 0 ? Load32(state + 84) : 0;

    // The number, and the words beside it
    Store16(text, 0);
    Call(ctx, base, wide_text_print_1024, text, kNumberForm, int32_t(seconds - 1) > 0 ? seconds - 1 : 0u);
    Call(ctx, base, widget_give_to_child, screen, menu::kTimerNextMatch, isCounting != 0 ? menu::kTimerNextMatch : menu::kTimerWaiting);
    if (const uint32_t words = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTimerNextMatch); words != 0)
        Call(ctx, base, widget_set_visible, words, isCounting);
    if (const uint32_t timer = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTimer); timer != 0)
        CallMethod(ctx, base, timer, 140, text);
    if (const uint32_t timer = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTimer); timer != 0)
        Call(ctx, base, widget_set_visible, timer, isCounting);

    // The last seconds tick, and the very last one sounds different
    if (isCounting != 0 && seconds != Load32(screen + kLastSeconds))
    {
        const int32_t warn = int32_t(Call(ctx, base, screen_get_constant, screen, names::kWarn));
        if (int32_t(seconds) <= warn && int32_t(seconds) > 0)
            Call(ctx, base, menu_play_sound, seconds == 1 ? 16u : 15u, Load32(screen + 364));
    }

    // The bar is an animation that began as long ago as it needs to show the right share
    if (bar != 0 && Load32(screen + kState) == kWaitsForMatch && isCounting != 0)
    {
        int32_t left = int32_t(Load32(screen + kStateSeconds));
        int32_t most = std::max(left, int32_t(Load32(screen + kMostSeconds)));
        Store32(screen + kMostSeconds, uint32_t(most));
        if (most == 0)
        {
            left = 0;
            most = 1;
        }
        const double share = Single(Real(kOne) - Single(Single(double(left)) / Single(double(most))));
        const double begin = -Single(share * Real(kBarMilliseconds) - Single(double(now)));
        Call(ctx, base, widget_start_animation, bar, 30u, uint32_t(ppc::Fctidz(begin)), 1u);
        Call(ctx, base, widget_set_visible, bar, 1u);
    }
    else if (bar != 0)
        Call(ctx, base, widget_set_visible, bar, 0u);
    Store32(screen + kLastSeconds, seconds);
    return ctx.r3.u32;
})

// Writes how many players are in the group's session, for a text of the page after a match.
//   In:  r3 unused; r4 text: where to write it; r5 how many letters fit
//   Out: r3 = 1, or 0 if there is no session
// (name unconfirmed)
H3_REPLACE_INT(824CC880, after_match_page_fill_current_players, {
    constexpr uint32_t kNumberForm = 0x82000C80;  // "%d"
    const uint32_t text = ctx.r4.u32, letters = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t session = frame.Address(32);
    Store32(session, 0);
    if (!True(Call(ctx, base, squad_session_is_ready, session)))
        return 0;
    // (The original asks for the session a second time)
    Store32(session, 0);
    const bool isReady = True(Call(ctx, base, squad_session_is_ready, session));
    const uint32_t members = Load32(session) + 32;
    Call(ctx, base, wide_text_print, text, letters, kNumberForm, isReady && members != 0 ? Load32(members + 4520) : 0u);
    return 1;
})
