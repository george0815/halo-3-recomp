// Functions for menus: pictures from the internet, the page after a match, the difficulty and the skulls, the lobbies, and the window
// for choosing maps, rules and films.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "interface/widget_kinds.h"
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

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(82092850, controllers_are_any_active);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219C310, saved_game_read_header);
H3_GAME_FUNCTION(8219F2F0, session_start_data_clear_second);
H3_GAME_FUNCTION(8219F8A0, shared_state_set_next_game);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821EBEE8, data_unpack);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823B19E8, lobby_set_difficulty);
H3_GAME_FUNCTION(823B1B00, lobby_set_gold_skulls);
H3_GAME_FUNCTION(823B1BD8, lobby_set_silver_skulls);
H3_GAME_FUNCTION(823B1CB0, lobby_set_scoring);
H3_GAME_FUNCTION(823B1D88, lobby_set_beginning);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C3E78, text_reader_get_text);
H3_GAME_FUNCTION(8246BD20, session_find_local_player);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246CD08, lobby_choose_map);
H3_GAME_FUNCTION(8246F570, custom_music_show_message_once);
H3_GAME_FUNCTION(824790C8, lobby_open_of_kind);
H3_GAME_FUNCTION(824795F8, session_kind_get);
H3_GAME_FUNCTION(8247CD78, user_settings_set_difficulty);
H3_GAME_FUNCTION(8247D080, user_settings_is_insertion_point_open);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483428, wait_window_request_construct);
H3_GAME_FUNCTION(82484158, rank_get_full_text);
H3_GAME_FUNCTION(82484240, number_get_text_with_words);
H3_GAME_FUNCTION(824845F0, time_get_date_text);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82485758, screen_change_shown_part);
H3_GAME_FUNCTION(82485FB0, screen_update_and_check_user);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82486A48, screen_set_text_of_part);
H3_GAME_FUNCTION(82486A98, screen_show_help_from_list);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(82492460, picture_widget_load_from_memory);
H3_GAME_FUNCTION(824927D8, picture_widget_choose_file);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495168, match_lobby_get_choice_number);
H3_GAME_FUNCTION(82495220, session_find_game_list);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(824A1F10, lobby_choose_thing);
H3_GAME_FUNCTION(824A2C08, lobby_keep_kind_settings);
H3_GAME_FUNCTION(824ADA98, file_name_clean);
H3_GAME_FUNCTION(824C08D0, online_picture_page_show);
H3_GAME_FUNCTION(824C5A18, matchmaking_lobby_update_limits);
H3_GAME_FUNCTION(824C5B68, matchmaking_lobby_update_picture);
H3_GAME_FUNCTION(824C6080, matchmaking_lobby_get_limits);
H3_GAME_FUNCTION(824C8320, chooser_update_chosen);
H3_GAME_FUNCTION(824C8798, chooser_continue_work);
H3_GAME_FUNCTION(824C8CF8, chooser_show_picture);
H3_GAME_FUNCTION(824C93D0, chooser_show_group);
H3_GAME_FUNCTION(824CA320, chooser_get_lit_group);
H3_GAME_FUNCTION(824CA8D0, chooser_begin_change);
H3_GAME_FUNCTION(824CAAE8, chooser_say_problem);
H3_GAME_FUNCTION(824CAB80, chooser_end_waiting);
H3_GAME_FUNCTION(824CAC38, chooser_refresh_group);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2AF8, list_widget_choose);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2EB8, menu_list_get_entry);
H3_GAME_FUNCTION(824F0F00, lobby_open);
H3_GAME_FUNCTION(824F0F90, lobby_screen_update);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);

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
    using objects::ShiftBit;
    using objects::Single;

    // Places in the game's memory
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kFileRequestFunctions = 0x82044674;  // the functions of the request for a file
    constexpr uint32_t kPictureAskPath = 0x820449E8;  // how the path of the question is written
    constexpr uint32_t kPictureWord = 0x82044CEC;  // the word in the answer behind which the picture's path stands
    constexpr uint32_t kAdvertFile = 0x820452B4;  // the name of the file with the lobby's picture
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kNameFormat = 0x820512F4;  // how a name is written behind a word
    constexpr uint32_t kResumeUser = 0x828975A0;  // whose game
    constexpr uint32_t kFinishedMissions = 0x83140230;  // the missions that each user has finished: a byte for each, with a bit for each difficulty
    constexpr uint32_t kLastPlayedAlone = 0x83140270;  // when each user played the campaign last
    constexpr uint32_t kLastPlayedTogether = 0x83140278;  // the same with others

    // Places of functions in the lists of functions that the parts of menus, their data and their pages have
    constexpr uint32_t kGetLineNumber = 20, kGetLineCount = 20, kSetCanBeChosen = 32, kGetArea = 36, kGetValue = 52, kGetEntry = 68, kSetText = 140,
        kClose = 192;
    constexpr uint32_t kListOnScreen = 5;  // the kind of a part that is a line of a list
    constexpr uint32_t kUserSize = 2512;

    // A file from the internet: is it still on its way, or has it come?
    enum FileState : uint32_t { kIsOnItsWay = 1, kHasCome = 2 };

    // Asks for a file. place: {its path, 256 letters, +256 what kind of request, +260 not 0: this console may have it already, +264 how long to wait
    // at most, +268 1 = there is a path}. The original puts it together in draft first, and copies it then
    uint32_t AskForFile(PPCContext& ctx, uint8_t* base, uint32_t request, uint32_t place, uint32_t draft, uint32_t path)
    {
        constexpr uint32_t kLetters = 256, kPlaceSize = 272, kLongest = 600;
        Call(ctx, base, csstrncpy, draft, path, kLetters);
        Store8(draft + kLetters - 1, 0);
        Store32(draft + 256, 0);
        Store32(draft + 260, 0);
        Store32(draft + 264, kLongest);
        Store32(draft + 268, 0);
        Call(ctx, base, memory_copy, place, draft, kPlaceSize);
        Store32(place + 268, 1);
        Store32(place + 256, 2);
        return Call(ctx, base, wanted_file_set, request, place);
    }

    // The player whom a page shows: the one at the controller to which the page listens. 0 if there is none, or if it listens to all four
    uint32_t FindShownPlayer(PPCContext& ctx, uint8_t* base, uint32_t page)
    {
        constexpr uint32_t kAllControllers = 255;
        const uint32_t controller = Call(ctx, base, widget_get_controller, page);
        if (controller == kNone || controller == kAllControllers)
            return 0;
        const uint32_t player = Call(ctx, base, session_find_local_player, controller);
        return player != kNone ? Call(ctx, base, network_session_get_player, player) : 0;
    }

    // Shows a player's name and their service tag, with a word in front that depends on how they look. word: room for 256 letters on the stack.
    // player: {.., +36 (byte) 1 = looks like an Elite, .., +54 the service tag, .., +200 the name, ..}
    void ShowNameAndTag(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t player, uint32_t word, uint32_t line)
    {
        if (const uint32_t namePart = Call(ctx, base, widget_find_child, page, widgets::kText, names::kPlayerName); namePart != 0)
            CallMethod(ctx, base, namePart, kSetText, player + 200);
        const uint32_t wordName = Load8(player + 36) == 1 ? names::kDervish : names::kMasterchief;
        Store16(word, 0);
        // The words are in the texts that all menus share
        const uint32_t shared = Call(ctx, base, user_interface_shared_globals_get), texts = shared != 0 ? Load32(shared + 28) : kNone;
        if (texts == kNone || !True(Call(ctx, base, text_list_read, texts, wordName, word)))
            return;
        Store16(line, 0);
        Call(ctx, base, wide_text_print_256, line, kNameFormat, word, player + 54);
        Call(ctx, base, screen_set_text_of_part, page, menu::kServiceTag, line);
    }

    // The window for choosing a mission, a map, rules, a film and so on
    namespace chooser
    {
        enum Kind : uint32_t { kLevel = 0, kDifficulty = 1, kMap = 2, kGame = 3, kHopper = 4, kFilm = 5, kNetworkMode = 7 };
        constexpr uint32_t kKind = 6792, kShownGroup = 6796, kThings = 6800;  // what is chosen here, which group is shown on the right, and its data
        // What it does in the background: a file is deleted, changed or copied. Each is the number of the work, or kNone
        constexpr uint32_t kDeleting = 6808, kChanging = 6812, kCopying = 6816, kWorkIsOver = 6824, kWorkWasGood = 6828;
        // The window that is shown when something takes long: since when it waits (0: it doesn't), since when that window is there, its two texts
        constexpr uint32_t kWaitsSince = 6844, kWindowSince = 6848, kWaitText = 6852, kWaitTitle = 6856;
        // The keyboard on the screen {.., +6 (2 bytes) how far it is, +8 the user, .., +16 what was typed}, the text that was typed, whether that is
        // a
        // name or a description (bytes), and which file it is for
        constexpr uint32_t kKeyboard = 7132, kNewText = 7136, kTypesName = 7648, kTypesDescription = 7649, kNamedFile = 7652;
        constexpr uint32_t kUserWasThere = 7656;  // (byte) was somebody signed in the last time?
    }
}

// Loads a picture that a player shares: asks the service where it is, loads the file, unpacks it and shows it. If something of that fails,
// the page closes with a message.
//   In:  r3 screen: the page: {.., +6792 the account, +6800 the owner, +6808 the place, +6812 a word for the question, .., +7112 how far it is,
//          +7116 the first request, .., +12892 the second, .., +0x510EC the picture, .., +0x9E8EC room for unpacking}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C0540, online_picture_page_continue, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 67488);
    enum Step : uint32_t { kBegins = 0, kWaitsForPlace = 1, kWaitsForPicture = 2, kIsOver = 3 };
    constexpr uint32_t kStep = 7112, kFirstRequest = 7116, kSecondRequest = 12892, kPicture = 0x510EC, kRoom = 0x9E8EC;
    constexpr uint32_t kMostBytes = 317440, kLetters = 256;
    const auto CloseWithMessage = [&] {
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen);
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesFailedToPreviewScreenshot, 0u, 0u, controller, 0u, 1u);
        Store32(screen + kStep, kIsOver);
        return CallMethod(ctx, base, screen, kClose, 0u, 1u);
    };
    const uint32_t step = Load32(screen + kStep);
    if (step >= kIsOver)
        return screen;
    if (step == kBegins)
    {
        // Ask where the picture is
        const uint32_t question = frame.Address(1392);
        const uint32_t placeNumber = Load32(screen + 6808);
        const uint64_t owner = Load64(screen + 6800), account = Load64(screen + 6792);
        Store8(question, 0);
        Store32(frame.Address(4), 1);
        Call(ctx, base, text_print_256, question, kPictureAskPath, h3::native::Whole{account}, h3::native::Whole{owner}, placeNumber, screen + 6812,
            0u, 0u);
        const uint32_t last = AskForFile(ctx, base, screen + kFirstRequest, frame.Address(48), frame.Address(864), question);
        Store32(screen + kStep, kWaitsForPlace);
        return last;
    }
    // Both files come in the same way. Here is where they are and how large
    // Then there are two files to wait for: the answer, and after it the picture
    const uint32_t request = screen + (step == kWaitsForPlace ? kFirstRequest : kSecondRequest);
    const uint32_t dataAt = frame.Address(step == kWaitsForPlace ? 20 : 16), sizeAt = frame.Address(step == kWaitsForPlace ? 16 : 20);
    Store32(dataAt, 0);
    Store32(sizeAt, 0);
    const uint32_t state = Call(ctx, base, wanted_file_get_state, request, dataAt, sizeAt);
    if (state == kIsOnItsWay)
        return state;
    const uint32_t data = Load32(dataAt), size = Load32(sizeAt);
    if (state != kHasCome || data == 0 || int32_t(size) <= 0)
        return CloseWithMessage();
    if (step == kWaitsForPlace)
    {
        // The answer is a text with the path of the picture in it: load that file. Without a path the request fails, and the page closes then
        const uint32_t reader = frame.Address(24), path = frame.Address(1136), found = frame.Address(1648);
        Store8(path, 0);
        Store32(reader, data);
        Store32(reader + 4, data);
        Store32(reader + 8, size);
        if (True(Call(ctx, base, text_reader_get_text, reader, kPictureWord, found, kLetters)))
        {
            Call(ctx, base, csstrncpy, path, found, kLetters);
            Store8(path + kLetters - 1, 0);
        }
        const uint32_t last = AskForFile(ctx, base, screen + kSecondRequest, frame.Address(320), frame.Address(592), path);
        Store32(screen + kStep, kWaitsForPicture);
        return last;
    }
    // The picture has come. The game's files are made of blocks with names of four letters: "scnd" is a plain picture, "_cmp" a packed one
    constexpr uint32_t kPlain = 0x73636E64, kPacked = 0x5F636D70;
    const uint32_t blockSize = frame.Address(16);
    Store32(blockSize, 0);
    uint32_t isShown = 0;
    if (const uint32_t picture = Call(ctx, base, network_message_unpack, data, size, kPlain, 1u, 0u, blockSize); picture != 0)
        isShown = Call(ctx, base, online_picture_page_show, screen, picture, Load32(blockSize));
    // Packed: {(byte) 0, +1 how large it is unpacked, +5 the packed data}
    else if (const uint32_t packed = Call(ctx, base, network_message_unpack, data, size, kPacked, 1u, 0u, blockSize); packed != 0
        && int32_t(Load32(blockSize)) <= int32_t(kMostBytes) && Load8(packed) == 0 && Load32(packed + 1) <= kMostBytes)
    {
        const uint32_t unpacked = screen + kPicture;
        if (True(Call(ctx, base, data_unpack, packed + 1, Load32(packed - 8) - 17, unpacked, screen + kRoom, 0u, 0x10000u, frame.Address(1904))))
            isShown = Call(ctx, base, online_picture_page_show, screen, unpacked, Load32(packed + 1));
    }
    Store32(screen + kStep, kIsOver);
    return True(isShown) ? isShown : CallMethod(ctx, base, screen, kClose, 0u, 1u);
})

// Shows on a page who the player at its controller is: name, service tag, rank with its picture, skill, and all experience points. Without
// such a player the page closes.
//   In:  r3 screen: the page
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C1770, rank_page_show_player, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6704);
    // In a player: {.., +240 (byte) the rank is known, +244 experience points, +248 rank, +252 grade, +256 (byte) the skill is known, +264 it}
    constexpr uint32_t kRankIsKnown = 240, kPoints = 244, kRank = 248, kGrade = 252, kSkillIsKnown = 256, kSkill = 264;
    constexpr uint32_t kLastRank = 13, kLastGrade = 3, kPictureNumber = 204;
    const uint32_t player = FindShownPlayer(ctx, base, screen);
    if (player == 0)
        return CallMethod(ctx, base, screen, kClose, 0u, 1u);
    ShowNameAndTag(ctx, base, screen, player, frame.Address(512), frame.Address(0));
    // The picture of the rank. Each rank has four grades with a picture each
    if (const uint32_t rankPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kExperience); rankPicture != 0)
    {
        const uint32_t isKnown = Load8(player + kRankIsKnown);
        Call(ctx, base, widget_set_visible, rankPicture, isKnown);
        if (isKnown != 0)
        {
            const uint32_t rank = Load32(player + kRank), grade = Load32(player + kGrade);
            const bool hasPicture = rank <= kLastRank && grade <= kLastGrade;
            Store32(rankPicture + kPictureNumber, hasPicture ? Load32(kRankTable + (rank * 4 + grade) * 4) : kNone);
        }
    }
    // The number for the skill is a picture, too
    if (const uint32_t skillPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kSkillLevel); skillPicture != 0)
    {
        const uint32_t isKnown = Load8(player + kSkillIsKnown);
        Call(ctx, base, widget_set_visible, skillPicture, isKnown);
        if (isKnown != 0)
            Store32(skillPicture + kPictureNumber, Load32(player + kSkill));
    }
    // Two texts: the name of the rank, and the points. What isn't known is hidden
    const auto ShowText = [&](uint32_t part, uint32_t hasText, uint32_t text) {
        if (!True(hasText))
            return Call(ctx, base, widget_set_visible, part, 0u);
        Call(ctx, base, widget_set_visible, part, 1u);
        return CallMethod(ctx, base, part, kSetText, text);
    };
    if (const uint32_t rankName = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kPlayerRankAndGrade); rankName != 0)
    {
        const uint32_t text = frame.Address(2560);
        Store16(text, 0);
        ShowText(rankName, Load8(player + kRankIsKnown) != 0 ? Call(ctx, base, rank_get_full_text, Load32(player + kRank), Load32(player + kGrade),
            0u, text) : 0, text);
    }
    const uint32_t points = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kTotalXp), text = frame.Address(4608);
    if (points == 0)
        return 0;
    Store16(text, 0);
    return ShowText(points, Load8(player + kRankIsKnown) != 0 ? Call(ctx, base, number_get_text_with_words, Load32(player + kPoints), text) : 0,
        text);
})

// Shows the name and the service tag of the player at the page's controller. Without such a player the page closes.
//   In:  r3 screen: the page
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C1C80, experience_page_show_player, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2592);
    if (const uint32_t player = FindShownPlayer(ctx, base, screen); player != 0)
    {
        ShowNameAndTag(ctx, base, screen, player, frame.Address(512), frame.Address(0));
        return ctx.r3.u32;
    }
    return CallMethod(ctx, base, screen, kClose, 0u, 1u);
})

// Takes the chosen difficulty: begins a new campaign or a mission with it, or gives it to the lobby.
//   In:  r3 screen: the page: {.., +404 the lists' data, .., +532 how many, .., +6792 what for: 0 a new campaign, 1 a mission, 2 the lobby,
//          +6796 the campaign, +6800 the mission}
//        r4 user: which user
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C3660, difficulty_page_take_choice, {
    const uint32_t screen = ctx.r3.u32, user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 180576);
    enum Purpose : uint32_t { kNewCampaign = 0, kMission = 1, kForLobby = 2 };
    constexpr uint32_t kDifficultyData = 626, kDifficulty = 400, kFirstCampaign = 1, kFirstMission = 3005;  // (the first mission has the number 3005)
    constexpr uint32_t kGameSize = 0x2C120;
    const uint32_t data = FindList(screen, kDifficultyData), list = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kDifficulty);
    if (data == 0 || list == 0)
        return list;
    const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, list);
    const uint32_t entry = CallIndirect(ctx, base, Load32(functions + kGetEntry), data, line);
    if (entry == 0)
        return 0;
    // A game: {(byte) 1 = there is one, +4 the campaign, +8 the mission, +12 the difficulty, ..}
    const uint32_t messageWasShown = frame.Address(0), game = frame.Address(16);
    Call(ctx, base, session_start_data_clear_second, game);
    const uint32_t difficulty = Load32(entry + kDifficulty);
    // The user's settings remember the difficulty for the next time
    if (int32_t(difficulty) >= 0)
        Call(ctx, base, user_settings_set_difficulty, user * kUserSize + kUserSettingsKept, difficulty, 1u);
    const uint32_t purpose = Load32(screen + 6792);
    if (purpose > kForLobby)
        return ctx.r3.u32;
    if (purpose == kForLobby)
    {
        Call(ctx, base, lobby_choose_thing, kLobbyChoices, user, entry, 0u, kNone);
        return CallMethod(ctx, base, screen, kClose, 0u, 1u);
    }
    // Tell them once that their own music goes on in the campaign. They have to press again after that
    Store8(messageWasShown, 0);
    const uint32_t last = Call(ctx, base, custom_music_show_message_once, messageWasShown);
    if (Load8(messageWasShown) != 0)
        return last;
    // The game that comes next is like the present one, but with another mission and difficulty
    const uint32_t present = Call(ctx, base, game_state_get_for_reading);
    Call(ctx, base, memory_copy, game, present, kGameSize);
    Store32(game + 4, purpose == kNewCampaign ? kFirstCampaign : Load32(screen + 6796));
    Store32(game + 8, purpose == kNewCampaign ? kFirstMission : Load32(screen + 6800));
    Store32(game + 12, difficulty);
    Store8(game, 1);
    Call(ctx, base, shared_state_set_next_game, game);
    // Begin as soon as the lobby is there
    const uint32_t isOpen = Call(ctx, base, lobby_open_of_kind, 0u);
    if (True(isOpen))
    {
        Store8(kPendingJoinIsOn, 1);
        Store32(kResumeUser, user);
        Store32(kPendingJoinReason, 1);
    }
    return isOpen;
})

// Keeps the page with the missions up to date: explains the lit line, shows the picture of the mission, lets only those missions and places be
// chosen that the user has reached, and shows with which difficulties they have finished the mission, and when they last played.
//   In:  r3 screen: the page: {.., +404 the lists' data, .., +532 how many}
//        r4 time: the time of the menus
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C3F08, mission_page_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2160);
    constexpr uint32_t kMissionData = 625, kListName = 284, kMissions = 32, kPlaces = 4, kDifficulties = 4;
    constexpr uint32_t kReachedMissions = 156, kPictureNumber = 204;  // in the user's settings: a bit for each mission. In a picture part: which one
    constexpr uint32_t kMissionPicture = 404, kMissionIsHidden = 408;
    Call(ctx, base, screen_update_and_check_user, screen, time);
    const uint32_t data = FindList(screen, kMissionData);
    const uint32_t missionList = Call(ctx, base, widget_find_child, screen, widgets::kList, names::kLevel);
    const uint32_t placeList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kInsertionPoint);
    const uint32_t user = Call(ctx, base, widget_get_first_controller, screen) * kUserSize;
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kLevelImage);
    // The explaining text of the lit line: that of the place, if the page has a list of places, otherwise that of the mission
    const uint32_t helpList = Call(ctx, base, widget_find_child, screen, widgets::kList, placeList == 0 ? names::kLevel : menu::kInsertionPoint);
    if (helpList != 0)
    {
        const uint32_t listName = Load32(helpList + kListName), line = Call(ctx, base, menu_list_get_data_line, helpList);
        Call(ctx, base, screen_show_help_from_list, screen, 0u, listName, line, placeList == 0
            ? names::kDescription : menu::kInsertionPointDescription);
    }
    // The picture of the lit mission, or a lock instead of it
    if (data != 0 && picture != 0)
    {
        const uint32_t functions = Load32(data), line = Call(ctx, base, menu_list_get_data_line, missionList);
        if (const uint32_t mission = CallIndirect(ctx, base, Load32(functions + kGetEntry), data, line); mission != 0)
        {
            Call(ctx, base, widget_set_visible, picture, Load8(mission + kMissionIsHidden) == 0 ? 1u : 0u);
            const uint32_t isHidden = Load8(mission + kMissionIsHidden);
            if (const uint32_t lock = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kLevelLocked); lock != 0)
                Call(ctx, base, widget_set_visible, lock, isHidden);
            if (Load8(mission + kMissionIsHidden) == 0)
                Call(ctx, base, picture_widget_choose_file, picture, 1u, Load32(mission + kMissionPicture), 1u);
        }
    }
    // Only missions that they have reached can be chosen. The first one always can
    const uint32_t settings = user + kUserSettingsKept;
    for (uint32_t line = Call(ctx, base, widget_find_child_by_type, missionList, widgets::kLine); line != 0;
        line = Call(ctx, base, widget_get_next_line, line, 0u))
    {
        const uint32_t mission = CallMethod(ctx, base, line, kGetLineNumber);
        const bool isReached = mission == 0 || (mission < kMissions && (Load32(settings + kReachedMissions) & ShiftBit(mission)) != 0);
        CallMethod(ctx, base, line, kSetCanBeChosen, isReached ? 1u : 0u);
    }
    // It is the same with the places in the mission where one can begin
    if (placeList != 0)
        if (const uint32_t mission = Signed16(Call(ctx, base, menu_list_get_data_line, missionList)); mission < kMissions)
            for (uint32_t line = Call(ctx, base, widget_find_child_by_type, placeList, widgets::kLine); line != 0;
                line = Call(ctx, base, widget_get_next_line, line, 0u))
                if (const uint32_t place = CallMethod(ctx, base, line, kGetLineNumber); place < kPlaces)
                {
                    const uint32_t isOpen = Call(ctx, base, user_settings_is_insertion_point_open, settings, mission, place);
                    CallMethod(ctx, base, line, kSetCanBeChosen, True(isOpen) || place == 0 ? 1u : 0u);
                }
    // Pictures that show with which difficulties the mission was finished: four for playing alone, four for playing together
    constexpr uint32_t kMedals[] = {menu::kSoloEasy, menu::kSoloNormal, menu::kSoloHeroic, menu::kSoloLegendary, menu::kCoopEasy, menu::kCoopNormal,
        menu::kCoopHeroic, menu::kCoopLegendary};
    const uint32_t medals = frame.Address(0);
    for (uint32_t i = 0; i < 2 * kDifficulties; ++i)
        Store32(medals + i * 4, kMedals[i]);
    for (uint32_t i = 0; i < 2 * kDifficulties; ++i)
    {
        const uint32_t medal = Call(ctx, base, widget_find_child, screen, widgets::kPicture, Load32(medals + i * 4));
        if (medal == 0)
            continue;
        // For each mission a byte with a bit for each difficulty, first those for playing alone
        const uint32_t mission = Call(ctx, base, menu_list_get_data_line, missionList), together = i / kDifficulties, difficulty = i % kDifficulties;
        const bool isFinished = mission < kMissions && (Load8(kFinishedMissions + user + together * kMissions + mission) & ShiftBit(difficulty)) != 0;
        Call(ctx, base, widget_set_visible, medal, isFinished ? 1u : 0u);
        Store32(medal + kPictureNumber, difficulty);
    }
    // When did they play last, alone and together?
    const uint32_t alonePart = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kSoloLastPlayed);
    const uint32_t togetherPart = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kCoopLastPlayed);
    const uint64_t playedAlone = Load64(kLastPlayedAlone + user), playedTogether = Load64(kLastPlayedTogether + user);
    const uint32_t dateText = frame.Address(32);
    Store16(dateText, 0);
    const auto ShowDate = [&](uint32_t part, uint64_t when) {
        if (part == 0)
            return;
        Call(ctx, base, widget_set_visible, part, when != 0 ? 1u : 0u);
        if (when != 0 && True(Call(ctx, base, time_get_date_text, h3::native::Whole{when}, dateText)))
            CallMethod(ctx, base, part, kSetText, dateText);
    };
    ShowDate(alonePart, playedAlone);
    ShowDate(togetherPart, playedTogether);
    return ctx.r3.u32;
})

// Prepares the lobby for going on with a stored game: map, difficulty, place, points and skulls come from there.
//   In:  r4 user: whose game
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C53B8, lobby_resume_stored_game, {
    const uint32_t user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 63536);
    // The head of the game: {.., +28 the campaign, +32 the mission, .., +316 (2 bytes each) the difficulty, +318 the place where it begins, +320 how
    // points are counted, .., +324 the gold skulls, +328 the silver ones, ..}
    const uint32_t head = frame.Address(0);
    Call(ctx, base, game_description_clear, head);
    // Nothing is gone on with until all of this has worked
    Barrier();
    Exchange(base, kResumingUser, kNone);
    const uint32_t isRead = Call(ctx, base, saved_game_read_header, user, head);
    if (!True(isRead))
        return isRead;
    // Only the console that leads the group may set these. If one of them doesn't work, leave it at that
    if (!True(Call(ctx, base, lobby_choose_map, Load32(head + 28), Load32(head + 32)))
        || !True(Call(ctx, base, lobby_set_difficulty, SignedShort(head + 316)))
        || !True(Call(ctx, base, lobby_set_gold_skulls, Load32(head + 324))) || !True(Call(ctx, base, lobby_set_silver_skulls, Load32(head + 328)))
        || !True(Call(ctx, base, lobby_set_scoring, uint32_t(Load16(head + 320))))
            || !True(Call(ctx, base, lobby_set_beginning, uint32_t(Load16(head + 318)))))
        return ctx.r3.u32;
    Barrier();
    Exchange(base, kResumingUser, user);
    return ctx.r3.u32;
})

// Takes the lobby for matches apart, and gives its memory back if that is wanted.
//   In:  r3 screen: the lobby
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the lobby
// (name unconfirmed)
H3_REPLACE_INT(824C5708, matchmaking_lobby_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // It has two requests for files: for its picture and for its texts. Both end
    for (const uint32_t request : {screen + 10964, screen + 6800})
    {
        Store32(request, kFileRequestFunctions);
        Call(ctx, base, wanted_file_end, request);
    }
    // What is left is an ordinary page
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, screen);
    }
    return screen;
})

// Keeps the lobby for matches up to date: the picture of the list of games, and what it allows.
//   In:  r3 screen: the lobby: {.., +115048 what was kept}
//        r4 time: the time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C58B0, matchmaking_lobby_update, {
    const uint32_t screen = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64208);
    constexpr uint32_t kInLobby = 2, kPictureNumber = 204, kNoList = 0xFFFF, kLastKindWithSettings = 2;
    constexpr uint32_t kKept = 115048, kMatchIsChosen = 2, kSettingsSize = 0xFA44;
    Call(ctx, base, lobby_screen_update, screen, time);
    const uint32_t isInSession = Call(ctx, base, session_is_active);
    // Not in a lobby at the moment
    if (!True(isInSession))
        return isInSession;
    const uint32_t menuState = Call(ctx, base, session_get_menu_state);
    if (menuState != kInLobby)
        return menuState;
    // The list of games: {its name, .., +76 its picture, .., +82 (byte) 1 = ranked}
    const uint32_t rankedMark = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kRankedMatch);
    const uint32_t listPicture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, names::kHopper);
    const uint32_t gameList = frame.Address(0), settings = frame.Address(96);
    const uint32_t number = Call(ctx, base, session_get_game_list_number);
    if ((number & 0xFFFF) != kNoList && True(Call(ctx, base, session_find_game_list, number, gameList)))
    {
        if (rankedMark != 0)
            Call(ctx, base, widget_set_visible, rankedMark, uint32_t(Load8(gameList + 82)));
        if (listPicture != 0)
            Store32(listPicture + kPictureNumber, Load32(gameList + 76));
    }
    // Keep the settings of the match for the next time, once: {1, +4 the map, ..}
    if (Call(ctx, base, session_kind_get) <= kLastKindWithSettings && Call(ctx, base, match_lobby_get_choice_number) == kMatchIsChosen
        && Load32(screen + kKept) != kMatchIsChosen)
    {
        const uint32_t map = Load32(Call(ctx, base, game_state_get_for_reading) + 28);
        Store32(settings, 1);
        Store32(settings + 4, map);
        Call(ctx, base, memory_copy, kLobbyMatchSettings, settings, kSettingsSize);
        Store8(kLobbyMatchSettingsUsed, 0);
        Store32(screen + kKept, kMatchIsChosen);
    }
    Call(ctx, base, matchmaking_lobby_update_limits, screen);
    return Call(ctx, base, matchmaking_lobby_update_picture, screen);
})

// Loads the lobby's picture from the internet and shows it as soon as its place on the screen is known.
//   In:  r3 screen: the lobby: {.., +10960 which picture, +10964 the request, .., +115044 1 = shown}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C5B68, matchmaking_lobby_update_picture, {
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kShownVersion = 10960, kRequest = 10964, kIsShown = 115044, kLongest = 600;
    if (Load8(kHasStorage) == 0)
        return screen;
    const uint32_t dataAt = frame.Address(0), sizeAt = frame.Address(4), path = frame.Address(16);
    const uint32_t shownVersion = Load32(screen + kShownVersion), version = Load32(kNetworkFilesVersion);
    Store32(dataAt, 0);
    Store32(sizeAt, 0);
    // The service has newer files than the one that is shown: ask for the picture. (What +256 and so on mean: see AskForFile)
    if (shownVersion != version)
    {
        Store32(screen + kShownVersion, version);
        Store8(path, 0);
        Store32(path + 256, 0);
        Store32(path + 260, 0);
        Store32(path + 268, 0);
        Store32(path + 264, kLongest);
        Call(ctx, base, storage_format_path, path);
        Call(ctx, base, text_print_more_256, path, kAdvertFile);
        Store32(path + 268, 1);
        Store32(path + 260, 2);
        Call(ctx, base, wanted_file_set, screen + kRequest, path);
    }
    // Has it come, and wasn't it shown yet?
    const uint32_t state = Call(ctx, base, wanted_file_get_state, screen + kRequest, dataAt, sizeAt), data = Load32(dataAt), size = Load32(sizeAt);
    if (state != kHasCome || data == 0 || int32_t(size) <= 0 || Load8(screen + kIsShown) != 0)
        return state;
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kNightmap);
    Store8(screen + kIsShown, 1);
    if (picture == 0)
        return 0;
    // Its area: {its settings, .., +32 left, right, top, bottom}. Without width or height there is nothing to see
    const uint32_t area = CallMethod(ctx, base, picture, kGetArea);
    if ((Load32(area) & 8) != 0)
        return area;
    for (const uint32_t edge : {area + 32, area + 40})
    {
        Store32(dataAt, ToWhole(Single(Real(edge + 4) - Real(edge))));
        if (int32_t(Load32(dataAt)) <= 0)
            return area;
    }
    // Show it, and take the usual one away, which consists of two pictures
    Call(ctx, base, picture_widget_load_from_memory, picture, 1u, data, size, 0u);
    if (const uint32_t usual = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kNightmapBackground); usual != 0)
        Call(ctx, base, widget_set_visible, usual, 0u);
    const uint32_t overlay = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kNightmapOverlay);
    return overlay != 0 ? Call(ctx, base, widget_set_visible, overlay, 0u) : 0;
})

// Writes the first number of what the lobby for matches allows.
//   In:  r3 screen: the lobby
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C6280, matchmaking_lobby_get_limit_text1, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // {the second number, +4 the first one}. As long as nothing is known it is 0
    const uint32_t limits = Call(ctx, base, matchmaking_lobby_get_limits, screen);
    const int32_t limit = limits != 0 ? int32_t(Load32(limits + 4)) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, uint32_t(std::max(limit, 0)));
    const uint32_t capacity2 = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), capacity2);
    return 1;
})

// Writes the second number of what the lobby for matches allows.
//   In:  r3 screen: the lobby
//        r4 textAt: where to put the text
//        r5 capacity: how many letters fit there
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(824C6308, matchmaking_lobby_get_limit_text2, {
    const uint32_t screen = ctx.r3.u32, textAt = ctx.r4.u32, capacity = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // {the second number, +4 the first one}. As long as nothing is known it is 0
    const uint32_t limits = Call(ctx, base, matchmaking_lobby_get_limits, screen);
    const int32_t limit = limits != 0 ? int32_t(Load32(limits)) : 0;
    Store16(frame.Address(0), 0);
    Call(ctx, base, wide_text_print_256, frame.Address(0), kNumberFormat, uint32_t(std::max(limit, 0)));
    const uint32_t capacity2 = capacity > 256 ? 256 : capacity;
    Call(ctx, base, ustrncpy, textAt, frame.Address(0), capacity2);
    return 1;
})

// Opens the lobby for own games. If a map of the level editor was just being made, it is kept for the lobby.
//   In:  r3 screen: the lobby
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824C68F0, custom_lobby_open, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 180528);
    // {.., +58681 (byte) there is a map of the level editor, .., +58688 that map}
    constexpr uint32_t kGameSize = 0x2C120, kHasMap = 58681, kNewMap = 58688, kMap = 920, kMapSize = 0xE1A0, kOwnGames = 2, kEditor = 3;
    const uint32_t game = frame.Address(0);
    Call(ctx, base, lobby_open, screen);
    const uint32_t present = Call(ctx, base, game_state_get_for_reading);
    if (Load8(present + kHasMap) == 0)
        return present;
    // The next game has this map in the place of its own
    Call(ctx, base, session_start_data_clear_second, game);
    Call(ctx, base, memory_copy, game, present, kGameSize);
    Store8(game + kHasMap, 0);
    Call(ctx, base, memory_copy, game + kMap, game + kNewMap, kMapSize);
    Call(ctx, base, shared_state_set_next_game, game);
    // Both lobbies shall offer it when they are opened again
    Call(ctx, base, lobby_keep_kind_settings, kLobbyChoices, kOwnGames);
    return Call(ctx, base, lobby_keep_kind_settings, kLobbyChoices, kEditor);
})

// Keeps the window for choosing up to date: title, the groups on the left, the things of the lit group on the right, and another window when
// something takes long.
//   In:  r3 screenHandle: the window, see namespace chooser
//        r4 time: the time of the menus
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C7FD0, chooser_update, {
    const uint32_t screenHandle = ctx.r3.u32, time = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kWaitsBeforeWindow = 500, kWindowSize = 72, kFocus = 216, kHasNoFocus = 220;  // (milliseconds)
    const uint32_t groupList = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, names::kCategory);
    const uint32_t thingList = Call(ctx, base, widget_find_child, screenHandle, widgets::kList, menu::kSubitem);
    const uint32_t litPart = Load8(screenHandle + kHasNoFocus) == 0 ? Load32(screenHandle + kFocus) : 0;
    const uint32_t groupData = groupList != 0 ? Call(ctx, base, list_widget_get_data, groupList) : 0;
    // A title and an explaining text for each kind of thing
    constexpr struct
    {
        uint32_t title, help;
    } kTexts[] = {
        {menu::kSelectLevel, menu::kSubitemLevel}, {menu::kSelectDifficulty, menu::kSubitemDifficulty}, {menu::kSelectMap, menu::kSubitemMap},
        {menu::kSelectGame, menu::kSubitemGame}, {menu::kSelectHopper, menu::kSubitemHopper}, {menu::kSelectFilm, menu::kSubitemFilm}, {kNone, kNone},
        {menu::kSelectNetworkMode, menu::kSubitemNetworkMode},
    };
    const uint32_t kind = Load32(screenHandle + chooser::kKind);
    const auto [title, help] = kind < std::size(kTexts) ? kTexts[kind] : kTexts[6];
    Call(ctx, base, widget_give_to_child, screenHandle, names::kTitle, title);
    Call(ctx, base, widget_give_to_child, screenHandle, menu::kSubitemHeader, help);
    if (groupList != 0 && thingList != 0 && groupData != 0)
    {
        // Another group is lit than the one that is shown: fill the list on the right with its things, and begin at the top there
        if (Call(ctx, base, menu_list_get_data_line, groupList) != Load32(screenHandle + chooser::kShownGroup))
        {
            const uint32_t litGroup = Call(ctx, base, chooser_get_lit_group, screenHandle);
            Call(ctx, base, chooser_show_group, screenHandle, groupData, litGroup);
            Call(ctx, base, list_widget_choose, thingList, 0u, 0u);
        }
        // In which of the two lists is the user? Only that one reacts to them
        const bool isInGroups = litPart != 0 && Load32(litPart + 8) == kListOnScreen && Call(ctx, base, widget_find_own_list, litPart) == groupList;
        // A picture for the lit line, if its data name one
        if (const uint32_t data = isInGroups ? groupData : Load32(screenHandle + chooser::kThings); data != 0)
        {
            const uint32_t number = frame.Address(0), getValue = Load32(Load32(data) + kGetValue);
            Store32(number, kNone);
            if (True(CallIndirect(ctx, base, getValue, data, 0u, menu::kImageName, number)))
                Call(ctx, base, screen_change_shown_part, screenHandle, 0u, Load32(number));
        }
        CallMethod(ctx, base, groupList, kSetCanBeChosen, isInGroups ? 1u : 0u);
        CallMethod(ctx, base, thingList, kSetCanBeChosen, isInGroups ? 0u : 1u);
        Call(ctx, base, chooser_show_picture, screenHandle);
        Call(ctx, base, chooser_update_chosen, screenHandle);
    }
    Call(ctx, base, chooser_continue_work, screenHandle);
    if (Load32(screenHandle + chooser::kWaitsSince) != 0)
    {
        const auto MenuTime = [&] {
            const uint32_t now = Load32(kMenuTime);
            Barrier();
            return now;
        };
        // After half a second a window tells that it takes longer
        if (MenuTime() > Load32(screenHandle + chooser::kWaitsSince) + kWaitsBeforeWindow)
        {
            Store32(screenHandle + chooser::kWaitsSince, 0);
            Store32(screenHandle + chooser::kWindowSince, MenuTime());
            // Without memory for it, it is left out
            if (const uint32_t request = Call(ctx, base, menu_memory_allocate, kWindowSize); request != 0)
            {
                const uint32_t user = Call(ctx, base, widget_get_first_controller, screenHandle);
                const uint32_t waitTitle = Load32(screenHandle + chooser::kWaitTitle), waitText = Load32(screenHandle + chooser::kWaitText);
                const uint32_t window = Call(ctx, base, screen_get_window, screenHandle);
                Call(ctx, base, wait_window_request_construct, request, user, window, waitText, waitTitle);
                Store32(request + 48, Load32(screenHandle + 200));
                Call(ctx, base, menu_message_post, request);
            }
        }
    }
    return Call(ctx, base, screen_update_and_check_user, screenHandle, time);
})

// Goes on with what the window for choosing does in the background: it waits until all files are known, and then for the end of a work: a
// file was deleted, changed or copied, or the user has typed a new name or description.
//   In:  r3 screen: the window, see namespace chooser
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824C8798, chooser_continue_work, {
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 560);
    constexpr uint32_t kChosenLine = 296, kLinesAtEnd = 2, kFilesSize = 672, kLetters = 256;
    constexpr uint32_t kTyped = 16, kTypingUser = 8, kCloseKeyboard = 28;  // of the keyboard
    enum Typing : uint32_t { kIsTyping1 = 1, kIsTyping3 = 3, kIsReady = 4 };
    // Is somebody signed in? The next call compares that with then
    const auto Remember = [&] {
        const uint32_t isThere = Call(ctx, base, controllers_are_any_active);
        Store8(screen + chooser::kUserWasThere, isThere);
        return isThere;
    };
    const auto WorkIsOver = [&] {
        const uint32_t isOver = Load32(screen + chooser::kWorkIsOver);
        Barrier();
        return isOver == 1;
    };
    // Has the user finished typing? Then does something with it and closes the keyboard. Gives whether the typing is over
    const auto TakeTyped = [&](auto use) {
        const uint32_t keyboard = Load32(screen + chooser::kKeyboard);
        if (keyboard == 0)
        {
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveGameEditFailed, 0u, 0u, user, 0u, 1u);
            return true;
        }
        if (const uint32_t typing = SignedShort(keyboard + 6); typing >= kIsTyping1 && typing <= kIsTyping3)
            return false;
        if (Load16(keyboard + 6) == kIsReady)
            use(keyboard + kTyped);
        CallMethod(ctx, base, Load32(screen + chooser::kKeyboard), kCloseKeyboard);
        Store32(Load32(screen + chooser::kKeyboard) + kTypingUser, kNone);
        return true;
    };
    const auto TypingUser = [&] { return Load32(Load32(screen + chooser::kKeyboard) + kTypingUser); };

    // Files are only looked for if somebody is signed in, and only for these three kinds of things
    const uint32_t isThere = Call(ctx, base, controllers_are_any_active), kind = Load32(screen + chooser::kKind);
    if (True(isThere) && (kind == chooser::kMap || kind == chooser::kGame || kind == chooser::kFilm))
    {
        // The files of the users who are signed in are being looked for. Note since when, and what the window for waiting says
        if (Load8(screen + chooser::kUserWasThere) == 0)
        {
            if (Load32(screen + chooser::kWaitsSince) == 0)
            {
                const uint32_t now = Load32(kMenuTime);
                Barrier();
                Store32(screen + chooser::kWaitsSince, now);
            }
            Store32(screen + chooser::kWaitText, menu::kPregameSelectionEnumerationInProgressTitle);
            Store32(screen + chooser::kWaitTitle, menu::kPregameSelectionEnumerationInProgressMessage);
        }
    }
    else if (Load32(screen + chooser::kDeleting) != kNone)
    {
        const uint32_t list = WorkIsOver() ? Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem) : 0;
        const uint32_t data = list != 0 ? Call(ctx, base, list_widget_get_data, list) : 0;
        if (data != 0)
        {
            // Light the line that has taken the place of the deleted one, or the last one. (The count still has the deleted one in it)
            const auto ChosenLine = [&] { return std::max(int32_t(Load32(list + kChosenLine)), 0); };
            const auto LastLine = [&] { return int32_t(CallMethod(ctx, base, data, kGetLineCount) - kLinesAtEnd); };
            const int32_t chosen = ChosenLine(), line = chosen < LastLine() ? ChosenLine() : LastLine();
            Store32(screen + chooser::kDeleting, kNone);
            Call(ctx, base, chooser_refresh_group, screen);
            const uint32_t entry = Call(ctx, base, menu_list_get_entry, list, uint32_t(line));
            Call(ctx, base, list_go_to_data_line, screen, list, entry, 1u, 0u);
        }
    }
    else if (Load32(screen + chooser::kChanging) != kNone)
    {
        // The file has got its new name or description: light the same line again in the new list
        if (WorkIsOver())
        {
            const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kSubitem);
            const uint32_t line = list != 0 ? Call(ctx, base, menu_list_get_data_line, list) : kNone;
            Store32(screen + chooser::kChanging, kNone);
            Call(ctx, base, chooser_refresh_group, screen);
            if (list != 0 && line != kNone)
                Call(ctx, base, list_go_to_data_line, screen, list, line, 0u, 0u);
        }
    }
    else if (Load8(screen + chooser::kTypesName) != 0)
    {
        // A name: the file itself is called like that, too. If that works, change the name in its head
        const auto Rename = [&](uint32_t) {
            const uint32_t name = frame.Address(0), files = Call(ctx, base, widget_get_first_controller, screen) * kFilesSize + kStoredFiles;
            Call(ctx, base, wide_string_copy_256, name, Load32(screen + chooser::kKeyboard) + kTyped);
            Call(ctx, base, file_name_clean, name);
            if (!True(Call(ctx, base, allocation_is_live, files)))
                return;
            const uint32_t user = Call(ctx, base, widget_get_first_controller, screen);
            if (!True(Call(ctx, base, stored_file_rename, files, user, name, Load32(screen + chooser::kNamedFile))))
                return;
            const uint32_t newName = Call(ctx, base, ustrncpy, screen + chooser::kNewText, name, kLetters);
            Call(ctx, base, chooser_begin_change, screen, TypingUser(), newName, 0u);
        };
        if (TakeTyped(Rename))
            Store8(screen + chooser::kTypesName, 0);
    }
    else if (Load8(screen + chooser::kTypesDescription) != 0)
    {
        const auto Describe = [&](uint32_t typed) {
            CopyText(screen + chooser::kNewText, typed, kLetters);
            Call(ctx, base, chooser_begin_change, screen, TypingUser(), 0u, screen + chooser::kNewText);
        };
        if (TakeTyped(Describe))
            Store8(screen + chooser::kTypesDescription, 0);
    }
    else if (Load32(screen + chooser::kCopying) != kNone)
    {
        if (WorkIsOver())
        {
            const uint32_t wasGood = Load32(screen + chooser::kWorkWasGood);
            Barrier();
            if (wasGood == 0)
                Call(ctx, base, chooser_say_problem, screen);
            Store32(screen + chooser::kCopying, kNone);
        }
    }
    // Nothing goes on any more
    else
        Call(ctx, base, chooser_end_waiting, screen, 0u);
    return Remember();
})
