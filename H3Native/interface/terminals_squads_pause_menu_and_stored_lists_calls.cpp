// Functions for menus: the terminals of the campaign with their moving letters, the pages of the pause menu, the squad and nearby games,
// and lists that are kept in memory.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "interface/menu_events.h"
#include "interface/page_parts.h"
#include "interface/widget_kinds.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace menu_events = h3::native::interface::menu_events;  // what happened in a menu: which button, which direction
namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(823A27C0, party_session_is_host);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(824111A8, shared_statistics_choice_set);
H3_GAME_FUNCTION(824797F8, lobby_join_game);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(824842C0, widget_color_apply);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486130, screen_press_button);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248A580, widget_refresh_inside);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8248B7A0, widget_find_list);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82495440, session_get_game_list_number);
H3_GAME_FUNCTION(82495E50, terminal_text_get_line);
H3_GAME_FUNCTION(82497108, terminal_show_page);
H3_GAME_FUNCTION(82498880, pause_menu_open_page);
H3_GAME_FUNCTION(82498DA0, pause_menu_open_2);
H3_GAME_FUNCTION(824A0D98, stored_list_begin);
H3_GAME_FUNCTION(824A0DF8, stored_list_end);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F600, game_wcsstr);
H3_GAME_FUNCTION(82590950, game_rand);
H3_GAME_FUNCTION(8259FFC0, XShowMessageComposeUI);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kLaterPause = 0x82022838;  // 0.05: the longest pause between two lines of a later text, in seconds
    constexpr uint32_t kPauseChange = 0x82022B14;  // 0.75: how much a pause changes with the length of the line
    constexpr uint32_t kTerminalPictures = 0x82024714;  // the names of a terminal's pictures
    constexpr uint32_t kTerminalTexts = 0x82024728;  // the names of its texts
    constexpr uint32_t kTerminalKinds = 0x8202473C;  // how each of its texts is shown
    constexpr uint32_t kTerminalButtons = 0x820247E4;  // the names of the three buttons
    constexpr uint32_t kTerminalMarks = 0x820247F0;  // the names of the ten marks
    constexpr uint32_t kAlmostNothing2 = 0x8202490C;  // 0.0001: a very small number
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.2831855: a full turn
    constexpr uint32_t kDiagonal = 0x8203385C;  // 0.2: the same part of both directions
    constexpr uint32_t kPlaceSearchFunctions = 0x8203E204;  // the functions of the request for a place
    constexpr uint32_t kStatisticsFile = 0x82045294;  // the name of the file with the choices for matches
    constexpr uint32_t kScreenFunctions = 0x8204E940;  // the functions of the simplest screen
    constexpr uint32_t kEmptyLine = 0x8204FE68;  // "|n": the end of a line
    constexpr uint32_t kColorCommand = 0x8204FE70;  // "<color": the beginning of a command in a text
    constexpr uint32_t kColorEndCommand = 0x8204FE80;  // "</color>"
    constexpr uint32_t kCommandEnd = 0x8204FE94;  // ">": its end
    constexpr uint32_t kStoredListName = 0x820503F0;  // the name of the table
    constexpr uint32_t kLineName = 0x82050400;  // a word for a line without a text
    constexpr uint32_t kLineFormat = 0x8205040C;  // how the text of such a line is written
    constexpr uint32_t kPlainFormat = 0x8205041C;  // how a plain text is written
    constexpr uint32_t kPlayerTaskFunctions = 0x82054910;  // the functions of the task that shows a player
    constexpr uint32_t kTerminalFilms = 0x8272FDF8;  // the names of the eight films
    constexpr uint32_t kFirstPause = 0x827C8828;  // 0.065: the pause between two lines of the first text, in seconds
    constexpr uint32_t kMenuMemoryLockDepth = 0x82949DA8;  // how often the lock is taken
    constexpr uint32_t kMenuMemoryLock = 0x82949DAC;  // only one thread may use the memory
}

// Loads the numbers for the list of playlists that the lobby has, and hands the ones for its playlist to all consoles.
//   In:  r3 file: the state of the file: {.., +4152 what was read, +4156 its size}
//        r4 numberAt: for which playlist the numbers are
//        r5 choiceAt: where to put the numbers: {for all, for this one}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824955B0, match_statistics_update_2, {
    const uint32_t file = ctx.r3.u32, numberAt = ctx.r4.u32, choiceAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    constexpr uint32_t kIsThere = 2, kFromService = 2, kMostAge = 600, kPlaylists = 32, kNoPlaylist = 0xFFFF;
    constexpr uint32_t kKind = 0x6D6D6873;  // the letters "mmhs", which stand in the head of this file
    const uint32_t playlist = Call(ctx, base, session_get_game_list_number) & 0xFFFF, isHost = Call(ctx, base, party_session_is_host);
    const auto IsNew = [&] { return playlist != kNoPlaylist && Load16(numberAt) != playlist; };
    // The session of the party, or 0
    const auto Party = [&] {
        const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0;
        return Load8(kLifeCycle) != 0 && Load32(session + 424440) != 0 ? session : 0;
    };
    if (!True(isHost))
    {
        // The others only take over what the leader has told {.., +423712 bits: 1 = it is there, +423716 the two numbers}
        if (const uint32_t party = IsNew() ? Party() : 0; party != 0 && (Load32(party + 423712) & 1) != 0)
        {
            Copy(choiceAt, party + 423716, 8);
            Store16(numberAt, playlist);
        }
        return isHost;
    }

    // The leader reads the file and tells the others. Which file? {its name, .., +260 where from, +264 how many seconds old at most, +268 ..}
    const uint32_t wanted = frame.Address(16), sizeAt = frame.Address(0), contentAt = frame.Address(8);
    Store8(wanted, 0);
    Store32(wanted + 256, 0);
    Store32(wanted + 260, 0);
    Store32(wanted + 264, kMostAge);
    Store32(wanted + 268, 0);
    Call(ctx, base, storage_format_path, wanted);
    Call(ctx, base, text_print_more_256, wanted, kStatisticsFile);
    Store32(wanted + 260, kFromService);
    Store32(wanted + 268, 1);
    Call(ctx, base, wanted_file_set, file, wanted);
    Store32(sizeAt, 0);
    Store32(contentAt, 0);
    uint32_t answer = Call(ctx, base, wanted_file_get_state, file, contentAt, sizeAt);
    const uint32_t packed = answer == kIsThere ? Load32(contentAt) : 0;
    if (packed == 0)
    {
        // It isn't there (yet)
        answer = answer == kIsThere ? 0 : answer;
        Store32(file + 4152, 0);
        Store32(file + 4156, 0);
    }
    else if (answer = packed; Load32(file + 4148) != Load32(file + 1676))
    {
        // A new one: the file is packed and has a signature
        answer = Call(ctx, base, network_message_unpack, packed, Load32(sizeAt), kKind, 3u, 0u, file + 4156);
        Store32(file + 4152, answer);
    }
    // There is a new number of the list: take over what belongs to it {the number for all, then for each playlist {which one, its number}}
    const uint32_t content = Load32(file + 4152);
    if (content == 0 || !IsNew())
        return answer;
    Store32(choiceAt, Load32(content));
    Store32(choiceAt + 4, kNone);
    for (uint32_t i = 0; i < kPlaylists; ++i)
        if (Load32(content + 4 + i * 8) == playlist)
        {
            Store32(choiceAt + 4, Load32(content + 8 + i * 8));
            break;
        }
    // Tell the others in the party. Numbers below 0 mean "none"
    const uint32_t party = Party(), told = frame.Address(0);
    if (party == 0)
        return 0;
    Store64(told, Load64(choiceAt));
    for (uint32_t at : { told + 4, told })
        if (int32_t(Load32(at)) < 0)
            Store32(at, kNone);
    answer = Call(ctx, base, shared_statistics_choice_set, party + 423672, told);
    if (True(answer))
        Store16(numberAt, playlist);
    return answer;
})

// Lets the text of a terminal appear line by line, and goes on to the next text when one is over.
//   In:  r3 the screen: {.., +6792 user, .., +6809, +6812 which text, +6814 which line, +6816 1 = the text is over, .., +6824
//          the text}
//        r4 milliseconds: how much time has passed since the text began
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82495F90, terminal_screen_type_text, {
    constexpr uint32_t kThousand = 0x820336F0, kPerLetter = 0x8203AA48, kPerText = 0x8205875C, kLessPause = 0x82058760;
    constexpr uint32_t kMostLetters = 1024;
    const uint32_t screen = ctx.r3.u32, milliseconds = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 2304);
    Store32(home + 28, milliseconds);
    uint32_t time = milliseconds;

    // The terminal has other texts for each of the four difficulties
    const uint32_t difficulty = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1;
    const uint32_t texts
        = difficulty < 4 ? Load32(difficulty * 56 + TagData(Load32(Data(ctx, Load32(screen + 6792)))) + 548) : kNone;
    const auto GetLine = [&](uint32_t part, uint32_t text, uint32_t to)
    { return True(Call(ctx, base, terminal_text_get_line, texts, part, text, to)); };

    // The last text is over and there is a further one? Then it begins now, with the next picture
    if (Load8(screen + 6816) != 0 && texts != kNone)
    {
        const uint32_t next = Load16(screen + 6812) + 1;
        if (GetLine(0, Signed16(next), 0))
        {
            const uint32_t pictureOfNext = uint32_t(int32_t(Signed16(next) - 1) % 4 + 1);
            const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kGroup, Load32(kTerminalPictures + pictureOfNext * 4));
            if (picture != 0)
            {
                Call(ctx, base, widget_set_visible, picture, 1u);
                time = 0;
                Store32(home + 28, time);
                Store16(screen + 6812, next);
                Store8(screen + 6816, 0);
                Store16(screen + 6814, kNone);
                Store8(screen + 6809, 1);
                if (int16_t(next) > 2)
                {
                    ShowPart(ctx, base, screen, widgets::kText, menu::kErrorText0, 0u);
                }
            }
        }
    }

    // Text 0 (the messages when the terminal is switched on) has a place of its own; the others go around four places
    const uint32_t place = uint32_t(int32_t(SignedShort(screen + 6812) - 1) % 4 + 1);
    if (int32_t(place) > 0)
        Call(ctx, base, widget_set_visible, Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMain), 0u);
    const bool isAtLowerEdge = Load8(kTerminalKinds + place) != 0;
    const uint32_t textPart = Call(ctx, base, widget_find_child, screen, widgets::kText, Load32(kTerminalTexts + place * 4));
    if (textPart == 0 || texts == kNone)
        return 0;
    const bool isOver = Load8(screen + 6816) != 0;
    const uint32_t lineAt = frame.Address(32), whole = screen + 6824;
    Store16(lineAt, 0);
    if (isOver)
        return 0;

    // How long it takes until the line after this one comes, in milliseconds: less for later texts, and it changes with the length
    const auto GetPause = [&](uint32_t letters)
    {
        const uint32_t text = SignedShort(screen + 6812);
        double seconds = 0;
        if (text == 0)
            seconds = Real(kFirstPause);
        else
        {
            Store64(frame.Address(8), uint64_t(int64_t(int32_t(text))));
            seconds = -Single(Single(std::sqrt(Single(ToReal(text) * Real(kPerText)))) * Real(kLessPause) - Real(kLaterPause));
        }
        const uint32_t length = Call(ctx, base, ustrlen, letters);
        Store64(frame.Address(16), uint64_t(int64_t(int16_t(length))));
        ctx.f1.f64 = Single(Single(Single(double(int16_t(length))) * Real(kPerLetter)) * Real(kFullTurn));
        Call(ctx, base, math_sine);
        return Single(Single(Single(Single(ctx.f1.f64) * Real(kPauseChange) + Real(kOne)) * seconds) * Real(kThousand));
    };

    // The first time, only find out how many lines there are by now. The second time, put together the last ones of them, as many as the
    // screen has room for
    Store16(whole, 0);
    const uint32_t room = place != 0 ? 19 : 29;
    uint32_t lineCount = kNone, firstLine = kNone;
    bool isChanged = false;
    for (uint32_t pass = 0; pass < 2; ++pass)
    {
        if (!GetLine(0, Load16(screen + 6812), lineAt))
            continue;
        uint32_t length = Call(ctx, base, wide_text_get_length, lineAt);
        // Empty lines above, so that the text stands at the lower edge
        if (pass == 1 && isAtLowerEdge && lineCount != kNone)
            for (int32_t i = 0; i < int32_t(room - lineCount - 1); ++i)
                Call(ctx, base, wide_text_append, whole, kEmptyLine, kMostLetters);

        uint32_t timeLeft = time, part = 0, count = 0, from = lineAt;
        while (true)
        {
            // A "|n" ends the line. Put the end of the text there
            uint32_t end = 0;
            const int32_t last = int32_t(Signed16(length)) - 1;
            for (uint32_t at = from; int32_t(at - lineAt) >> 1 < last; at += 2)
                if (Load16(at) == '|' && Load16(at + 2) == 'n')
                {
                    Store16(at, 0);
                    end = at;
                    break;
                }
            if (firstLine != kNone && int32_t(count) >= int32_t(firstLine))
            {
                Call(ctx, base, wide_text_append, whole, from, kMostLetters);
                if (end != 0)
                    Call(ctx, base, wide_text_append, whole, kEmptyLine, kMostLetters);
            }
            const double pause = end != 0 ? GetPause(from) : Real(kZero);
            Store32(frame.Address(0), ToWhole(pause));
            timeLeft -= Load32(frame.Address(0));
            // The next line didn't come yet
            if (int32_t(timeLeft) < 0)
                break;
            // It is behind the "|n", or it is the next part of the text. Without both the text is over
            if (end != 0)
                from = end + 4;
            else if (GetLine(Signed16(part + 1), Load16(screen + 6812), lineAt))
            {
                length = Call(ctx, base, wide_text_get_length, lineAt);
                part = Signed16(part + 1);
                from = lineAt;
            }
            else
            {
                Store8(screen + 6816, 1);
                break;
            }
            count = Signed16(count + 1);
        }
        lineCount = count;
        firstLine = uint32_t(std::max(int32_t(count - room) + 1, 0));
        isChanged = true;
    }
    if (isChanged)
        CallMethod(ctx, base, textPart, 140, whole);
    return 0;
})

// Lets the text of a terminal's page come out of a mess of strange signs, from the front to the end.
//   In:  r3 the screen: {.., +6792 the terminal, .., +6817 (byte) the sound at the end was played, .., +6824 the text, .., +8872 the
//        disturbed text}
//        f1 share: how much of the text can be seen, 0 to 1
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824964C0, terminal_screen_disturb_text, {
    constexpr uint32_t kSigns = 0x827C8830, kSignCount = 23;  // signs that only the font of the terminals has, U+E033 to U+E055
    constexpr uint32_t kRandomToSign = 0x82058B84;            // 23 / 32767
    constexpr uint32_t kRandomToUnit = 0x8203E1CC;            // 1 / 32767
    constexpr uint32_t kEdge = 0x820586E0;                    // 250: over how many letters the change from the text to the signs goes
    constexpr uint32_t kLeastChance = 0x8319A55C, kMostChance = 0x827C8860;  // 0 and 0.9997
    constexpr uint32_t kOpenSeconds = 0x82032900, kEndSeconds = 0x82026484, kPerEndSecond = 0x82058648;  // 20, 1.5, 1 / 1.5
    constexpr uint32_t kOpeningMode = 2, kWasTold = 1 << 3;
    constexpr uint32_t kTerminal = 6792, kSoundPlayed = 6817;
    const double share = ctx.f1.f64;
    const uint32_t screen = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2432);
    const uint32_t text = screen + 6824, disturbed = screen + 8872, mixed = frame.Address(176);
    Call(ctx, base, wchar_string_copy_1024, mixed, text);
    const double nothing = Real(kZero), one = Real(kOne);

    // Marks the letters that must stay, one bit for each: "<color ...>" and "</color>" are commands, and nobody shall see them
    const auto MarkCommands = [&](uint32_t stays) {
        const uint32_t beginnings = frame.Address(0), ends = frame.Address(8);  // how the two commands begin, and how they end
        SetToZero(stays, 128);
        Store32(beginnings, kColorCommand);
        Store32(beginnings + 4, kColorEndCommand);
        Store32(ends, kCommandEnd);
        Store32(ends + 4, kNoText);
        for (uint32_t kind = 0; kind < 2; ++kind)
            for (uint32_t from = disturbed; from != 0;)
            {
                const uint32_t beginning = Load32(beginnings + kind * 4);
                const uint32_t found = Call(ctx, base, game_wcsstr, from, beginning);
                if (found == 0)
                    break;
                const uint32_t beginningLength = Call(ctx, base, ustrlen, beginning), end = Load32(ends + kind * 4);
                const uint32_t endLength = Call(ctx, base, ustrlen, end);
                const uint32_t first = Signed16(uint32_t(int32_t(found - disturbed) >> 1));
                uint32_t last = Signed16(beginningLength + first - 1);
                if (endLength != 0)
                {
                    const uint32_t endFound = Call(ctx, base, game_wcsstr, disturbed + (last + 1) * 2, end);
                    if (endFound == 0)
                        break;
                    last = Signed16(uint32_t(int32_t(endFound - disturbed) >> 1));
                }
                if (int32_t(first) >= int32_t(last))
                    break;
                for (uint32_t letter = first; int32_t(letter) <= int32_t(last); letter = Signed16(letter + 1))
                {
                    const uint32_t word = stays + uint32_t(int32_t(letter) >> 5) * 4;
                    Store32(word, Load32(word) | ShiftBit(letter & 31));
                }
                from = disturbed + (last + 1) * 2;
            }
    };
    // Writes one of the signs, by chance. (The very last random number would give one too many: then it tries again)
    const auto WriteSign = [&](uint32_t at) {
        while (true)
        {
            const uint32_t random = Call(ctx, base, game_rand);
            Store64(frame.Address(8), uint64_t(int64_t(int32_t(random))));
            const uint32_t sign = ToWhole(Single(ToReal(random) * Real(kRandomToSign)));
            Store64(frame.Address(0), uint64_t(int64_t(int32_t(sign))));
            if (int16_t(sign) < 0 || int16_t(sign) >= int32_t(kSignCount))
                continue;
            Store16(at, Load16(kSigns + Signed16(sign) * 2));
            return;
        }
    };
    // Makes the copy of the text in which signs stand for the letters
    const auto Disturb = [&] {
        Call(ctx, base, wchar_string_copy_1024, disturbed, text);
        const uint32_t stays = frame.Address(48);
        MarkCommands(stays);
        const uint32_t length = Call(ctx, base, wide_text_get_length, disturbed);
        for (uint32_t letter = 0; int32_t(letter) < int32_t(length); letter = Signed16(letter + 1))
        {
            const uint32_t at = disturbed + letter * 2, code = Load16(at);
            // "|n" is the end of a line: leave out both
            if (code == '|')
            {
                letter = Signed16(letter + 1);
                continue;
            }
            const bool isKept = (Load32(stays + uint32_t(int32_t(letter) >> 5) * 4) & ShiftBit(letter & 31)) != 0;
            if (!isKept && code >= 'A' && code <= 'z')
                WriteSign(at);
        }
    };

    // How likely it is that a letter can be seen already: the front of the text comes first, and there is no sharp edge
    const auto ChanceOf = [&](uint32_t letter, uint32_t length) {
        const double least = Real(kLeastChance), most = Real(kMostChance), letters = ToReal(length);
        const double edge = Single(Real(kEdge) / letters);  // as a part of the whole text
        const double edgeBegin = Single(Single(edge + one) * share - edge), perEdge = Single(one / edge);
        const double beyond = Single(Single(Single(double(int32_t(letter))) / letters) - edgeBegin);
        double chance = -Single(beyond * perEdge - one);
        chance = chance > least ? chance : least;
        return chance < most ? chance : most;
    };
    // How long the terminal still shows its first page. After 20 seconds it goes over to its story
    const auto SecondsLeft = [&](uint32_t terminal) {
        const uint32_t ticksInMode = SignedShort(terminal + 560), ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(0), ToWhole(Single(ToReal(ticksPerSecond) * Real(kOpenSeconds) + Real(kHalf))));
        const uint32_t ticksLeft = Load32(frame.Address(0)) - ticksInMode;
        Store64(frame.Address(24), uint64_t(int64_t(int32_t(ticksLeft))));
        return int32_t(ticksLeft) < 0 ? nothing : Single(Real(TlsSlot(ctx, kGameTime) + 8) * ToReal(ticksLeft));
    };
    const auto PlaySoundOnce = [&](uint32_t terminal) {
        if (Load8(screen + kSoundPlayed) != 0)
            return;
        if (const uint32_t sound = Load32(TagData(Load32(terminal)) + 476); sound != kNone)
        {
            // {.., +4 how loud, .., +76 and +80 no object, .., +96}
            const uint32_t start = frame.Address(48);
            StoreFloat(start + 4, one);
            Store32(start + 96, 0);
            Store8(start + 2, 0);
            Store16(start, 0);
            Store8(start + 3, 0);
            Store32(start + 8, 0);
            Store32(start + 80, kNone);
            Store32(start + 76, kNone);
            SetToZero(start + 84, 12);
            Call(ctx, base, sound_begin, sound, start);
        }
        Store8(screen + kSoundPlayed, 1);
    };

    if (share == nothing)  // at the beginning
        Disturb();

    // Now mix both: by chance, a letter of the text or the sign that stands there in the disturbed one
    const uint32_t length = Call(ctx, base, wide_text_get_length, mixed);
    if (int32_t(length) > 0)
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(length))));
    for (uint32_t letter = 0; int32_t(letter) < int32_t(length); letter = Signed16(letter + 1))
    {
        const uint32_t random = Call(ctx, base, game_rand);
        Store64(frame.Address(32), uint64_t(int64_t(int32_t(random))));
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(letter))));
        double chance = ChanceOf(letter, length);
        // In the last one and a half seconds of the first page the signs come back, with a sound
        const uint32_t terminal = Data(ctx, Load32(screen + kTerminal));
        if (Load16(terminal + 558) == kOpeningMode && (Load16(terminal + 552) & kWasTold) == 0)
            if (const double secondsLeft = SecondsLeft(terminal); secondsLeft < Real(kEndSeconds))
            {
                PlaySoundOnce(terminal);
                const double part = Single(Single(Real(kEndSeconds) - secondsLeft) * Real(kPerEndSecond));
                const double limit = -Single(part * part - one);
                if (chance > limit)
                    chance = limit;
            }
        if (Single(ToReal(random) * Real(kRandomToUnit)) > chance)
            Store16(mixed + letter * 2, Load16(disturbed + letter * 2));
    }

    // Show the mixed text
    const uint32_t mainText = Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMain);
    if (mainText != 0)
        CallMethod(ctx, base, mainText, 140, mixed);
    return 0;
})

// Changes what a terminal shows: nothing, its pages, or its story, and which buttons, marks and pictures belong to it.
//   In:  r3 the screen: {.., +6796, +6800 what it shows, +6804, .., +6809 .. +6816 where the text stands}
//        r4 mode: what it shall show
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82496C30, terminal_screen_set_mode, {
    enum { kOff = 0, kOpeningPage = 1, kStory = 2, kSecondPage = 3 };
    constexpr uint32_t kFilmCount = 8, kPictureCount = 5, kButtonCount = 3, kMarkCount = 10;
    constexpr uint32_t kMarksOfSecondPage = 0x3F8;  // all without the first three
    const uint32_t screen = ctx.r3.u32, mode = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (Load32(screen + 6800) == mode)
        return screen;

    // The terminal has other contents for each of the four difficulties
    const uint32_t difficulty = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1;
    const uint32_t contents = difficulty < 4 ? difficulty * 56 + TagData(Load32(Data(ctx, Load32(screen + 6792)))) + 496 : 0;
    Store32(screen + 6800, mode);
    Store16(screen + 6796, 0);
    Store16(screen + 6804, 0);
    Call(ctx, base, terminal_show_page, screen, 0u);

    const bool hasPage = mode == kOpeningPage || mode == kSecondPage, hasStory = mode != kOff && !hasPage;
    if (hasStory)
    {
        // The story begins with its first text
        Store8(screen + 6816, 0);
        Store16(screen + 6812, 0);
        Store8(screen + 6809, 1);
        Store16(screen + 6814, kNone);
    }
    else if (hasPage)
    {
        // The text of the page comes after one second
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(0), ToWhole(Single(ToReal(ticksPerSecond) + Real(kHalf))));
        Store16(screen + 6810, Load32(frame.Address(0)));
    }

    // Shows or hides a part of the screen, if there is one with this name
    const auto Show = [&](uint32_t kind, uint32_t name, bool isShown)
    {
        const uint32_t part = Call(ctx, base, widget_find_child, screen, kind, name);
        return part != 0 ? Call(ctx, base, widget_set_visible, part, isShown ? 1u : 0u) : part;
    };
    Call(ctx, base, widget_set_visible, Call(ctx, base, widget_find_child, screen, widgets::kText, menu::kMain), hasStory ? 1u : 0u);
    if (mode != kStory)
    {
        // Which buttons and marks the page has: a bit for each
        uint32_t bits = 0;
        const uint32_t startIcon = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kStartIcon);
        if (hasPage && contents != 0)
            bits = SignedShort(contents + (mode == kOpeningPage ? 32 : 34));
        if (startIcon != 0)
            Call(ctx, base, widget_set_visible, startIcon, hasPage ? 1u : 0u);
        for (uint32_t i = 0; i < kButtonCount; ++i)
            Show(3, Load32(kTerminalButtons + i * 4), (ShiftBit(i) & bits) != 0);
        const uint32_t marks = mode == kOpeningPage ? bits : bits & kMarksOfSecondPage;
        for (uint32_t i = 0; i < kMarkCount; ++i)
            Show(1, Load32(kTerminalMarks + i * 4), (ShiftBit(i) & marks) != 0);
    }
    // The story begins with its first picture; without it all pictures go away
    uint32_t last = 0;
    if (hasStory)
        last = Show(3, menu::kErrorWindow0, true);
    else
    {
        for (uint32_t i = 0; i < kPictureCount; ++i)
            last = Show(3, Load32(kTerminalPictures + i * 4), false);
    }
    if (contents == 0)
        return last;

    // Each page can have one of eight films in the background. The story keeps the one that runs
    const uint32_t film = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kTerminalsImages);
    if (film == 0)
        return 0;
    const uint32_t number = hasPage ? SignedShort(contents + (mode == kOpeningPage ? 36 : 38)) : kNone;
    last = film;
    if (mode != kStory && number == kNone)
        last = Call(ctx, base, widget_set_visible, film, 0u);
    if (number >= kFilmCount)
        return last;
    Call(ctx, base, csstrncpy, film + 596, Load32(kTerminalFilms + number * 4), 256u);
    Store8(film + 588, 0);
    Store32(film + 592, 0);
    return Call(ctx, base, widget_set_visible, film, 1u);
})

// Opens another page of the pause menu, and remembers the page before with the line that was chosen, for the way back.
//   In:  r3 the screen: {.., +6912 how many pages before, +6916 the pages, 8 bytes each, .., +6980 the page now}
//        r4 the page
//        r5 isFirst: 1 = there is no way back from it
//        r6 reason: and r7: only handed on
//        f1 fraction1Given: only handed on
//        f2 fraction2Given: only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82498698, pause_menu_go_to_page, {
    const double fraction2Given = ctx.f2.f64;
    const double fraction1Given = ctx.f1.f64;
    const uint32_t screen = ctx.r3.u32, page = ctx.r4.u32, isFirst = ctx.r5.u32, reason = ctx.r6.u32, fifth = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kPageNow = 6980, kMostPages = 8;
    const uint32_t pages = screen + 6912;  // {how many pages before, then for each: +4 the page, +8 the line that was chosen in it}
    const uint32_t oldName = Load32(screen + kPageNow);
    // The page that is open now, if there is one
    const uint32_t old = oldName != kNone ? Call(ctx, base, widget_find_child, screen, widgets::kScreen, oldName) : 0;
    if (int32_t(Load32(pages)) >= int32_t(kMostPages) || page == Load32(screen + kPageNow))
        return oldName != kNone ? old : screen;
    // Which line of its list has the light?
    const auto ChosenLine = [&]() -> uint32_t {
        const uint32_t focused = old != 0 && Load8(old + 220) == 0 ? Load32(old + 216) : 0;
        if (focused == 0)
            return kNone;
        const uint32_t list = Load32(focused + 8) == widgets::kLine ? focused : Call(ctx, base, widget_find_list, focused);
        if (list == 0)
            return kNone;
        ctx.f1.f64 = fraction1Given;
        ctx.f2.f64 = fraction2Given;
        return CallMethod(ctx, base, list, 20, 0u, 0u, reason, fifth, kNone, kNone);
    };
    if (True(isFirst))
        Store32(pages, 0);  // no way back: forget the pages before
    else if (const uint32_t count = Load32(pages); int32_t(count) > 0)
        Store32(pages + count * 8, ChosenLine());
    const uint32_t count = Load32(pages);
    Store32(pages, count + 1);
    Store32(pages + count * 8 + 4, page);
    Store32(pages + count * 8 + 8, kNone);
    ctx.f1.f64 = fraction1Given;
    ctx.f2.f64 = fraction2Given;
    return Call(ctx, base, pause_menu_open_page, screen, page, reason, kNone, kNone);
})

// Opens the page with a player's record in the main menu; while a game runs, a message tells that it isn't possible.
//   In:  r3 controller: who wants to see it
//        r4 user: to r6: only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82498EF0, service_record_open, {
    const uint32_t controller = ctx.r3.u32, user = ctx.r4.u32, third = ctx.r5.u32, state = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Does a game run, and is it the one of the main menu (3)?
    const uint32_t isInGame = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    if (True(isInGame) && Load32(TlsSlot(ctx, kGame) + 16) == 3)
    {
        // Whose record: {+16 which page and which line, +24 to +76 nobody in particular}
        Store32(frame.Address(24), kNone);
        Store32(frame.Address(28), kNone);
        Store32(frame.Address(32), kNone);
        Store32(frame.Address(36), kNone);
        Store32(frame.Address(40), kNone);
        Store32(frame.Address(44), kNone);
        Store32(frame.Address(48), kNone);
        Store32(frame.Address(52), kNone);
        Store32(frame.Address(56), kNone);
        Store32(frame.Address(60), kNone);
        Store32(frame.Address(64), kNone);
        Store32(frame.Address(68), kNone);
        Store32(frame.Address(72), kNone);
        Store32(frame.Address(76), kNone);
        Store32(kMapToLight, kNone);
        Store64(frame.Address(16), uint64_t(menu::kStartMenuHqServiceRecord) << 32 | kNone);
        return Call(ctx, base, pause_menu_open_2, controller, user, third, state, frame.Address(16), 1u, 1u);
    }
    // Another game runs: only a message
    Call(ctx, base, player_message_show, kPlayerMessages, alerts::kGuideCanNotViewHqServiceRecordInGame, 0u, 0u, controller, 0u, 1u);
    return 0;
})

// Prepares the list with the rules of the lobby: lines that don't fit to the way in which the players come together are taken out.
//   In:  r3 the list
//        r4 the game: {.., +170 how the teams are made, +172 further}
//        r5 third: only handed on
//        r6 fourth: only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82499740, squad_rules_list_begin, {
    enum { kCampaign = 0, kFoundMatch = 1, kOwnMatch = 2, kMapEditor = 3, kFilm = 4 };
    constexpr uint32_t kMatchRuns = 3;
    // The twelve kinds of lines, each with a heading and a text
    enum { kLevel = 3, kDifficulty, kFilmName, kPlaylist, kTimeLeft, kScoreToWin, kBestScore, kKindOfGame, kRules, kMap, kChangedMap, kTeams };
    struct Line { uint32_t kind, heading, text; };
    constexpr Line kLines[] = {
        { kLevel, menu::kLevelHeading, menu::kLevelInfo },
        { kDifficulty, menu::kDifficultyHeading, menu::kDifficultyInfo },
        { kFilmName, menu::kFilmHeading, menu::kFilmInfo },
        { kPlaylist, menu::kPlaylistHeading, menu::kPlaylistInfo },
        { kTimeLeft, menu::kTimeRemainingHeading, menu::kTimeRemainingInfo },
        { kScoreToWin, menu::kScoreToWinHeading, menu::kScoreToWinInfo },
        { kBestScore, menu::kLeadingScoreHeading, menu::kLeadingScoreInfo },
        { kKindOfGame, menu::kGameHeading, menu::kGameInfo },
        { kRules, menu::kGameVariantHeading, menu::kGameVariantInfo },
        { kMap, menu::kMapHeading, menu::kMapInfo },
        { kChangedMap, menu::kMapVariantHeading, menu::kMapVariantInfo },
        { kTeams, menu::kTeamsHeading, menu::kTeamsInfo },
    };
    const uint32_t list = ctx.r3.u32, game = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t wayOfPlaying = SignedShort(game + 170);
    const bool runs = Load16(game + 172) == kMatchRuns;

    // A byte for each kind of line: 1 = it stays
    const uint32_t stays = frame.Address(0);
    SetToZero(stays, 12);
    Store16(stays + 12, 0);
    Store8(stays + 14, 0);
    const auto Keep = [&](std::initializer_list<uint32_t> kinds)
    {
        for (const uint32_t kind : kinds)
            Store8(stays + kind, 1);
    };
    switch (wayOfPlaying)
    {
    // Which lines fit to this way of playing? Some only make sense while a match runs
    case kCampaign:
        Keep({ kLevel, kDifficulty });
        break;
    case kFoundMatch:
        if (runs)
            Keep({ kTimeLeft, kScoreToWin, kBestScore });
        // (the playlist decides about everything else)
        Keep({ kPlaylist });
        break;
    case kOwnMatch:
        if (runs)
            Keep({ kTimeLeft, kScoreToWin, kBestScore, kTeams });
        Keep({ kKindOfGame, kRules, kMap, kChangedMap });
        break;
    case kMapEditor:
        Keep({ kMap, kChangedMap });
        break;
    case kFilm:
        Keep({ kFilmName });
        break;
    default:
        break;
    }

    // Fill the list, and take out the lines whose byte is 0
    uint32_t answer = CallMethod(ctx, base, list, 92, game, third, fourth, 0u, 0u, wayOfPlaying);
    for (const Line& line : kLines)
        if (Load8(stays + line.kind) == 0)
        {
            CallMethod(ctx, base, list, 96, names::kName, line.heading);
            answer = CallMethod(ctx, base, list, 96, names::kValue, line.text);
        }
    return answer;
})

// Takes the page of the squad apart, and gives its memory back if that is wanted. A request that still runs is stopped.
//   In:  r3 screen: the page
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the page
// (name unconfirmed)
H3_REPLACE_INT(82499C08, squad_page_delete, {
    const uint32_t screen = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t requestState = Load16(screen + 16222);
    Store32(screen + 16216, kPlaceSearchFunctions);
    // 1 to 3: the request still runs
    if (int16_t(requestState) == 1 || int16_t(requestState) == 2 || int16_t(requestState) == 3)
    {
        const uint32_t request = screen + 0x3F58;
        Call(ctx, base, system_task_cancel, request);
    }
    // From now on it is only a screen; that takes its parts away
    Store32(screen, kScreenFunctions);
    Call(ctx, base, menu_delete_parts, screen);
    if ((options & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, screen);
    }
    return screen;
})

// Shows the figure and the colors of the player who is chosen on the page of the squad.
//   In:  r3 screen: the page
//        r4 only handed on
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8249A2E0, squad_page_update_looks, {
    const uint32_t screen = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, widget_refresh_inside, screen, second);
    const uint32_t picture = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kConnectionQuality);
    const uint32_t player = Load32(screen + 6792);
    // How good the connection is, is shown only in a session with others
    if (picture != 0 && Load32(screen + 6824) != 2)
        Call(ctx, base, widget_set_visible, picture, 0u);
    else if (picture != 0)
    {
        // The picture changes in steps.
        const uint32_t definition = TagData(Load32(picture + 264));
        uint32_t pictureCount = 0;
        if (definition != 0)
        {
            const uint32_t countOfTag = Load32(definition + 84) != 0 ? Load32(Load32(definition + 88) + 52) : Load32(definition + 96);
            pictureCount = Signed16(countOfTag);
        }
        const uint32_t wanted = SignedShort(screen + 6976);
        const uint32_t lastPicture = pictureCount - 1;
        Store16(frame.Address(0), Signed16(lastPicture));
        const uint32_t wantedAt = screen + 6976;
        // Not further than the last picture that there is.
        const uint32_t smallerAt = int32_t(wanted) > int16_t(lastPicture) ? frame.Address(0) : wantedAt;
        // How good the connection is: the picture with this number
        Store32(picture + 204, SignedShort(smallerAt));
    }
    const uint32_t playerOffset = player * 280;
    const uint32_t game = screen + 6824;
    const uint32_t playerEntry = playerOffset + game;
    // In the color of the player
    const uint32_t color = Load8(playerEntry + 337);
    const uint32_t colorPart = Call(ctx, base, widget_find_child, screen, widgets::kPicture, menu::kBaseColor);
    return Call(ctx, base, widget_color_apply, colorPart, Signed8(color), 0u);
})

// Handles a button on the page of the squad: moves between the two lists, and opens the page of a player.
//   In:  r3 screen: the page
//        r4 the event: {.., +16 the user, .., +24 what, +28 which button}
//   Out: r3 = 1 if it was handled
// (name unconfirmed)
H3_REPLACE_INT(8249A710, squad_page_handle_event, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32;
    constexpr uint32_t kShowsSquad = 2, kUserBytes = 2512, kPlayerBytes = 280, kLooksBytes = 272, kTaskBytes = 360;
    constexpr uint32_t kInMainMenu = 3;  // the kind of the running game
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Which of the page's two lists has the light?
    uint32_t focusedList = 0;
    if (Load8(screen + 220) == 0)
        if (const uint32_t focused = Load32(screen + 216); focused != 0 && Load32(focused + 8) == widgets::kLine)
            focusedList = Call(ctx, base, widget_find_own_list, focused);
    const uint32_t actionList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kGameDetailsMenu);
    const uint32_t playerList = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kRoster);
    const uint32_t input = Load32(event + menu_events::kInput);
    const auto GoTo = [&](uint32_t list) {
        Call(ctx, base, list_go_to_data_line, screen, list, Call(ctx, base, menu_list_get_data_line, list), 1u, 0u);
        return 1u;
    };
    // To the left: from the players to the actions. To the right: back again
    if (input == menu_events::kLeft && focusedList == playerList)
        return GoTo(actionList);
    if (input == menu_events::kRight && focusedList == actionList && Load32(screen + 6824) == kShowsSquad)
        return GoTo(playerList);
    if (input == menu_events::kButtonPressed && Load32(event + menu_events::kButton) == menu_events::kA && focusedList == playerList)
    {
        // A on a player: show them on a page of its own. +7120 is the first player {who it is, 8 bytes, +8 how they look, ..}
        const uint32_t account = frame.Address(0), players = screen + 7120;
        const uint32_t who = players + Call(ctx, base, menu_list_get_data_line, playerList) * kPlayerBytes;
        const uint32_t looks = players + Call(ctx, base, menu_list_get_data_line, playerList) * kPlayerBytes + 8;
        Call(ctx, base, controller_get_account_number, kConsoleUsers + Load32(event + menu_events::kController) * kUserBytes, account);
        if (const uint32_t task = Call(ctx, base, menu_memory_allocate, kTaskBytes); task != 0)
        {
            const uint32_t page = Load32(TlsSlot(ctx, kGame) + 16) == kInMainMenu ? menu::kPlayerSelect : menu::kScoreboardPlayerSelect;
            const uint32_t name = Load32(screen + 64), controller = Load32(event + menu_events::kController);
            Call(ctx, base, screen_request_construct, task, page, controller, Call(ctx, base, screen_get_window, screen), name);
            // The request takes along who asks, who it is about, and what they look like
            Store64(task + 60, Load64(account));
            Store32(task, kPlayerTaskFunctions);
            CopyBytes(task + 68, who, 8);
            Call(ctx, base, memory_copy, task + 80, looks, kLooksBytes);
            Store8(task + 353, 0);
            Store8(task + 352, 1);
            Store32(task + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, task);
            return 1;
        }
    }
    return Call(ctx, base, screen_press_button, screen, event);
})

// Does what the chosen line of the page of the squad says: join, ask for an invitation, or show the player's card.
//   In:  r3 screen: the page
//        r4 the event: {.., +16 the user}
//        r5 listName: the name of the list
//        r6 listPart: the list
//        r7 data: its data
//        r8 only handed on
//   Out: r3 = 1 if something was done
// (name unconfirmed)
H3_REPLACE_INT(8249A970, squad_page_press_line, {
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, listPart = ctx.r6.u32, data = ctx.r7.u32, sixth = ctx.r8.u32;
    // In the page: which player is chosen, the players, and the question to the console to invite somebody
    constexpr uint32_t kChosen = 6792, kPlayers = 7192, kPlayerBytes = 280, kHowMany = 7116, kSession = 6824, kInvitation = 16216;
    constexpr uint32_t kGetLine = 20, kGetValue = 52, kReplaceOld = 96, kReplaceNew = 104, kClose = 192;  // functions of lists and pages
    constexpr int32_t kMostPlayers = 16;
    constexpr uint32_t kUserBytes = 2512, kAllUsers = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t chosen = frame.Address(0), accountAt = frame.Address(8);
    const uint64_t account = Load64(screen + kPlayers + Load32(screen + kChosen) * kPlayerBytes);
    Store32(chosen, kNone);
    if (listName != menu::kGameDetailsMenu)
        return 0;
    const uint32_t line = CallMethod(ctx, base, listPart, kGetLine, event, listName, listPart, data, sixth, kNone);
    if (!True(CallMethod(ctx, base, data, kGetValue, line, menu::kOptionsList, chosen)))
        return 0;
    const uint32_t user = Load32(event + menu_events::kController);
    switch (Load32(chosen))
    {
    case menu::kOptionJoin:
        // Join, if there is room; otherwise only a sound
        if (const uint32_t session = Load32(screen + kSession); Short(screen + kHowMany) < kMostPlayers && session != 0)
        {
            Call(ctx, base, lobby_join_game, 0u, session, screen + 6902, screen + 6910, screen + 6946);
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        }
        else
            Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
        return 1;
    case menu::kOptionInvite:
    {
        // {.., +6 (2 bytes) 1 to 3 while it is on its way, +8 which user asks, .., +16 the account, +24 (2 bytes)}
        const uint32_t invitation = screen + kInvitation;
        if (const int32_t state = Short(invitation + 6); state >= 1 && state <= 3)
            return 1;
        constexpr uint32_t kEmpty = 28;  // a function of it
        CallMethod(ctx, base, invitation, kEmpty);
        Store64(invitation + 16, account);
        Store32(invitation + 8, user);
        Store16(invitation + 24, 0);
        Call(ctx, base, shared_places_add, invitation);
        // Another line stands there now, which can't be used
        CallMethod(ctx, base, data, kReplaceOld, names::kName, menu::kOptionInvite);
        CallMethod(ctx, base, data, kReplaceNew, names::kName, menu::kOptionCantinvite);
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kToastInviteSent, 0u, 0u, kAllUsers, 0u, 0u);
        return 1;
    }
    case menu::kOptionMessage:
        // The console's own page for writing to this player
        Store64(accountAt, account);
        if (True(Call(ctx, base, local_user_is_online, kConsoleUsers + user * kUserBytes)))
            Call(ctx, base, XShowMessageComposeUI, user, accountAt, 1u, 0u);
        return 1;
    default:
        return 0;
    }
})

// Chooses by chance how something shakes: two times and a direction.
//   In:  r3 values: where to put them: {time 1, time 2, direction x, y}
// (name unconfirmed)
H3_REPLACE_INT(824A0190, shaking_values_choose, {
    const uint32_t values = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Random numbers from 0 to 1 of this thread's own; they don't change the game
    const auto Next = [] { return NextRandomUnit(LocalRandomSeed()); };
    const double zero = Real(kZero);
    StoreFloat(values, Next());
    StoreFloat(values + 4, Next());
    // Try until the direction has a length; then make it 1 long
    double length = zero;
    do
    {
        StoreFloat(values + 8, Next());
        StoreFloat(values + 12, Next());
        const double x = Real(values + 8), y = Real(values + 12);
        length = Single(std::sqrt(Single(x * x + Single(y * y))));
        if (std::fabs(length) < Real(kAlmostNothing2))
        {
            length = zero;
            continue;
        }
        const double factor = Single(Real(kOne) / length);
        StoreFloat(values + 8, Single(x * factor));
        StoreFloat(values + 12, Single(y * factor));
    } while (length == zero);
    for (uint32_t i = 8; i <= 12; i += 4)
        StoreFloat(values + i, Single(Real(values + i) * Real(kDiagonal)));
    return ctx.r3.u32;
})

// Takes a stored list apart, and gives its memory back if that is wanted.
//   In:  r3 the list
//        r4 options: bit 0 = give the memory back
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824A0D38, stored_list_delete, {
    const uint32_t list = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, stored_list_end, list);
    // The memory of the list itself
    if ((options & 1) != 0 && list != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, list);
    }
    return list;
})

// Prepares a stored list with a table of its own for 101 lines.
//   In:  r3 the list: {.., +8 the table}
//        r4 name: its name
//   Out: r3 = 1 if there was enough memory
// (name unconfirmed)
H3_REPLACE_INT(824A0FF8, stored_list_begin_with_table, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The memory of the menus belongs to one thread at a time
    Call(ctx, base, lock_take, 19u);
    const uint32_t table = Call(ctx, base, data_make, kStoredListName, 101u, 4u, 0u, kStoredListMemory);
    Add(base, kMenuMemoryLockDepth, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kMenuMemoryLock);
    Store32(list + 8, table);
    if (table != 0)
        return Call(ctx, base, stored_list_begin, list, name);
    return 0;
})

// Writes a plain text for a line of a stored list.
//   In:  r3 the list: {.., +8 the table}
//        r4 line: the line's handle
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is such a line
// (name unconfirmed)
H3_REPLACE_INT(824A10F0, stored_list_get_line_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Load32(list + 8);
    if (table == 0)
        return 0;
    // Is there still a line with this handle?
    const uint32_t entry = Call(ctx, base, datum_try_and_get, table, line);
    if (entry != 0)
    {
        Call(ctx, base, wide_text_print_1024, textAt, kLineFormat, kLineName, uint32_t(uint16_t(line)));
        return 1;
    }
    return 0;
})

// Gives the text of a line of a list whose lines have texts of their own.
//   In:  r3 the list
//        r4 line: which line
//        r5 name: which of its texts
//        r6 textAt: where to put the text
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824A1540, data_list_get_text, {
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32, textAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // What the list knows about the line, 40 bytes: {.., +12 how many texts, +16 the texts}
    const uint32_t isKnown = CallMethod(ctx, base, list, 40, line, frame.Address(0), 40u);
    if (!True(isKnown))
        return 0;
    const uint32_t count = Load32(frame.Address(12));
    if (int32_t(count) <= 0)
        return 0;
    uint32_t entryAt = Load32(frame.Address(16));
    // The texts: 36 bytes each {its name, +4 the text, 16 letters}
    for (uint32_t entry = 0; int32_t(entry) < int32_t(count); ++entry)
    {
        if (Load32(entryAt) == name)
        {
            Call(ctx, base, wide_text_print_1024, textAt, kPlainFormat, entryAt + 4);
            return 1;
        }
        entryAt = entryAt + 36;
    }
    return 0;
})
