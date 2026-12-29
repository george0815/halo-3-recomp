// Functions for the list with the maps for several players, for what a lobby writes and asks, and for the lists with kinds of games on
// the internet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/list_columns.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace questions = h3::native::questions;  // the game's own names of questions with an answer

H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(820895B0, user_interface_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B790, network_game_get_number);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8208DB10, pending_count_timed_out);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E5208, campaign_get_levels);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(82282CE8, user_begin_sign_in_check);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823B0A50, session_get_host_peer);
H3_GAME_FUNCTION(823B2FC8, countdown_get_delaying_player);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(8246B8E8, lobby_count_players_here);
H3_GAME_FUNCTION(8246BA10, session_find_first_player_here);
H3_GAME_FUNCTION(8246C928, squad_player_get);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82479EE0, session_teams_can_be_changed);
H3_GAME_FUNCTION(8247BD98, user_set_is_guest);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483310, question_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485190, screen_open);
H3_GAME_FUNCTION(82485560, screen_open_with_script);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486F08, screen_add_fill_in);
H3_GAME_FUNCTION(82491D68, listed_file_construct);
H3_GAME_FUNCTION(82494A08, match_lobby_collect_groups);
H3_GAME_FUNCTION(82494B00, session_get_choice_name);
H3_GAME_FUNCTION(82494CE0, session_get_choice_description);
H3_GAME_FUNCTION(82494F08, match_group_get_name_number);
H3_GAME_FUNCTION(82495068, match_lobby_collect_playlists);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(824D36C0, rule_page_message_new);
H3_GAME_FUNCTION(824F0098, mission_entry_construct);
H3_GAME_FUNCTION(824F0270, mission_entry_copy);
H3_GAME_FUNCTION(824F3C00, network_mode_list_add);
H3_GAME_FUNCTION(824F3EF0, start_choice_list_add);
H3_GAME_FUNCTION(8257CF28, playlist_find_description);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F528, game_wcscmp);  // wcscmp

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::menu_lists::AddColumns;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x82000A74;  // an empty text
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written: %d
    constexpr uint32_t kListedFileFunctions = 0x82056C64;  // the functions of a file in a list
    constexpr uint32_t kNoText = 0x820587A8;  // an empty text

    // The lists of this file: where their lines begin, how large a line is, and where their number stands
    struct ListShape { uint32_t first, size, count; };
    constexpr ListShape kMaps{272, 512, 33040};      // a line: {name, 48 letters, +96 the entry: {.., +400 campaign, +404 number, ..}}
    constexpr ListShape kGroups{268, 584, 7276};     // {number, picture, +8 name, 32 letters, +72 description}
    constexpr ListShape kPlaylists{272, 488, 15888}; // an entry, and behind it (+400) what is known about the list of games, 84 bytes
    constexpr ListShape kChoices{560, 408, 1784};    // {an entry, .., +400 group, +404 choice}; the names stand apart from them
    constexpr uint32_t kChoiceNames = 268, kChoiceNameSize = 96, kChoicesPage = 1788;

    // A line of a list, or 0 if there is no such line
    uint32_t LineAt(uint32_t list, uint32_t line, const ListShape& shape)
    {
        return int32_t(line) >= 0 && int32_t(line) < int32_t(Load32(list + shape.count)) ? list + shape.first + line * shape.size : 0;
    }

    // Behind the last line: the place for a new one
    uint32_t NewLine(uint32_t list, const ListShape& shape) { return list + shape.first + Load32(list + shape.count) * shape.size; }

    // The function of a list that gives a number: for a column that it doesn't have, -1 and the answer 0
    uint32_t GiveNumber(uint32_t numberAt, uint32_t line, bool isKnown, uint32_t at)
    {
        Store32(numberAt, line != 0 && isKnown ? Load32(line + at) : kNone);
        return line != 0 && isKnown;
    }

    // An entry for a file or another thing in a list: {its functions, .., +8 kind, +12, +16 where it is, +20 three bytes, +24 the rest, 376 bytes}.
    // This copies all but the functions
    constexpr uint32_t kGetTitle = 12, kGetDescription = 20;  // two of the functions
    constexpr uint32_t kEntryRest = 24, kEntryRestSize = 376;
    uint32_t CopyEntry(PPCContext& ctx, uint8_t* base, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 8; i < 20; i += 4)
            Store32(to + i, Load32(from + i));
        for (uint32_t i = 20; i < 23; ++i)
            Store8(to + i, Load8(from + i));
        return Call(ctx, base, memory_copy, to + kEntryRest, from + kEntryRest, kEntryRestSize);
    }

    // Reads one of the texts that all pages share, by its name. Unlike WriteSharedText it tells whether there is one
    bool ReadSharedText(PPCContext& ctx, uint8_t* base, uint32_t name, uint32_t textAt)
    {
        Store16(textAt, 0);
        const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get);
        const uint32_t texts = shared != 0 ? Load32(shared + 28) : kNone;
        return texts != kNone && True(Call(ctx, base, text_list_read, texts, name, textAt));
    }

    // Which entry of a mission or a map comes first: the smaller campaign, then the smaller number, then the name in the order of the letters.
    // Below 0 the first one, above 0 the second one
    uint32_t CompareEntries(PPCContext& ctx, uint8_t* base, uint32_t first, uint32_t second)
    {
        for (const uint32_t at : {12u, 400u, 404u})  // the kind of the entry comes before all of them
            if (Load32(first + at) != Load32(second + at))
                return int32_t(Load32(first + at)) < int32_t(Load32(second + at)) ? kNone : 1;
        const uint32_t secondName = CallMethod(ctx, base, second, kGetTitle), firstName = CallMethod(ctx, base, first, kGetTitle);
        return Call(ctx, base, game_wcscmp, firstName, secondName);
    }

    // Writes the name of one of the lobby's players {.., +200 the name, ..}; 0 if there is no such player
    uint32_t GivePlayerName(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t text, uint32_t size)
    {
        const uint32_t record = player != kNone ? Call(ctx, base, squad_player_get, player) : 0;
        if (record == 0)
            return 0;
        Call(ctx, base, ustrncpy, text, record + 200, size);
        return 1;
    }
}

// Gives the number at +33040 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824F0758, record_get_33040_f0758, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 33040);
})

// Gives the number at +7276 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824F3670, record_get_7276_f3670, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 7276);
})

// Gives the number at +15888 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824F3928, record_get_15888_f3928, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 15888);
})

// Gives the number at +1784 of a record.
//   In:  r3 the record
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(824F4190, record_get_1784_f4190, {
    const uint32_t record = ctx.r3.u32;
    return Load32(record + 1784);
})

// Fills the list with the missions of a campaign: those that the user has reached. Missions that are locked are only shown between others.
//   In:  r3 list: the list {.., +272 the missions, 512 bytes each: {name, .., +96 the entry}, .., +33040 how many}
//        r4 user: which user
//        r5 name: its name
//        r6 mapKind: which campaign
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F0498, ui_mission_list_build, {
    const uint32_t list = ctx.r3.u32, user = ctx.r4.u32, name = ctx.r5.u32, mapKind = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5744);
    constexpr uint32_t kMapEntryCompare = 0x824F0968, kMostLevels = 64, kNameLetters = 32, kBelongsInList = 4, kReached = 156;
    // {.., +2 (2 bytes) bits, +4 its number, +8 the name, .., +72 the description, ..}
    const uint32_t countAt = frame.Address(0), level = frame.Address(16), levels = frame.Address(880), entry = frame.Address(1136);
    const uint32_t lockedDescription = frame.Address(1552), lockedName = frame.Address(3600), missions = list + kMaps.count;
    Store32(list + 4, name);
    const uint32_t settings = user * 2512 + kUserSettingsKept;
    if (settings == 0)
        return 1;
    Store32(countAt, kMostLevels);
    Call(ctx, base, campaign_get_levels, mapKind, levels, countAt);
    const uint32_t levelCount = Load32(countAt);
    Store32(missions, 0);
    // Has the user reached a mission? One bit for each. The first one can always be played
    const auto IsReached = [&](int32_t mission) {
        return mission == 0 || (int16_t(mission) < 32 && (Load32(settings + kReached) & ShiftBit(uint32_t(mission) & 31)) != 0);
    };
    // Begin with the last mission: a locked one is only of interest if there is an open one behind it
    bool isAnyOpen = false;
    for (int32_t mission = int32_t(levelCount) - 1; mission >= 0; --mission)
    {
        if (!True(Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(levels + uint32_t(mission) * 4), level))
            || (Load16(level + 2) & kBelongsInList) == 0)
            continue;
        if (IsReached(mission))
        {
            // Its own name and description
            CopyText(NewLine(list, kMaps), level + 8, kNameLetters);
            const uint32_t place = NewLine(list, kMaps) + 96;
            Call(ctx, base, mission_entry_copy, place, Call(ctx, base, mission_entry_construct, entry, level + 8, level + 72, mapKind,
                Load32(level + 4), 0u));
            isAnyOpen = true;
        }
        else
        {
            // "Locked" stands there, without the name
            if (isAnyOpen)
                Store16(lockedDescription, 0);
            if (!isAnyOpen || !ReadSharedText(ctx, base, menu::kLevelLocked, lockedName)
                || !ReadSharedText(ctx, base, menu::kLevelLockedDescription, lockedDescription))
                continue;
            Call(ctx, base, ustrncpy, NewLine(list, kMaps), lockedName, 48u);
            const uint32_t place = NewLine(list, kMaps) + 96;
            Call(ctx, base, mission_entry_copy, place, Call(ctx, base, mission_entry_construct, entry, lockedName, lockedDescription, mapKind,
                Load32(level + 4), 1u));
        }
        Store32(missions, Load32(missions) + 1);
    }
    // Bring them into the order of the story
    Call(ctx, base, crt_sort, list + kMaps.first, Load32(missions), kMaps.size, kMapEntryCompare);
    return 1;
})

// Gives the number of a map.
//   In:  r3 list: the list {.., +272 the maps, 512 bytes each, .., +33040 how many}
//        r4 line: which line
//        r5 column: which column; only 0x10327
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F0768, map_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Only one column has numbers: the picture, which has the number of the map
    return GiveNumber(numberAt, LineAt(list, line, kMaps), column == menu::kImageIndex, 96 + 404);
})

// Gives the name or the description of a map.
//   In:  r3 list: the list {.., +272 the maps, 512 bytes each, .., +33040 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F07C0, map_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t map = LineAt(list, line, kMaps);
    if (map == 0 || (column != names::kTitle && column != names::kDescription))
        return 0;
    // The name stands in the line itself, the description comes from the entry behind it
    Call(ctx, base, wchar_string_copy_1024, textAt, column == names::kTitle ? map : CallMethod(ctx, base, map + 96, kGetDescription));
    return 1;
})

// Gives the name of the part that shows the picture of a map.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F0858, map_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kLevelImage);
    return 1;
})

// Gives the data of a map.
//   In:  r3 list: the list {.., +272 the maps, 512 bytes each, .., +33040 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F0880, map_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 33040)))
        return 0;
    return (line << 9) + list + 368;
})

// Compares two missions of a list to sort them: by campaign and number, then by name.
//   In:  r3 first: the one: {.., +12 kind, .., +400 campaign, +404 mission}
//        r4 second: the other
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one
// (name unconfirmed)
H3_REPLACE_INT(824F08B8, mission_entry_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return CompareEntries(ctx, base, first, second);
})

// Compares two lines of the list with missions or maps to sort them: by campaign and number, then by name.
//   In:  r3 first: the one: {.., +96 its entry: {.., +12 kind, .., +400 campaign, +404 number}}
//        r4 second: the other
//   Out: r3 = below 0 if the first one comes first, above 0 if the second one
// (name unconfirmed)
H3_REPLACE_INT(824F0968, map_entry_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return CompareEntries(ctx, base, first + 96, second + 96);
})

// Makes the pieces of text that all lobbies fill in: their title, what is played, who leads, how many are there, and so on.
//   In:  r3 screen: the lobby
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F0A18, lobby_make_fill_ins, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Words in the texts of a page, and the function that writes what stands there in the end
    struct FillIn { uint32_t word, giveText; };
    static constexpr FillIn kFillIns[] = {
        {0x820569E4, 0x824F2E90},  // <lobby-title: lobby_get_title_text
        {0x82056A00, 0x824F2E00},  // <lobby-header: lobby_get_title
        {0x82056A1C, 0x824F2F20},  // <lobby-network: lobby_get_network_mode_text
        {0x82056A3C, 0x824F3010},  // <lobby-party-leader: lobby_get_first_player_name
        {0x82056A64, 0x824F3088},  // <lobby-start-button-name: lobby_get_second_title
        {0x82056A98, 0x824F3118},  // <lobby-current-players: lobby_get_player_count_text
        {0x82056AC8, 0x824F3178},  // <lobby-max-players: lobby_get_player_limit_text
        {0x82056AF0, 0x824F31D8},  // <lobby-countdown-remaining: lobby_get_countdown_text
        {0x82050D14, 0x82484A18},  // <lobby-privacy: lobby_get_privacy_text
        {0x82056B28, 0x824F3250},  // <lobby-delaying-player: lobby_get_delaying_player_name
        {0x82056B58, 0x824F32B8},  // <lobby-film-max-players: lobby_get_film_player_limit
        {0x82056B88, 0x824F32F8},  // <lobby-film-party-leader-requirement: lobby_get_host_name
        {0x82056BD4, 0x824F3360},  // <lobby-forge-max-players: lobby_get_editor_player_limit
        {0x82056C08, 0x824F33A0},  // <lobby-coop-max-players: lobby_get_campaign_player_limit
        {0x82056C38, 0x824F33E0},  // <lobby-percent-loaded: menu_print_session_progress
    };
    Call(ctx, base, screen_open, screen);
    for (const FillIn& part : kFillIns)
        AddFillIn(ctx, base, screen, part.word, part.giveText);
    return ctx.r3.u32;
})

// Opens a lobby. After a match, the report about it opens over it.
//   In:  r3 screen: the lobby
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F0F00, lobby_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, screen_open_with_script, screen);
    if (Load8(kLobbyMustSearch) != 0)
    {
        // Without memory for the message the report doesn't open
        if (const uint32_t message = Call(ctx, base, menu_memory_allocate, 60u); message != 0)
        {
            Call(ctx, base, screen_request_construct, message, menu::kCarnageReport, 255u, 4u, Load32(screen + 64));
            Call(ctx, base, menu_message_post, message);
        }
        // Only once
        Store8(kLobbyMustSearch, 0);
    }
    return ctx.r3.u32;
})

// Remembers that the picture is dark.
// (name unconfirmed)
H3_REPLACE_INT(824F19F8, menus_set_fade_flag, {
    Store8(kMenuFadeIsOn, 1);
    return ctx.r3.u32;
})

// Remembers that the picture isn't dark any more.
// (name unconfirmed)
H3_REPLACE_INT(824F1A10, menus_clear_fade_flag, {
    Store8(kMenuFadeIsOn, 0);
    return ctx.r3.u32;
})

// The answer to a question that a lobby asked before leaving it.
//   In:  r4 answerHandle: the answer: {.., +16 controller, .., +24 0 = yes, 1 = the other choice, +28 which question}
//   Out: r3 = 1 if it was used
// (name unconfirmed)
H3_REPLACE_INT(824F2988, lobby_handle_leave_answer, {
    const uint32_t answerHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    enum Answer : uint32_t { kYes = 0, kOther = 1 };
    const uint32_t choice = Load32(answerHandle + menu_events::kInput), user = Load32(answerHandle + menu_events::kController);
    switch (Load32(answerHandle + 28))
    {
    case questions::kBackOutLobbyLocalPlayersWithProfile:
        // Several players at this console: all leave together
        if (choice == kYes)
            Call(ctx, base, network_request_leaving, 1u);
        return 1;
    case questions::kBackOutLobbyLocalPlayersNoProfile:
        // All leave together, or only the guest who pressed the button
        if (choice == kYes)
            Call(ctx, base, network_request_leaving, 1u);
        else if (choice == kOther)
            Call(ctx, base, user_set_is_guest, user * 2512 + kConsoleUsers, 0u);
        return 1;
    case questions::kBackOutLobbyRemotePlayers:
        // The players of the other consoles stay behind
        if (choice == kYes)
            Call(ctx, base, network_request_leaving, 0u);
        return 1;
    case questions::kNeedToSelectStorageDeviceToSave:
        if (choice == kYes)
            Call(ctx, base, user_begin_sign_in_check, user);
        return 1;
    default: return 0;
    }
})

// Asks before a lobby is left. If nobody else is there, it closes at once.
//   In:  r3 screen: the lobby
//        r4 controller: the user
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F2A70, lobby_ask_to_leave, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t question = questions::kBackOutLobbyRemotePlayers;
    if (int32_t(Call(ctx, base, lobby_count_players_here)) > 1)
        // Others play at this console. A guest can also go alone
        question = True(Call(ctx, base, user_is_signed_in, controller * 2512 + kConsoleUsers)) ? questions::kBackOutLobbyLocalPlayersWithProfile
                                                                                     : questions::kBackOutLobbyLocalPlayersNoProfile;
    else if (int32_t(Call(ctx, base, network_game_get_number)) <= 1)
    {
        // Nobody else in the whole lobby
        Call(ctx, base, network_request_leaving, 1u);
        return 1;
    }
    AskQuestion(ctx, base, screen, controller, question, true);
    return 1;
})

// Tells whether the teams can be changed now.
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(824F2C28, lobby_can_change_teams, {
    return Call(ctx, base, session_teams_can_be_changed);
})

// Opens the page with the rules of the chosen game.
//   In:  r3 screen: the lobby
//        r4 controller: the user
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F2CA0, lobby_open_rules_page, {
    const uint32_t screen = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The groups of rules of each kind of game. The kinds: capture the flag, slayer, oddball, king of the hill, sandbox, VIP, juggernaut,
    // territories, assault, infection
    constexpr uint32_t kGroupOfKind[] = {159, 160, 161, 162, 163, 168, 164, 165, 166, 167};
    // Not while the network makes everybody wait
    if (True(Call(ctx, base, pending_count_timed_out)))
        return ctx.r3.u32;
    const uint32_t rules = Call(ctx, base, active_session_get_rules), kind = rules != 0 ? Load32(rules) - 1 : kNone;
    if (kind >= std::size(kGroupOfKind))
        return ctx.r3.u32;
    const uint32_t rulesNow = Call(ctx, base, active_session_get_rules), memory = rulesNow != 0 ? Call(ctx, base, menu_memory_allocate, 1496u) : 0;
    if (memory == 0)
        return ctx.r3.u32;
    // The message has more arguments than registers: which group, no lit line, no way that led here, no pages below
    const uint32_t pageName = Load32(screen + 64), window = Call(ctx, base, screen_get_window, screen);
    Store32(frame.Address(4), kGroupOfKind[kind]);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(28), 0);
    const uint32_t page = Call(ctx, base, rule_page_message_new, memory, 0u, controller, window, pageName, rulesNow, rulesNow, kNone);
    if (page == 0)
        return ctx.r3.u32;
    Store32(page + 24, 1);
    return Call(ctx, base, menu_message_post, page);
})

// Writes the title of the lobby. Each kind of lobby has a function (+212) that tells which text that is.
//   In:  r3 screen: the lobby
//        r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F2E90, lobby_get_title_text, {
    const uint32_t screen = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    constexpr uint32_t kGetTitleName = 212, kGetText = 124;
    const uint32_t itsText = frame.Address(0), functions = Load32(screen);
    Store16(itsText, 0);
    const uint32_t textName = CallIndirect(ctx, base, Load32(functions + kGetTitleName), screen);
    if (!True(CallIndirect(ctx, base, Load32(functions + kGetText), screen, textName, itsText)))
        return 0;
    // At most 1024 letters fit in the place on the stack
    Call(ctx, base, ustrncpy, text, itsText, std::min(size, 1024u));
    return 1;
})

// Writes the name of the first player of this console.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3010, lobby_get_first_player_name, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a session there are no players
    if (!True(Call(ctx, base, session_is_active)))
        return 0;
    return GivePlayerName(ctx, base, Call(ctx, base, session_find_first_player_here), text, std::min(size, 32u));
})

// Writes the name of the player who has made the countdown before a match longer, for the lobby.
//   In:  r4 where to write; r5 how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3250, lobby_get_delaying_player_name, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a session there is no countdown
    if (!True(Call(ctx, base, session_is_active)))
        return 0;
    return GivePlayerName(ctx, base, Call(ctx, base, countdown_get_delaying_player), text, size);
})

// Writes how many players can take part in a film together at most, for the lobby.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F32B8, lobby_get_film_player_limit, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Load32(kMostPlayersForFilm));
    return 1;
})

// Writes the name of the player whose console runs the game.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F32F8, lobby_get_host_name, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Without a session there is no host
    if (!True(Call(ctx, base, session_is_active)))
        return 0;
    return GivePlayerName(ctx, base, Call(ctx, base, session_get_host_peer), text, size);
})

// Writes how many players can take part in the level editor together at most, for the lobby.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F3360, lobby_get_editor_player_limit, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Load32(kMostPlayersForEditor));
    return 1;
})

// Writes how many players can take part in the campaign together at most, for the lobby.
//   In:  r4 text: where to write
//        r5 size: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F33A0, lobby_get_campaign_player_limit, {
    const uint32_t text = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, wide_text_print, text, size, kNumberFormat, Load32(kMostPlayersForCampaign));
    return 1;
})

// Makes an empty entry for a list of games on the internet.
//   In:  r3 the entry, 484 bytes
// (name unconfirmed)
H3_REPLACE_INT(824F3520, game_list_entry_construct, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, listed_file_construct, entry, kNone, kEmptyText, kEmptyText, kNone, kNone);
    Store32(entry, kListedFileFunctions);
    SetToZero(entry + 400, 84);
    return entry;
})

// Fills the list with the groups of lists of games (such as "ranked" or "social") that can be chosen.
//   In:  r3 list: the list {.., +268 the entries, 584 bytes each: {group, picture, name, description}, .., +7276 how many}
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F35A0, list_group_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t groups = frame.Address(0), countAt = list + kGroups.count;
    Store32(list + 4, name);
    const int32_t groupCount = int32_t(Call(ctx, base, match_lobby_collect_groups, groups));
    Store32(countAt, 0);
    for (int32_t i = 0; i < groupCount; ++i)
    {
        // Only groups that have both texts
        const uint32_t group = Load32(groups + uint32_t(i) * 4);
        if (!True(Call(ctx, base, session_get_choice_name, group, NewLine(list, kGroups) + 8))
            || !True(Call(ctx, base, session_get_choice_description, group, NewLine(list, kGroups) + 72)))
            continue;
        Store32(NewLine(list, kGroups), group);
        const uint32_t picture = Call(ctx, base, match_group_get_name_number, group);
        Store32(NewLine(list, kGroups) + 4, picture);
        // One line more
        Store32(countAt, Load32(countAt) + 1);
    }
    return 1;
})

// Gives the name or the description of a group of games.
//   In:  r3 list: the list {.., +268 the entries, 584 bytes each, .., +7276 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3678, list_group_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t group = LineAt(list, line, kGroups);
    if (group == 0 || (column != names::kTitle && column != names::kDescription))
        return 0;
    // Both texts stand in the line
    Call(ctx, base, wchar_string_copy_1024, textAt, group + (column == names::kTitle ? 8 : 72));
    return 1;
})

// Gives the number or the picture of a group of games.
//   In:  r3 list: the list {.., +268 the entries, 584 bytes each, .., +7276 how many}
//        r4 line: which line
//        r5 column: which column: 254 the number, 0x10327 the picture
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F36E8, list_group_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Two columns have numbers: which group it is, and its picture
    return GiveNumber(numberAt, LineAt(list, line, kGroups), column == names::kCategory || column == menu::kImageIndex,
        column == names::kCategory ? 0 : 4);
})

// Gives the name of the part that shows the picture of a group of games.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3758, list_group_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kHopperCategoryImage);
    return 1;
})

// Fills the list with the lists of games of one group.
//   In:  r3 list: the list {.., +272 the entries, 488 bytes each, .., +15888 how many}
//        r4 name: its name
//        r5 group: which group, or -1 for none
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F3780, game_list_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, group = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1232);
    constexpr uint32_t kIsKnown = 80, kIsAllowed = 81, kGameListSize = 84;  // of a list of games; the second one is a guess
    // The first 84 bytes: what is known about a list of games {name, .., +64 (2 bytes) its number, .., +80, +81}
    const uint32_t gameList = frame.Address(0), numbers = frame.Address(96), entry = frame.Address(160), wide = frame.Address(656);
    const uint32_t countAt = list + kPlaylists.count;
    Store32(list + 4, name);
    Store32(countAt, 0);
    if (group == kNone)
        return 1;
    const int32_t listCount = int32_t(Call(ctx, base, match_lobby_collect_playlists, group, numbers));
    Store32(countAt, 0);
    for (int32_t i = 0; i < listCount; ++i)
    {
        if (!True(Call(ctx, base, session_find_game_list, Load16(numbers + uint32_t(i) * 2), gameList)) || Load8(gameList + kIsKnown) == 0)
            continue;
        // The description has one byte for each letter, the menus want two
        const uint32_t description = Call(ctx, base, playlist_find_description, Load16(gameList + 64));
        if (description != 0)
            Call(ctx, base, utf8_string_to_wide, description, wide, 256u);
        // Make the entry on the stack, and copy it into the list
        Call(ctx, base, listed_file_construct, entry, 4u, gameList, description != 0 ? wide : kNoText, kNone, kNone);
        Store32(entry, kListedFileFunctions);
        Call(ctx, base, memory_copy, entry + 400, gameList, kGameListSize);
        const uint32_t line = NewLine(list, kPlaylists);
        CopyEntry(ctx, base, line, entry);
        Call(ctx, base, memory_copy, line + 400, entry + 400, kGameListSize);
        // (its byte at +20: whether it can be chosen)
        Store8(NewLine(list, kPlaylists) + 20, Load8(gameList + kIsKnown) != 0 && Load8(gameList + kIsAllowed) != 0);
        Store32(countAt, Load32(countAt) + 1);
    }
    return 1;
})

// Tells which columns the list with the kinds of games has: name and description.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824F3930, game_list_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kTitle, names::kDescription });
    return ctx.r3.u32;
})

// Gives the number of the picture of a kind of game.
//   In:  r3 list: the list {.., +272 the entries, 488 bytes each, .., +15888 how many}
//        r4 line: which line
//        r5 column: which column; only 0x10327
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3968, game_list_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Only one column has numbers: the picture
    return GiveNumber(numberAt, LineAt(list, line, kPlaylists), column == menu::kImageIndex, 400 + 76);
})

// Gives the name or the description of a kind of game.
//   In:  r3 list: the list {.., +272 the entries, 488 bytes each, .., +15888 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F39B8, game_list_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 528);
    const uint32_t entry = LineAt(list, line, kPlaylists), wide = frame.Address(0);
    if (entry == 0 || (column != names::kTitle && column != names::kDescription))
        return 0;
    // The name comes from the entry
    if (column == names::kTitle)
    {
        Call(ctx, base, wchar_string_copy_1024, textAt, CallMethod(ctx, base, entry, kGetTitle));
        return 1;
    }
    // The description comes from the texts of all lists of games, by the number of this one. One byte for each letter becomes two
    const uint32_t description = Call(ctx, base, playlist_find_description, Load16(entry + 400 + 64));
    if (description != 0)
        Call(ctx, base, utf8_string_to_wide, description, wide, 256u);
    Call(ctx, base, wchar_string_copy_1024, textAt, description != 0 ? wide : kNoText);
    return 1;
})

// Gives the name of the part that shows the picture of a kind of game.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3A88, game_list_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kHopperImage);
    return 1;
})

// Gives the data of a kind of game.
//   In:  r3 list: the list {.., +272 the entries, 488 bytes each, .., +15888 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F3AB0, game_list_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) < 0)
        return 0;
    if (int32_t(line) >= int32_t(Load32(list + 15888)))
        return 0;
    return line * 488 + list + 272;
})

// Makes three empty entries for the list with who can join.
//   In:  r3 the entries, 408 bytes each
// (name unconfirmed)
H3_REPLACE_INT(824F3AE0, network_mode_entries_construct, {
    const uint32_t entries = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEntries = 3, kNoGroup = 2, kNoChoice = 5;  // one behind the last real numbers
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = entries + i * kChoices.size;
        Call(ctx, base, listed_file_construct, entry, kNone, kEmptyText, kEmptyText, kNone, kNone);
        // What only this kind of entry has
        Store32(entry + 400, kNoGroup);
        Store32(entry, kListedFileFunctions);
        Store32(entry + 404, kNoChoice);
    }
    return entries;
})

// Fills the list with the three choices for the network.
//   In:  r3 the list
//        r4 name: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F3B60, network_mode_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(list + 4, name);
    // Each with its name and its description: over the internet, over cables, and alone
    Call(ctx, base, network_mode_list_add, list, menu::kNetworkModeXboxLivePrivate, menu::kNetworkModeXboxLivePrivateDescription, 0u, 5u, 1u);
    Call(ctx, base, network_mode_list_add, list, menu::kNetworkModeSystemLink, menu::kNetworkModeSystemLinkDescription, 1u, 5u, 1u);
    Call(ctx, base, network_mode_list_add, list, menu::kNetworkModeOffline, menu::kNetworkModeOfflineDescription, 2u, 5u, 0u);
    return 1;
})

// Gives the number of a choice for the network.
//   In:  r3 list: the list {.., +560 the entries, 408 bytes each, .., +1784 how many}
//        r4 line: which line
//        r5 column: which column: 254 or 0x10327
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3D58, network_mode_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Two columns have numbers, and both give the group
    return GiveNumber(numberAt, LineAt(list, line, kChoices), column == names::kCategory || column == menu::kImageIndex, 400);
})

// Gives the data of a choice for the network.
//   In:  r3 list: the list {.., +560 the entries, 408 bytes each, .., +1784 how many}
//        r4 line: which line
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F3DB0, network_mode_list_get_entry, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32;
    if (int32_t(line) >= 0 && int32_t(line) < int32_t(Load32(list + 1784)))
        return line * 408 + list + 560;
    return 0;
})

// Gives the name of the part that shows the picture of a choice for the network.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F3DE0, network_mode_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kNetworkMode);
    return 1;
})

// Fills a list with the choices of its group.
//   In:  r3 the list
//        r4 name: its name
//        r5 group: which group: 0 has three choices, 1 has two
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F3E08, start_choice_list_begin, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, group = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    enum Group : uint32_t { kXboxLive = 0, kSystemLink = 1 };
    enum Choice : uint32_t { kAnyone, kFriends, kInviteOnly, kLocalNetwork, kSearchLocalNetwork };
    Store32(list + 4, name);
    const auto Add = [&](uint32_t choiceName, uint32_t description, Choice choice) {
        Call(ctx, base, start_choice_list_add, list, choiceName, description, group, choice);
    };
    if (group == kXboxLive)
    {
        // Who may join over the internet. A test version doesn't have the friends
        Add(menu::kNetworkModeXboxLiveAdvertiseAnyone, menu::kNetworkModeXboxLiveAdvertiseAnyoneDescription, kAnyone);
        if (!True(Call(ctx, base, test_version_lacks_campaign)))
            Add(menu::kNetworkModeXboxLiveAdvertiseFriends, menu::kNetworkModeXboxLiveAdvertiseFriendsDescription, kFriends);
        Add(menu::kNetworkModeXboxLiveAdvertiseInviteOnly, menu::kNetworkModeXboxLiveAdvertiseInviteOnlyDescription, kInviteOnly);
    }
    else if (group == kSystemLink)
    {
        // In the local network: open a lobby there, or look for one
        Add(menu::kNetworkModeSystemLinkAdvertise, menu::kNetworkModeSystemLinkAdvertiseDescription, kLocalNetwork);
        Add(menu::kNetworkModeSystemLinkBrowse, menu::kNetworkModeSystemLinkBrowseDescription, kSearchLocalNetwork);
    }
    return 1;
})

// Adds a choice to the list, with its name and description. There is room for three.
//   In:  r3 list: the list {.., +268 the names, 96 bytes each, .., +560 the entries, 408 bytes each, .., +1784 how many, +1788 the
//        screen}
//        r4 nameId: the name of its name
//        r5 descriptionId: the name of its description
//        r6 group: its group
//        r7 choice: its number
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824F3EF0, start_choice_list_add, {
    const uint32_t list = ctx.r3.u32, nameId = ctx.r4.u32, descriptionId = ctx.r5.u32, group = ctx.r6.u32, choice = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4560);
    constexpr uint32_t kMost = 3, kGetText = 124, kNameLetters = 48;
    const uint32_t entry = frame.Address(0), title = frame.Address(416), description = frame.Address(2464), count = Load32(list + kChoices.count);
    Store16(title, 0);
    Store16(description, 0);
    if (count >= kMost)
        return list;
    // The two texts come from the page. Without them there is no line
    if (!True(CallMethod(ctx, base, Load32(list + kChoicesPage), kGetText, nameId, title))
        || !True(CallMethod(ctx, base, Load32(list + kChoicesPage), kGetText, descriptionId, description)))
        return ctx.r3.u32;
    Call(ctx, base, ustrncpy, list + kChoiceNames + Load32(list + kChoices.count) * kChoiceNameSize, title, kNameLetters);
    const uint32_t line = NewLine(list, kChoices);
    Store32(list + kChoices.count, Load32(list + kChoices.count) + 1);
    // Make the entry on the stack, and copy it into the list
    Call(ctx, base, listed_file_construct, entry, 7u, title, description, kNone, kNone);
    Store32(entry + 400, group);
    Store32(entry + 404, choice);
    const uint32_t result = CopyEntry(ctx, base, line, entry);
    // And what only this kind of entry has
    Store32(line + 400, Load32(entry + 400));
    Store32(line + 404, Load32(entry + 404));
    return result;
})

// Tells which columns the list with choices has: number, name and description.
//   In:  r4 columns: where to write them
//        r5 countAt: where to write how many
// (name unconfirmed)
H3_REPLACE_INT(824F4038, start_choice_list_get_columns, {
    const uint32_t columns = ctx.r4.u32, countAt = ctx.r5.u32;
    Store32(countAt, 0);
    AddColumns(columns, countAt, { names::kCategory, names::kTitle, names::kDescription });
    return ctx.r3.u32;
})

// Gives the group of a choice.
//   In:  r3 list: the list {.., +560 the entries, 408 bytes each, .., +1784 how many}
//        r4 line: which line
//        r5 column: which column; only names::kCategory
//        r6 numberAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F4088, start_choice_list_get_number, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, numberAt = ctx.r6.u32;
    // Only one column has numbers: the group
    return GiveNumber(numberAt, LineAt(list, line, kChoices), column == names::kCategory, 400);
})

// Gives the name or the description of a choice.
//   In:  r3 list: the list {.., +268 the names, 96 bytes each, .., +560 the entries, 408 bytes each, .., +1784 how many}
//        r4 line: which line
//        r5 column: which column: names::kTitle or names::kDescription
//        r6 textAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F40D0, start_choice_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, column = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = LineAt(list, line, kChoices);
    if (entry == 0 || (column != names::kTitle && column != names::kDescription))
        return 0;
    // The names stand apart from the entries, the descriptions come from them
    Call(ctx, base, wchar_string_copy_1024, textAt,
        column == names::kTitle ? list + kChoiceNames + line * kChoiceNameSize : CallMethod(ctx, base, entry, kGetDescription));
    return 1;
})

// Gives the name of the part that shows the picture of a choice.
//   In:  r5 column: which column; only 0x10326
//        r6 nameAt: where to put it
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824F4168, start_choice_list_get_picture_name, {
    const uint32_t column = ctx.r5.u32, nameAt = ctx.r6.u32;
    if (column != menu::kImageName)
        return 0;
    Store32(nameAt, menu::kAdvertisementModeImage);
    return 1;
})

// Gives the tag that describes the menus for changing the rules of a game.
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824F4198, rules_menu_get_definition, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t globals = Call(ctx, base, user_interface_globals_get);
    if (globals == 0)
        return 0;
    const uint32_t rulesMenuTag = Load32(globals + 28);
    if (rulesMenuTag != kNone)
        return TagData(rulesMenuTag);
    return 0;
})
