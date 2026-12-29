// Functions for the lobby before a game: the list of its players (the "roster") with their teams, emblems and ranks, the texts
// about what the lobby does, and the countdown.
//
// A menu's widgets and data have functions of their own, called by their place in a list. Of a widget: 20 which entry of the data it
// shows, 32 can it be used, 60 is it chosen, 140 its text. Of data: 20 how many entries, 44 and 48 a number or a text of an entry,
// by name, 116 all about an entry.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/string_names.h"
#include "types/variables_menus.h"

#include <cstdint>
#include <iterator>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(82278638, rules_get_most_teams_on_map);
H3_GAME_FUNCTION(8229AAB0, engine_get_general_text);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823B2110, session_is_closed);
H3_GAME_FUNCTION(823B2FC8, countdown_get_delaying_player);
H3_GAME_FUNCTION(8246B7D8, session_get_countdown_seconds);
H3_GAME_FUNCTION(8246B890, session_get_player_count);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(824797A8, match_statistics_get);
H3_GAME_FUNCTION(82479DE0, session_has_teams);
H3_GAME_FUNCTION(82479EE0, session_teams_can_be_changed);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486CA0, screen_get_constant);
H3_GAME_FUNCTION(82487148, lobby_find_start_line);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(824E1B00, menu_list_update);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2EB8, menu_list_get_entry);
H3_GAME_FUNCTION(824E34A0, widget_update_text_bounds);
H3_GAME_FUNCTION(824EF260, file_list_take_found);
H3_GAME_FUNCTION(824EF490, film_file_list_read_storage);
H3_GAME_FUNCTION(824F1560, lobby_screen_update_status);
H3_GAME_FUNCTION(824F1648, widget_set_profile_count);
H3_GAME_FUNCTION(824F1720, lobby_update_hints);
H3_GAME_FUNCTION(824F1A28, lobby_get_status_text);
H3_GAME_FUNCTION(824F2B50, lobby_player_take_team);
H3_GAME_FUNCTION(824F2BC8, session_get_rules_if_lobby);
H3_GAME_FUNCTION(824F2C30, session_get_map_id);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace names = h3::native::names;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;


    constexpr uint32_t kEntry = 20, kSetUsable = 32, kIsChosen = 60, kGetText = 124, kSetText = 140;            // functions of widgets
    constexpr uint32_t kGetNumber = 44, kGetOwnText = 48;                                                      // functions of data
    constexpr uint32_t kAppear = 30, kDisappear = 31;                                                          // animations

    // What the lines of the roster can be
    enum RowType : uint32_t { kPlayerRow = 0, kFoundRow = 1, kSearchingRow = 2, kPressToJoinRow = 3 };

    // A player's wish to change the team: 16 of them at +324 of the roster {(byte) there is one, +4 which team, +8 since when, +12 when
    // it was sent to the others}
    constexpr uint32_t kTeamChanges = 324, kTeamChangeSize = 16;

    // Copies a text of a screen's own into a space. One of the screen's functions gives the text's name
    uint32_t CopyOwnText(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t getName, uint32_t out, uint32_t room)
    {
        constexpr uint32_t kMost = 1024;
        GuestFrame frame(ctx, base, 2112);
        const uint32_t text = frame.Address(0);
        Store16(text, 0);
        const uint32_t name = CallMethod(ctx, base, screen, getName);
        if (!True(CallMethod(ctx, base, screen, kGetText, name, text)))
            return 0;
        Call(ctx, base, ustrncpy, out, text, room > kMost ? kMost : room);
        return 1;
    }
}

// Tells whether a list of data can be shown already, and how far it is.
//   In:  r3 the data {.., +8 how far: 0 to 2 it goes on, .., +12 (byte) there is something}; r4 where to put (byte) 1 while it goes on, or
//        0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824E7A10, data_list_is_ready, {
    const uint32_t data = ctx.r3.u32, workingAt = ctx.r4.u32, hasSomething = Load8(data + 12);
    GuestFrame frame(ctx, base, 16);
    if (workingAt != 0)
        Store8(workingAt, Load32(data + 8) <= 2 ? 1 : 0);
    return CallMethod(ctx, base, data, 20) != kNone ? hasSomething & 1 : 0;
})

// Gives the entry of the data that a line of a list shows.
//   In:  r3 the line's widget {.., +256 which line, from 0}
//   Out: r3 = the entry's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824E7B38, menu_line_get_entry, {
    const uint32_t line = Load32(ctx.r3.u32 + 256);
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, widget_find_own_list, ctx.r3.u32);
    return Call(ctx, base, menu_list_get_entry, list, line);
})

// Gives what a lobby's list knows about one of its players.
//   In:  r3 the list's data {.., +280 the entries, 360 bytes each: {.., +24 the player, 272 bytes, +296 (byte) it is one}, +6040 how
//        many}; r4 which entry; r5 where to put the player
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824E9388, roster_get_player, {
    const uint32_t data = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(data + 6040)))
        return 0;
    const uint32_t entry = data + 280 + which * 360;
    if (Load8(entry + 296) == 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_copy, out, entry + 24, 272u);
    return 1;
})

// Gives the name of one of the players in a lobby's list.
//   In:  r3 data: the list's data
//        r4 which: which entry
//        r5 out: where to put the name, 30 bytes
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824E93F0, roster_get_player_name, {
    const uint32_t data = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t player = frame.Address(0);
    // An empty player, which the list's data fills: {.., +32 the name, .., +232 and +236 two numbers}
    Call(ctx, base, memory_fill, player, 0u, 200u);
    Call(ctx, base, memory_fill, player + 200, 0u, 72u);
    Store32(player + 236, kNone);
    Store32(player + 232, kNone);
    if (!True(CallMethod(ctx, base, data, 116, which, player)))
        return 0;
    Call(ctx, base, memory_copy, out, player + 32, 30u);
    return 1;
})

// Reads a number about an entry of a lobby's list, by its name.
//   In:  r3 data: the list's data: {.., +280 the entries, 360 bytes each, .., +6040 how many}
//        r4 which: which entry
//        r5: the number's name
//        r6 out: where to put it
//   Out: r3 = 1, or 0 when there is no such entry or number
// (name unconfirmed)
H3_REPLACE_INT(824E9488, roster_get_number, {
    enum Name : uint32_t { kTeam = names::kTeam, kPlayerIndex = menu::kPlayerIndex, kControllerIndex = menu::kControllerIndex,
        kBaseColor = menu::kBaseColor, kVoiceOutput = menu::kVoiceOutput,
                           kPlayerRowType = menu::kPlayerRowType, kSkillLevel = menu::kSkillLevel, kExperience = menu::kExperience,
                               kPartyBarLength = menu::kPartyBarLength,
                           kSpecialStatus = menu::kSpecialStatus, kBungienetUser = menu::kBungienetUser };
    constexpr uint32_t kRanks = 14, kGrades = 4;
    const uint32_t data = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r6.u32;
    if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(data + 6040)))
        return 0;
    const uint32_t entry = data + 280 + which * 360;
    uint32_t number = 0;
    // The menu's files ask for the numbers by name
    switch (ctx.r5.u32)
    {
        case kPlayerRowType: number = Load32(entry); break;
        case kPlayerIndex: number = Load32(entry + 4); break;
        case kBaseColor: number = uint32_t(int32_t(int8_t(Load8(entry + 57)))); break;
        case kBungienetUser: number = Load32(entry + 108); break;
        case kTeam: number = Load32(entry + 256); break;
        case kSkillLevel: number = Load32(entry + 300); break;
        case kControllerIndex: number = Load32(entry + 332); break;
        case kVoiceOutput: number = Load32(entry + 336); break;
        case kPartyBarLength: number = Load32(entry + 340); break;
        case kSpecialStatus: number = Load32(entry + 348); break;
        case kExperience:
        {
            // A picture for the rank and the grade within it. Only if the rank is known, and there is one
            number = kNone;
            const uint32_t rank = Load32(entry + 272), grade = Load32(entry + 276);
            if (Load8(entry + 264) != 0 && rank < kRanks && grade < kGrades)
                number = Load32(kRankTable + (rank * kGrades + grade) * 4);
            break;
        }
        default: return 0;
    }
    // A number that isn't known is -1 here
    Store32(out, number);
    return 1;
})

// Updates the list of players in a lobby: which parts of each line are there, and what they show. A line is a player, a place for one who
// is searched for or was found, or "press A to join".
//   In:  r3 list: {.., +308 how many players, .., +320 (byte) look for teams, +321 (byte) there are teams, +322 (byte) teams can be changed,
//          +324 wishes to change the team}
//        r4 the time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824EA7B0, roster_update, {
    // Names of the parts of a line and of the numbers about it
    constexpr uint32_t kPressA = 280;
    constexpr uint32_t kSpace = 0x820587A8, kMost = 1024;                    // " "; the longest text
    constexpr uint32_t kLeftArrow = 0xE104, kRightArrow = 0xE105;            // letters that are pictures of buttons
    enum Voice : uint32_t { kConnected = 1, kTalking = 2, kMuted = 3, kElsewhere = 4 };
    const uint32_t list = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 4896);
    const uint32_t numberAt = frame.Address(0), arrow = frame.Address(80), text = frame.Address(128), part = frame.Address(2176);
    const uint32_t name = frame.Address(2688);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    uint32_t players = 0;
    if (Load8(list + 320) != 0)
    {
        Store8(list + 321, Call(ctx, base, session_has_teams));
        Store8(list + 322, Call(ctx, base, session_teams_can_be_changed));
    }
    // Nobody may change the team now: forget all wishes
    if (Load8(list + 322) == 0)
        for (uint32_t i = 0; i < 16; ++i)
            if (const uint32_t change = list + kTeamChanges + i * kTeamChangeSize; Load8(change) != 0)
            {
                Store8(change, 0);
                Store32(change + 8, 0);
                Store32(change + 12, 0);
            }

    uint32_t line = data != 0 ? Call(ctx, base, widget_find_child_by_type, list, widgets::kLine) : 0;
    for (; line != 0; line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        // The parts of a line. It is left alone when one is missing
        enum Part { kBasePart, kBaseHilitePart, kNamePart, kNameHilitePart, kRingPart, kPressText, kPressPicture, kLookingText, kLookingPart1,
                    kLookingPart2, kLookingPart3, kFoundText, kFoundPart, kPartyUpPart, kCheckPart, kEmblemPart, kEmblemHilitePart, kSkillPart,
                    kSkillHilitePart, kExperiencePart, kExperienceHilitePart, kRankTrayPart, kRankTrayHilitePart, kParts };
        static constexpr uint32_t kPartNames[kParts][2] = {
            { widgets::kPicture, menu::kBaseColor }, { widgets::kPicture, menu::kBaseColorHilite }, { widgets::kText, names::kName },
                { widgets::kText, menu::kNameHilite },
            { widgets::kPicture, menu::kRingOfLight }, { widgets::kText, kPressA }, { widgets::kPicture, kPressA },
                { widgets::kText, menu::kLookingForPlayer },
            { widgets::kPicture, menu::kLookingForPlayer }, { widgets::kPicture, menu::kLookingForPlayer2 },
                { widgets::kPicture, menu::kLookingForPlayer3 },
                { widgets::kText, menu::kPlayerFound },
            { widgets::kPicture, menu::kPlayerFound }, { widgets::kPicture, menu::kPartyUp }, { widgets::kPicture, menu::kCheck },
                { widgets::kPicture, menu::kPlayerEmblem },
            { widgets::kPicture, menu::kPlayerEmblemHilite }, { widgets::kPicture, menu::kSkillLevel },
                { widgets::kPicture, menu::kSkillLevelHilite },
                { widgets::kPicture, menu::kExperience },
            { widgets::kPicture, menu::kExperienceHilite }, { widgets::kPicture, menu::kRankTray }, { widgets::kPicture, menu::kRankTrayHilite } };
        uint32_t parts[kParts];
        bool isComplete = true;
        for (uint32_t i = 0; i < kParts; ++i)
        {
            parts[i] = Call(ctx, base, widget_find_child, line, kPartNames[i][0], kPartNames[i][1]);
            isComplete = isComplete && parts[i] != 0;
        }
        const uint32_t entry = CallMethod(ctx, base, line, kEntry);
        const auto Number = [&](uint32_t which, uint32_t usual) {
            Store32(numberAt, usual);
            isComplete = isComplete && True(CallMethod(ctx, base, data, kGetNumber, entry, which, numberAt));
            return Load32(numberAt);
        };
        const uint32_t player = Number(menu::kPlayerIndex, kNone), type = Number(menu::kPlayerRowType, 0),
            controller = Number(menu::kControllerIndex, kNone);
        const uint32_t voice = Number(menu::kVoiceOutput, 0), status = Number(menu::kSpecialStatus, 0), experience = Number(menu::kExperience, kNone);
        const uint32_t skill = Number(menu::kSkillLevel, kNone), bungienet = Number(menu::kBungienetUser, 0);
        if (!isComplete)
            continue;
        const uint32_t isPlayer = type == kPlayerRow ? 1 : 0, isFound = type == kFoundRow ? 1 : 0, isSearching = type == kSearchingRow ? 1 : 0;
        const uint32_t isPressToJoin = type == kPressToJoinRow ? 1 : 0, hasTeams = Load8(list + 321);
        const auto SetVisible = [&](Part which, uint32_t isVisible) { Call(ctx, base, widget_set_visible, parts[which], isVisible); };
        const auto ShowFrame = [&](Part which, uint32_t number) { Store32(parts[which] + 204, number); };
        // Count the real players
        players += isPlayer;

        for (uint32_t inside = Call(ctx, base, triple_value_get, line + 28); inside != 0; inside = Call(ctx, base, triple_value_get,
            inside + 40)) Call(ctx, base, widget_set_alternative_look, inside, status == 1 ? 1u : 0u);
        CallMethod(ctx, base, line, kSetUsable, isPlayer);
        // Each kind of line shows its own parts
        SetVisible(kPressPicture, isPressToJoin);
        SetVisible(kPressText, isPressToJoin);
        SetVisible(kLookingPart1, isSearching);
        SetVisible(kLookingPart2, isSearching);
        SetVisible(kLookingPart3, isSearching);
        SetVisible(kLookingText, isSearching);
        SetVisible(kFoundPart, isFound);
        SetVisible(kFoundText, isFound);
        SetVisible(kCheckPart, status >= 2 && status <= 4 ? 1 : 0);
        SetVisible(kPartyUpPart, status == 3 || status == 4 ? 1 : 0);

        // The bar behind the name looks different for people of bungie.net
        const uint32_t bar = (bungienet & 4) != 0 ? 3 : (bungienet & 2) != 0 ? 2 : bungienet & 1;
        ShowFrame(kBasePart, bar);
        ShowFrame(kBaseHilitePart, bar);
        SetVisible(kNamePart, isPlayer);
        SetVisible(kNameHilitePart, isPlayer);
        SetVisible(kEmblemPart, isPlayer);
        SetVisible(kEmblemHilitePart, isPlayer);
        // Skill and experience, each once for the usual look of the line and once for the chosen one
        const auto ShowIfKnown = [&](Part usual, Part hilite, uint32_t number) {
            SetVisible(usual, number != kNone ? 1 : 0);
            SetVisible(hilite, number != kNone ? 1 : 0);
            if (number == kNone)
                return;
            ShowFrame(usual, number);
            ShowFrame(hilite, number);
        };
        ShowIfKnown(kSkillPart, kSkillHilitePart, skill);
        ShowIfKnown(kExperiencePart, kExperienceHilitePart, experience);
        SetVisible(kRankTrayPart, isPlayer);
        SetVisible(kRankTrayHilitePart, isPlayer);
        if (status >= 2 && status <= 4)
            ShowFrame(kCheckPart, status - 2);

        // Does the player talk? If nothing is known of that: which controller it has at this console
        const uint32_t ring = voice == kTalking ? 5 : voice == kMuted ? 6 : controller != kNone ? controller : voice == kConnected ? 4 :
                              voice == kElsewhere ? 7 : kNone;
        SetVisible(kRingPart, ring != kNone ? 1 : 0);
        if (ring != kNone)
            ShowFrame(kRingPart, ring);

        // The name; or, while the player chooses another team, the team's name between two arrows
        const uint32_t change = list + kTeamChanges + player * kTeamChangeSize;
        if (hasTeams != 0 && player != kNone && Load8(change) != 0)
        {
            const auto Append = [&](uint32_t what) {
                Call(ctx, base, wide_text_append, text, what, kMost);
                Store16(text + kMost * 2 - 2, 0);
            };
            Store16(text, 0);
            Store16(part, 0);
            Store16(arrow, kLeftArrow);
            Store16(arrow + 2, 0);
            Store16(arrow + 8, kRightArrow);
            Store16(arrow + 10, 0);
            Append(arrow);
            Append(kSpace);
            Call(ctx, base, engine_get_general_text, Load32(change + 4), part);
            Append(part);
            Append(kSpace);
            Append(arrow + 8);
            CallMethod(ctx, base, parts[kNamePart], kSetText, text);
            CallMethod(ctx, base, parts[kNameHilitePart], kSetText, text);
            continue;
        }
        Store16(name, 0);
        if (True(CallMethod(ctx, base, data, kGetOwnText, entry, names::kPlayerName, name)))
        {
            CallMethod(ctx, base, parts[kNamePart], kSetText, name);
            CallMethod(ctx, base, parts[kNameHilitePart], kSetText, name);
        }
    }
    Store32(list + 308, players);
    return Call(ctx, base, menu_list_update, list, time);
})

// Shows the present data in the list of players in a lobby: the lines' colors, which are those of the teams or the players' own, and
// how long the bar is that joins the players of a party.
//   In:  r3 list: {.., +321 (byte) there are teams, +323 (byte) show who came together}
//        r4 the time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824EB2A8, roster_refresh, {
    const uint32_t list = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t numberAt = frame.Address(0);
    const uint32_t data = Call(ctx, base, list_widget_get_data, list);
    Call(ctx, base, widget_refresh_inside, list, time);
    Call(ctx, base, widget_update_text_bounds, list);
    uint32_t line = data != 0 ? Call(ctx, base, widget_find_child_by_type, list, widgets::kLine) : 0;
    for (; line != 0; line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        // The parts of the line, and the numbers about its player. If something is missing, the line stays as it is
        const uint32_t bar = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColor);
        const uint32_t barHilite = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kBaseColorHilite);
        const uint32_t partyBar = Call(ctx, base, widget_find_child, line, widgets::kPicture, menu::kPartyBarPlayer);
        const uint32_t name = Call(ctx, base, widget_find_child, line, widgets::kText, names::kName);
        const uint32_t serviceTag = Call(ctx, base, widget_find_child, line, widgets::kText, menu::kServiceTag);
        const uint32_t entry = CallMethod(ctx, base, line, kEntry);
        bool isComplete = bar != 0 && barHilite != 0 && partyBar != 0 && name != 0 && serviceTag != 0;
        const auto Number = [&](uint32_t which, uint32_t usual) {
            Store32(numberAt, usual);
            isComplete = isComplete && True(CallMethod(ctx, base, data, kGetNumber, entry, which, numberAt));
            return Load32(numberAt);
        };
        const uint32_t player = Number(menu::kPlayerIndex, kNone), type = Number(menu::kPlayerRowType, 0),
            partyLength = Number(menu::kPartyBarLength, 0);
        const uint32_t ownColor = Number(menu::kBaseColor, 0);
        if (!isComplete)
            continue;
        const uint32_t isPlayer = type == kPlayerRow ? 1 : 0, hasTeams = Load8(list + 321);
        // Only players have colors, and only parties have the bar beside them
        Call(ctx, base, widget_set_visible, bar, isPlayer);
        Call(ctx, base, widget_set_visible, barHilite, isPlayer);
        Call(ctx, base, widget_set_visible, partyBar, isPlayer != 0 && Load8(list + 323) != 0 && int32_t(partyLength) > 0 ? 1u : 0u);

        uint32_t color = ownColor;
        if (hasTeams != 0)
        {
            // The team that the player has just chosen, even if the others don't know it yet
            const uint32_t change = list + kTeamChanges + player * kTeamChangeSize;
            if (player != kNone && (Load8(change) != 0 || Load32(change + 12) >= time))
                color = Load32(change + 4);
            else
            {
                color = kNone;
                Store32(numberAt, kNone);
                const uint32_t present = CallMethod(ctx, base, line, kEntry);
                if (True(CallMethod(ctx, base, data, kGetNumber, present, names::kTeam, numberAt)))
                    color = Load32(numberAt);
            }
        }
        // The same color for everything in the line
        for (const uint32_t part : { bar, barHilite, partyBar, name, serviceTag })
            Call(ctx, base, widget_color_apply, part, color, hasTeams);
        // There is a picture for each length
        Store32(partyBar + 208, partyLength - 1);
    }
    return ctx.r3.u32;
})

// Goes on with a menu's list of files, in one of two ways: while the search still runs, or otherwise.
//   In:  r3 the list {.., +105372 how it is filled}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824EEC00, file_list_update, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 105372) == 1 ? Call(ctx, base, file_list_take_found, list) : Call(ctx, base, film_file_list_read_storage, list);
})

// Updates a lobby: how many players there are, which lines are seen, wishes to change the team, the help at the lower edge, and the
// countdown with its sounds.
//   In:  r3 screen: the lobby's screen: {.., +6792 the last second of the countdown, +6796 (byte) the screen is faded for it}
//        r4 the time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F0F90, lobby_screen_update, {
    // Names of the screen's parts and data
    constexpr uint32_t kNotLeader = 265, kWarn = 60;
    constexpr uint32_t kCanChangeTeams = 200, kBeginFade = 228, kEndFade = 232;  // functions of the screen
    constexpr uint32_t kUsualTeams = 8;
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const auto Find = [&](uint32_t kind, uint32_t name) { return Call(ctx, base, widget_find_child, screen, kind, name); };
    // Only while the group of players is in this lobby
    if (!True(Call(ctx, base, session_is_active)) || Call(ctx, base, session_get_menu_state) != 2)
        return Call(ctx, base, screen_update_and_check_user, screen, time);

    const uint32_t isLeader = Call(ctx, base, network_session_is_host), isRunning = Call(ctx, base, life_cycle_game_is_running);
    const uint32_t secondsLeft = Call(ctx, base, session_get_countdown_seconds);
    const uint32_t list = Find(widgets::kList, menu::kLobbyList), roster = Find(widgets::kList, menu::kRoster), mapImage = Find(widgets::kPicture,
        menu::kMapImage);
    const uint32_t map = Call(ctx, base, session_get_map_id);
    const bool isClosed = True(Call(ctx, base, session_is_closed)), isAlone = Call(ctx, base, session_get_player_count) == 1;
    // "1 player", "5 players", and the same for a closed group
    Call(ctx, base, widget_give_to_child, screen, menu::kPlayersInGame, isClosed
        ? (isAlone ? menu::kPlayersInGameSingularClosed : menu::kPlayersInGamePluralClosed) : isAlone ? menu::kPlayersInGameSingular
        : menu::kPlayersInGamePlural);

    // Only the leader can change something, until the countdown begins
    const uint32_t isUsable = True(isLeader) && !True(Call(ctx, base, life_cycle_game_is_running)) ? 1 : 0;
    if (const uint32_t part = Find(widgets::kList, menu::kLobbyList); part != 0)
        CallMethod(ctx, base, part, kSetUsable, isUsable);
    if (const uint32_t part = Find(widgets::kList, menu::kLobbyList); part != 0)
        Call(ctx, base, widget_set_visible, part, isLeader);
    if (const uint32_t part = Find(widgets::kText, kNotLeader); part != 0)
        Call(ctx, base, widget_set_visible, part, True(isLeader) ? 0u : 1u);
    Call(ctx, base, lobby_screen_update_status, screen);
    Call(ctx, base, widget_set_profile_count, screen, time);
    Call(ctx, base, lobby_update_hints, screen);
    // The picture of the level that was chosen
    if (mapImage != 0)
        Call(ctx, base, picture_widget_choose_file, mapImage, 0u, map, 0u);

    // For the others: the list of players is chosen, or during the countdown the other list
    if (list != 0 && roster != 0 && !True(isLeader))
    {
        const uint32_t chosen = True(isRunning) ? roster : list, wanted = True(isRunning) ? list : roster;
        if (True(CallMethod(ctx, base, chosen, kIsChosen)))
        {
            const uint32_t line = Call(ctx, base, menu_list_get_data_line, wanted);
            Call(ctx, base, list_go_to_data_line, screen, wanted, line, 1u, 1u);
        }
    }
    if (const uint32_t part = Find(widgets::kList, menu::kRoster); part != 0)
        CallMethod(ctx, base, part, kSetUsable, True(isRunning) ? 0u : 1u);

    // Wishes to change the team: they are sent a little later, when the player doesn't choose any further
    bool isChoosingTeam = false;
    if (roster != 0)
    {
        const uint32_t variant = Call(ctx, base, session_get_rules_if_lobby);
        if (True(CallMethod(ctx, base, screen, kCanChangeTeams)) && variant != 0 && map != kNone)
        {
            const uint32_t delay = Call(ctx, base, screen_get_constant, screen, menu::kTeamChangeDelay);
            const uint32_t lyingTime = Call(ctx, base, screen_get_constant, screen, menu::kTeamChangeLyingTime);
            int32_t teams = int32_t(Call(ctx, base, rules_get_most_teams_on_map, variant, map));
            const bool hasMode = Call(ctx, base, network_session_get_mode) == 2 || Call(ctx, base, network_session_get_mode) == 3;
            if (!hasMode || !True(Call(ctx, base, session_has_teams)))
                teams = 1;
            else if (teams == 0)
                teams = kUsualTeams;
            for (uint32_t i = 0; i < 16; ++i)
            {
                const uint32_t change = roster + kTeamChanges + i * kTeamChangeSize;
                if (Load8(change) == 0)
                    continue;
                const int32_t team = int32_t(Load32(change + 4));
                // Somebody wants another team. (The original compares +12 with the network's time here, but goes on in the same way)
                isChoosingTeam = true;
                if (team < 0 || team >= teams)
                {
                    // The game was changed meanwhile and has fewer teams
                    const int32_t atLeast = team > 0 ? team : 0;
                    Store8(change, 1);
                    Store32(change + 4, uint32_t(atLeast < teams - 1 ? atLeast : teams - 1));
                    Store32(change + 8, time);
                }
                if (time - Load32(change + 8) >= delay)
                    Call(ctx, base, lobby_player_take_team, i, roster, lyingTime + time);
                else if (True(isRunning))
                {
                    Store8(change, 0);
                    Store32(change + 8, 0);
                    Store32(change + 12, 0);
                }
            }
        }
    }
    const bool isOnline = True(Call(ctx, base, console_is_online));
    // The help at the lower edge: which buttons do something now
    Call(ctx, base, screen_change_shown_part, screen, 1u, isChoosingTeam
        ? (isOnline ? menu::kPregameLobbyOnlineTeamChange : menu::kPregameLobbyOfflineTeamChange) : isOnline ? menu::kPregameLobbyOnline
        : menu::kPregameLobbyOffline);

    if (True(isRunning))
    {
        if (secondsLeft != kNone && secondsLeft != 0 && secondsLeft != Load32(screen + 6792))
        {
            // Another second of the countdown is over. The last ones can be heard
            const int32_t left = int32_t(secondsLeft), fadeAt = int32_t(Call(ctx, base, screen_get_constant, screen, menu::kFade));
            if (left <= int32_t(Call(ctx, base, screen_get_constant, screen, kWarn)) + 1)
            {
                const uint32_t sound = (Call(ctx, base, network_session_get_mode) == 1 ? 15 : 13) + (left == 1 ? 1 : 0);
                Call(ctx, base, menu_play_sound, sound, Load32(screen + 364));
            }
            if (Load8(screen + 6796) != 0 && left > fadeAt)
            {
                CallMethod(ctx, base, screen, kEndFade);
                Store8(screen + 6796, 0);
            }
            else if (left == fadeAt)
            {
                CallMethod(ctx, base, screen, kBeginFade);
                Store8(screen + 6796, 1);
            }
            Store32(screen + 6792, secondsLeft);
        }
    }
    // The countdown was stopped: the screen comes back
    else if (Load8(screen + 6796) != 0)
    {
        CallMethod(ctx, base, screen, kEndFade);
        Store8(screen + 6796, 0);
        Store32(screen + 6792, 0);
    }
    return Call(ctx, base, screen_update_and_check_user, screen, time);
})

// Shows in a lobby what it does now, and whether the line "start game" is seen.
//   In:  r3 screen: the lobby's screen
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F1560, lobby_screen_update_status, {
    constexpr uint32_t kHasProblem = 7;
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t status = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kLobbyStatus);
    const uint32_t start = Call(ctx, base, lobby_find_start_line, screen);
    const bool hasProblem = Call(ctx, base, lobby_get_start_status, 0u, 0u) == kHasProblem;
    const uint32_t isLeader = Call(ctx, base, network_session_is_host);
    const uint32_t text = Call(ctx, base, lobby_get_status_text, isLeader);
    Call(ctx, base, widget_give_to_child, screen, menu::kLobbyStatus, text);
    // The text about a problem looks different
    if (status != 0)
        Call(ctx, base, widget_set_alternative_look, status, hasProblem ? 1u : 0u);
    // Only the leader can start, and only once
    if (start != 0)
    {
        const bool canStart = True(Call(ctx, base, network_session_is_host)) && !True(Call(ctx, base, life_cycle_game_is_running))
            && !hasProblem;
        CallMethod(ctx, base, start, kSetUsable, canStart ? 1u : 0u);
    }
    return ctx.r3.u32;
})

// Shows or hides the help texts of a lobby: about advanced options, changing teams, and the last game's statistics. They fade in and out.
//   In:  r3 screen: the lobby's screen: {.., +6797 to +6799 (bytes) whether each of them is shown}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F1720, lobby_update_hints, {
    constexpr uint32_t kCanChangeTeams = 200, kHasOptions = 204, kGetOptionsText = 220, kSetTextFrom = 144;  // functions
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t isLeader = Call(ctx, base, network_session_is_host);
    const bool isRunning = True(Call(ctx, base, life_cycle_game_is_running));
    const uint32_t optionsPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kAdvancedOptions);
    const uint32_t options = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kAdvancedOptions);
    const uint32_t teams = Call(ctx, base, widget_find_child, screen, widgets::kText, names::kChangeTeams);
    const uint32_t statistics = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kPostgameStats);

    // Fades a text in or out, but only if something has changed
    const auto Show = [&](uint32_t widget, bool isShown, uint32_t wasShownAt) {
        Call(ctx, base, widget_set_alternative_look, widget, isShown ? 0u : 1u);
        const bool wasShown = Load8(wasShownAt) != 0;
        if (isShown != wasShown)
            Call(ctx, base, widget_start_animation, widget, isShown ? kAppear : kDisappear, kNone, 0u);
    };
    // Nothing can be chosen while the countdown runs
    const bool hasOptions = !isRunning && True(CallMethod(ctx, base, screen, kHasOptions));
    if (options != 0)
    {
        const uint32_t text = CallMethod(ctx, base, screen, kGetOptionsText, isLeader);
        CallMethod(ctx, base, options, kSetTextFrom, screen, text);
        Show(options, hasOptions, screen + 6797);
    }
    if (optionsPicture != 0)
        Show(optionsPicture, hasOptions, screen + 6797);
    Store8(screen + 6797, hasOptions ? 1 : 0);
    if (teams != 0)
    {
        const bool canChange = !isRunning && True(CallMethod(ctx, base, screen, kCanChangeTeams));
        Show(teams, canChange, screen + 6798);
        Store8(screen + 6798, canChange ? 1 : 0);
    }
    // There are statistics only after a first game
    if (statistics != 0)
    {
        const bool hasStatistics = !isRunning && Call(ctx, base, match_statistics_get) != 0;
        Show(statistics, hasStatistics, screen + 6799);
        Store8(screen + 6799, hasStatistics ? 1 : 0);
    }
    return ctx.r3.u32;
})

// Chooses the text about what a lobby does now, such as "waiting for the leader" or "too many players". The names of the texts follow each
// other in the fifth set of the game's names: "status_none", "status_not_pregame" and so on (see start_status.h).
//   In:  r3 isLeader: 1 when this console leads the lobby (1 byte)
//   Out: r3 = the text's name
// (name unconfirmed)
H3_REPLACE_INT(824F1A28, lobby_get_status_text, {
    constexpr uint32_t kSet = 0x50000, kUnknown = 57, kUnknownProblem = 64;
    // For each problem its text
    static constexpr uint8_t kProblemTexts[] = {
        4, 17, 19, 21, 23, 25, 16, 18, 20, 22, 24, 5, 6, 69, 7, 8, 10, 11, 12, 13, 14,
        15, 47, 48, 49, 26, 27, 28, 66, 67, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
        41, 65, 42, 43, 44, 45, 46, 50, 51, 52, 53, 54, 55, 56, 68, 70, 71, 72, 73, 74, 75 };
    const bool isLeader = True(ctx.r3.u32);
    GuestFrame frame(ctx, base, 32);
    const uint32_t problemAt = frame.Address(0);
    // What does the lobby do? If there is a problem (7), it is in problemAt. Somebody may have stopped the countdown
    const uint32_t state = Call(ctx, base, lobby_get_start_status, problemAt, 0u), stopsCountdown = Call(ctx, base, countdown_get_delaying_player);
    switch (state)
    {
        case 0: return kSet;
        case 1: return kSet + 1;
        // Some texts are different for the leader and for those who only wait
        case 2: return kSet + (isLeader ? 58 : 60);
        case 3: return kSet + 2;
        case 4: return kSet + 3;
        case 5: return kSet + 59;
        case 6: return kSet + (stopsCountdown != kNone ? 63 : isLeader ? 61 : 62);
        case 7:
        {
            const uint32_t problem = Load32(problemAt);
            return kSet + (problem < std::size(kProblemTexts) ? kProblemTexts[problem] : kUnknownProblem);
        }
        default: return kSet + kUnknown;
    }
})

// Gives the text of a screen's title.
//   In:  r3 the screen; r4 where to put it; r5 how many letters fit
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824F2E00, lobby_get_title, { return CopyOwnText(ctx, base, ctx.r3.u32, 208, ctx.r4.u32, ctx.r5.u32); })

// Gives the text about who can join the lobby: only this console, the local network, friends, everybody...
//   In:  r4 out: where to put it
//        r5 room: how many letters fit
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824F2F20, lobby_get_network_mode_text, {
    // network_mode_xbox_live_advertise_anyone, .._friends, .._invite_only, network_mode_system_link_advertise, network_mode_offline
    static constexpr uint32_t kTexts[] = { menu::kNetworkModeXboxLiveAdvertiseAnyone, menu::kNetworkModeXboxLiveAdvertiseFriends,
        menu::kNetworkModeXboxLiveAdvertiseInviteOnly, menu::kNetworkModeSystemLinkAdvertise, menu::kNetworkModeOffline };
    constexpr uint32_t kMost = 1024;
    const uint32_t out = ctx.r4.u32, room = ctx.r5.u32;
    GuestFrame frame(ctx, base, 4128);
    const uint32_t found = frame.Address(0), text = frame.Address(2048);
    Store16(text, 0);
    Store16(found, 0);
    // If the text is missing, the answer is an empty one
    if (True(Call(ctx, base, string_id_get_text, kTexts[Call(ctx, base, session_kind_get)], found)))
        Call(ctx, base, wchar_string_copy_1024, text, found);
    Call(ctx, base, ustrncpy, out, text, room > kMost ? kMost : room);
    return 1;
})

// Gives the text of a screen's second title, such as what kind of game the lobby is for.
//   In:  r3 the screen; r4 where to put it; r5 how many letters fit
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(824F3088, lobby_get_second_title, { return CopyOwnText(ctx, base, ctx.r3.u32, 216, ctx.r4.u32, ctx.r5.u32); })
