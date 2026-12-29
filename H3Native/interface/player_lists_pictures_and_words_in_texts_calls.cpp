// Functions for menus: the list of players and its signs, pictures from files and from the internet, drawing texts, words that are
// filled into texts, and the choices of the lobby for matches.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "interface/widget_kinds.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/string_names.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(820952D8, menu_session_find);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(8218A350, text_get_size);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A1CF0, map_get_progress);
H3_GAME_FUNCTION(821AB068, wide_string_to_upper);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BF968, string_list_get_text);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(82206CE0, team_get_points_of_match_or_round);
H3_GAME_FUNCTION(82206D98, player_get_total_score);
H3_GAME_FUNCTION(822078F8, team_get_place);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82283260, content_open_file_on_storage);
H3_GAME_FUNCTION(82283548, stored_files_note_level);
H3_GAME_FUNCTION(8229A978, place_get_text);
H3_GAME_FUNCTION(8229AA38, engine_get_result_text);
H3_GAME_FUNCTION(8229E388, leaders_get_player_place);
H3_GAME_FUNCTION(8229E418, leaders_get_team_place);
H3_GAME_FUNCTION(822FE5D8, player_name_get_message);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823B2DB8, network_get_connection);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(823C0510, network_player_is_muted_here);
H3_GAME_FUNCTION(823C0DF8, controller_may_speak_to_player);
H3_GAME_FUNCTION(823C0E60, network_peer_is_usable);
H3_GAME_FUNCTION(8246B7D8, session_get_countdown_seconds);
H3_GAME_FUNCTION(8246BEB0, network_session_get_player_unit);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C470, network_session_has_player);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8246DAD8, life_cycle_game_is_running);
H3_GAME_FUNCTION(8246DED8, session_find_player_who_stays);
H3_GAME_FUNCTION(82479060, report_get_number_for_user);
H3_GAME_FUNCTION(82484D20, wide_text_print_1024);
H3_GAME_FUNCTION(82484F88, menu_memory_free);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(82489A40, widget_get_controller);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(8248E268, roster_add_line);
H3_GAME_FUNCTION(8248ECD8, player_get_voice_sign);
H3_GAME_FUNCTION(82490F48, roster_can_show_teams);
H3_GAME_FUNCTION(82491F68, picture_widget_drop);
H3_GAME_FUNCTION(82492608, picture_widget_get_size);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(824A6450, dynamic_picture_new);
H3_GAME_FUNCTION(824A64E8, dynamic_picture_unpack);
H3_GAME_FUNCTION(824A65E0, dynamic_picture_release);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::menu_pages;
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPerKilobyte = 0x82000978;  // 0.0009765625: 1 divided by 1024
    constexpr uint32_t kNumberFormat = 0x82000C80;  // how a number is written
    constexpr uint32_t kHundred = 0x82022BA4;  // 100
    constexpr uint32_t kDrawerFunctions = 0x8204AE58;  // the functions of what draws the text
    constexpr uint32_t kTimeFormat = 0x8204FD20;  // how minutes and seconds are written
    constexpr uint32_t kNoTimeText = 0x8204FD30;  // what is shown without a game
    constexpr uint32_t kFractionFormat = 0x8204FD48;  // how a number with digits behind the point is written
    constexpr uint32_t kNoText = 0x820587A8;  // an empty text
    constexpr uint32_t kNoWaitText = 0x82084F90;  // tells for what is waited
    constexpr uint32_t kCompareByPoints = 0x8248F2B8;  // compares two lines by their points
    constexpr uint32_t kPictureDone = 0x82492BA8;  // the function that is called when the picture is there
    constexpr uint32_t kVoiceBits = 0x82809F3E;  // bits for each of them
    constexpr uint32_t kMapName = 0x83143342;  // the name of the map that was shown last
}

namespace
{
    // The number of the round's or match's rules, 1 to 10, if such a game runs. Otherwise there are no places and points
    bool HasEngine(PPCContext& ctx)
    {
        return EngineOfMatch(ctx) != 0;
    }

    // A line of the list of players, before it is added
    struct RosterLine
    {
        uint32_t isTeam;       // 0 a player, 1 a team
        uint32_t player;       // the player in the game, or kNone
        uint32_t member;       // the player in the session, or kNone
        uint32_t looks;        // 30 bytes: {.., +1 the color, .., +22 the service tag}
        uint32_t name;         // the address of the name
        uint32_t tag;          // the address of the service tag
        uint32_t color;        // the player's own color, or kNone
        uint32_t team;         // kNone in a lobby
        uint32_t hasTeams;     // whether the game has teams
        uint32_t controller;   // at which controller of this console the player sits, or kNone
        uint32_t voiceSign;    // see player_get_voice_sign
        uint32_t connection;   // how good the connection is, or kNone
        uint32_t isDead;       // is out of the game, without a new life
        uint32_t hasLeft;      // isn't in the game any more
    };

    // `frame`: the stack of the function that adds it. Most of the numbers go over the stack
    void AddLine(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t list, const RosterLine& line)
    {
        Store32(frame.Address(4), line.team);
        Store8(frame.Address(15), line.hasTeams);
        Store32(frame.Address(20), line.controller);
        Store32(frame.Address(28), line.voiceSign);
        Store32(frame.Address(36), line.connection);
        Store32(frame.Address(44), frame.Address(144));   // the text of the place, "1st"
        Store32(frame.Address(52), frame.Address(656));   // the points of the match
        Store32(frame.Address(60), frame.Address(1168));  // the points of the round
        Store8(frame.Address(71), line.isDead);
        Store8(frame.Address(79), line.hasLeft);
        Call(ctx, base, roster_add_line, list, line.isTeam, line.player, line.member, line.looks, line.name, line.tag, line.color);
    }
}

// Collects the lines for the list of players: from the lobby, or from the game that runs, there with the teams too, and sorts them.
//   In:  r3 list: the list {.., +272 the lines, 552 bytes each, .., +14072 how many}
//        r4 isLobby: 1: the players of the lobby
//        r5 wantsPlaces: 1: with the places and points, and lines for the teams as well
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8248E488, roster_collect_lines, {
    constexpr uint32_t kCompareByName = 0x8248F4C8, kLines = 272, kLineBytes = 552, kMostLines = 25, kLineCount = 14072;
    constexpr uint32_t kSessionState = 424440, kFirstStateOfMatch = 4, kStatesOfMatch = 6;  // the states 4 to 9 of a session
    constexpr uint32_t kPlayers16 = 16, kTeams = 8, kLooks = 112, kName = 280, kTeam = 312;  // the last three: of a player in the game
    constexpr uint32_t kHasLeft = 2, kIsNotInPlay = 8;                                       // bits of a player in the game
    const uint32_t list = ctx.r3.u32;
    const bool isLobby = True(ctx.r4.u32), wantsPlaces = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 2352);
    const uint32_t placeText = frame.Address(144), allPointsText = frame.Address(656), roundPointsText = frame.Address(1168);
    // (The original keeps these numbers on its stack)
    Store32(frame.Address(92), wantsPlaces ? 1 : 0);
    const bool showsTeams = wantsPlaces && True(Call(ctx, base, engine_has_teams));
    Store32(frame.Address(80), 0);
    Store32(frame.Address(100), kNoText);
    Call(ctx, base, wide_string_copy_256, placeText, kNoText);
    Call(ctx, base, wide_string_copy_256, allPointsText, kNoText);
    Call(ctx, base, wide_string_copy_256, roundPointsText, kNoText);
    Store32(list + kLineCount, 0);
    Store32(frame.Address(96), list + kLines);
    Call(ctx, base, memory_fill, list + kLines, 0u, kMostLines * kLineBytes);
    Store32(frame.Address(104), isLobby ? 1 : 0);
    Store32(frame.Address(84), kGameEngines);
    const auto ControllerOf = [&](uint32_t member) {
        return True(Call(ctx, base, squad_player_is_at_host, member)) ? Call(ctx, base, network_session_get_player_unit, member) : kNone;
    };

    // In the lobby: one line for each of up to 16 players
    const auto AddPlayersOfLobby = [&] {
        for (uint32_t member = 0; member < kPlayers16; ++member)
        {
            if (!True(Call(ctx, base, network_session_has_player, member)))
                continue;
            const uint32_t player = Call(ctx, base, network_session_get_player, member), looks = player + 32;
            if (Load32(player + 232) == kNone)
                continue;
            RosterLine line{0, kNone, member, looks, player + 200, looks + 22, 0, kNone, 0, kNone, 0, kNone, 0, 0};
            line.connection = Call(ctx, base, report_get_number_for_user, member);
            line.controller = ControllerOf(member);
            line.color = Signed8(Load8(looks + 1));
            line.voiceSign = Call(ctx, base, player_get_voice_sign, list, member);
            AddLine(ctx, base, frame, list, line);
        }
    };
    // In a game: one line for each player who has a team
    const auto AddPlayersOfGame = [&] {
        const uint32_t search = frame.Address(116), playerAt = frame.Address(112), handleAt = search + 4, sessionAt = frame.Address(88);
        const auto NextPlayer = [&] {
            const uint32_t player = Call(ctx, base, data_iterator_next, search);
            Store32(playerAt, player);
            return player;
        };
        // Is the match over, so that the places of the whole match count instead of those of the round?
        const auto IsMatchOver = [&] {
            return Load8(TlsSlot(ctx, kGame) + 63528) != 0 && Load8(Call(ctx, base, game_engine_get_state) + 1032) != 0 ? 1u : 0u;
        };
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
        {
            // Which player of the session is it? Only while the session is in a match
            Store32(sessionAt, 0);
            const bool hasSession = True(Call(ctx, base, menu_session_find, sessionAt));
            const uint32_t session = Load32(sessionAt);
            uint32_t member = kNone;
            if (hasSession && Load32(session + kSessionState) - kFirstStateOfMatch < kStatesOfMatch)
                member = Call(ctx, base, session_find_player_who_stays, player + 8, session);
            const uint32_t team = Load32(player + kTeam);
            if (team == kNone)
                continue;
            // Out of the game: no body, in a game that goes on, in a round without new lives
            const bool isDead = (Load32(player + 4) & kIsNotInPlay) == 0 && Load32(player + 40) == kNone && True(Call(ctx, base, game_in_progress))
                && Load8(TlsSlot(ctx, kGame) + 63528) == 0 && !True(Call(ctx, base, simulation_is_not_in_step))
                && True(Call(ctx, base, engine_round_counts));
            const uint32_t handle = Load32(handleAt);
            if (wantsPlaces)
            {
                // The place counts double, so that players who are equal can stand between two places
                uint32_t place = 0;
                if (HasEngine(ctx))
                    place = showsTeams ? Call(ctx, base, leaders_get_team_place, team, IsMatchOver())
                                       : Call(ctx, base, leaders_get_player_place, handle, IsMatchOver());
                Call(ctx, base, place_get_text, uint32_t(int32_t(place) / 2), placeText);
                Call(ctx, base, engine_get_result_text, Call(ctx, base, player_get_total_score, handle, 1u), allPointsText);
                Call(ctx, base, engine_get_result_text, Call(ctx, base, player_get_total_score, handle, 0u), roundPointsText);
            }
            // Note which teams have a player, one bit each
            if (showsTeams)
                Store32(frame.Address(80), ShiftBit(Load32(player + kTeam)) | Load32(frame.Address(80)));
            const uint32_t looks = player + kLooks;
            RosterLine line{0, handle, member, looks, player + kName, looks + 22, 0, 0, 0, kNone, 0, kNone, isDead ? 1u : 0u, 0};
            if (member == kNone)
                line.hasLeft = (Load32(player + 4) & kHasLeft) != 0 ? 1 : 0;
            else
            {
                line.connection = Call(ctx, base, report_get_number_for_user, member);
                line.controller = ControllerOf(member);
                line.voiceSign = Call(ctx, base, player_get_voice_sign, list, member);
            }
            line.hasTeams = Call(ctx, base, engine_has_teams);
            line.team = Load32(player + kTeam);
            line.color = Signed8(Load8(looks + 1));
            AddLine(ctx, base, frame, list, line);
        }
    };
    if (isLobby)
        AddPlayersOfLobby();
    else
        AddPlayersOfGame();

    // One line for each team that takes part, or that has players. A team has no looks (30 bytes) and no service tag
    if (showsTeams)
    {
        const uint32_t noLooks = frame.Address(112), name = frame.Address(1680);
        Store16(name, 0);
        SetToZero(noLooks, 30);
        const uint32_t teamsWithPlayers = Load32(frame.Address(80));
        for (uint32_t team = 0; team < kTeams; ++team)
        {
            // Bit 3: the rules know which teams there are, and then +14 has one bit for each
            const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
            const bool takesPart = HasEngine(ctx) && (Load32(match) & 8) != 0 && (Load16(match + 14) & ShiftBit(team)) != 0;
            if (!takesPart && (ShiftBit(team) & teamsWithPlayers) == 0)
                continue;
            const uint32_t place = takesPart ? Call(ctx, base, team_get_place, team) : 0;
            const uint32_t allPoints = takesPart ? Call(ctx, base, team_get_points_of_match_or_round, team, 1u) : 0;
            const uint32_t roundPoints = takesPart ? Call(ctx, base, team_get_points_of_match_or_round, team, 0u) : 0;
            Call(ctx, base, place_get_text, place, placeText);
            Call(ctx, base, engine_get_result_text, allPoints, allPointsText);
            Call(ctx, base, engine_get_result_text, roundPoints, roundPointsText);
            // The name of the team, in the language of the console, from the texts of the game's globals
            Store16(name, 0);
            const uint32_t globals = TagData(Load32(Load32(kGameGlobalsTag) + 416));
            const uint32_t texts = int32_t(Load32(globals)) > 0 ? Load32(Load32(globals + 4) + 28) : kNone;
            if (texts != kNone)
            {
                const uint32_t message = Call(ctx, base, player_name_get_message, team);
                if (Load32(kConsoleLanguage) == kNone)
                    Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
                Call(ctx, base, string_list_get_text, texts, message, Load32(kConsoleLanguage), name);
            }
            AddLine(ctx, base, frame, list, {1, kNone, kNone, noLooks, name, kNoText, kNone, team, 1, kNone, 0, kNone, 0, 0});
        }
    }
    return Call(ctx, base, crt_sort, list + kLines, Load32(list + kLineCount), kLineBytes, isLobby ? kCompareByName : kCompareByPoints);
})

// Tells which sign for the voice a player gets in the list.
//   In:  r3 list: the list {.., +14076 which user looks at it, 255 = all}
//        r4 player: which player
//   Out: r3 = 0 none, 1 has a microphone, 2 speaks, 3 is off, 4 is muted
// (name unconfirmed)
H3_REPLACE_INT(8248ECD8, player_get_voice_sign, {
    constexpr uint32_t kNoSign = 0, kHasMicrophone = 1, kSpeaks = 2, kIsOff = 3, kIsMuted = 4;
    constexpr uint32_t kAllUsers = 255, kUsers = 4, kPlayerBytes = 36, kUserBytes = 20;
    constexpr uint32_t kIsThere = 1, kMicrophoneBit = 8, kOffBit = 8;  // bits of a player of the voices; the last one is in kVoiceBits
    const uint32_t list = ctx.r3.u32, player = ctx.r4.u32, voice = kVoicePlayers + player * kPlayerBytes;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kind = Load32(kVoiceSessionKind);
    if (Load8(kVoicesAreReady) == 0 || (kind != 1 && kind != 2))
        return kNoSign;
    // Can the player be heard here at all?
    const uint32_t user = Load32(list + 14076);
    uint32_t isHeard = 0;
    if (user < kUsers)
        isHeard = Call(ctx, base, controller_may_speak_to_player, user, player);
    else if (user == kAllUsers)
        isHeard = Call(ctx, base, network_peer_is_usable, player);
    if (!True(isHeard))
        return kNoSign;
    const bool isReady = Load8(kVoicesAreReady) != 0;
    const bool isOff = isReady && (Load8(voice) & kIsThere) != 0 && (Load16(kVoiceBits + player * kPlayerBytes) & kOffBit) != 0;
    if (!isReady || (Load8(voice) & kMicrophoneBit) == 0)
        return isOff ? kIsOff : kNoSign;
    // Does the player speak just now?
    uint32_t sign = kIsOff;
    if (!isOff)
        sign = True(Call(ctx, base, voice_player_speaks, player)) ? kSpeaks : kHasMicrophone;
    // Players that a user doesn't want to hear
    const uint32_t userNow = Load32(list + 14076), userVoice = userNow * kUserBytes;
    if (userNow == kAllUsers)
        return True(Call(ctx, base, network_player_is_muted_here, player)) ? kIsMuted : sign;
    if (userNow < kUsers && Load8(kVoicesAreReady) != 0 && (Load8(kVoiceUsers + userVoice) & kIsThere) != 0)
        if (const uint32_t userPlayer = Load32(kVoiceUserPlayers + userVoice); userPlayer != kNone)
            if (True(Call(ctx, base, network_user_has_mark, userPlayer, player)))
                return kIsMuted;
    return sign;
})

// Fills the lines of the list of players on the screen: name, rank, team, voice and points.
//   In:  r3 the screen
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8248FAB8, roster_screen_fill_lines, {
    constexpr uint32_t kDead = 69, kLeft = 152;  // the game's numbers of the names "dead" and "left"
    constexpr uint32_t kPlayerLine = 0, kTeamLine = 1;
    constexpr uint32_t kNumberOfLine = 20, kMayTakeLight = 32, kGetNumber = 44;  // functions of a line and of a list
    constexpr uint32_t kShownPicture = 204;                                     // of a picture: which one of its row is seen
    // Signs for the voice (see player_get_voice_sign), and their pictures. The first four are the lights of the four controllers
    constexpr uint32_t kHasMicrophone = 1, kSpeaks = 2, kIsOff = 3, kIsMuted = 4;
    constexpr uint32_t kPictureMicrophone = 4, kPictureSpeaks = 5, kPictureOff = 6, kPictureMuted = 7;
    const uint32_t screen = ctx.r3.u32;
    const uint32_t callerStack = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 208);
    Store32(callerStack + 20, screen);
    const uint32_t list = Call(ctx, base, widget_find_child, screen, widgets::kList, menu::kScoreboard);
    Store32(frame.Address(4), 0);
    const uint32_t data = FindList(screen, menu::kScoreboard);
    Store32(frame.Address(4), data);
    if (list == 0 || data == 0)
        return ctx.r3.u32;
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    uint32_t line = Call(ctx, base, widget_find_child_by_type, list, widgets::kLine);
    if (line != 0)
        Store32(frame.Address(36), 0x827D0000);
    const auto Show = [&](uint32_t part, bool isVisible) { Call(ctx, base, widget_set_visible, part, isVisible ? 1u : 0u); };
    // Go through the lines; each has the same twelve parts
    for (; line != 0; line = Call(ctx, base, widget_get_next_line, line, 1u))
    {
        const auto Text = [&](uint32_t name) { return Call(ctx, base, widget_find_child, line, widgets::kText, name); };
        const auto Picture = [&](uint32_t name) { return Call(ctx, base, widget_find_child, line, widgets::kPicture, name); };
        const uint32_t place = Text(menu::kPlace), name = Text(names::kName), teamName = Text(menu::kTeamBar), score = Text(menu::kScore);
        const uint32_t ring = Picture(menu::kRingOfLight), connection = Picture(menu::kConnectivityRating), emblem = Picture(menu::kPlayerEmblem);
        const uint32_t deadSign = Picture(kDead), color = Picture(menu::kBaseColor), observer = Picture(menu::kObserver);
        const uint32_t teamBar = Picture(menu::kTeamBar);
        const uint32_t number = CallMethod(ctx, base, line, kNumberOfLine);
        // Ask the data for what the line needs; the line stays as it is if anything isn't known
        const uint32_t connectionAt = frame.Address(8), controllerAt = frame.Address(12), kindAt = frame.Address(16), isDeadAt = frame.Address(20);
        const uint32_t voiceAt = frame.Address(24), hasLeftAt = frame.Address(28), teamColorAt = frame.Address(32);
        Store32(kindAt, kPlayerLine);
        Store32(controllerAt, kNone);
        Store32(voiceAt, 0);
        Store32(connectionAt, kNone);
        Store32(teamColorAt, 0);
        Store32(isDeadAt, 0);
        Store32(hasLeftAt, 0);
        const auto Ask = [&](uint32_t column, uint32_t at) { return True(CallMethod(ctx, base, data, kGetNumber, number, column, at)); };
        if (name == 0 || teamName == 0 || place == 0 || score == 0 || ring == 0 || connection == 0 || emblem == 0 || deadSign == 0
            || observer == 0 || teamBar == 0 || !Ask(menu::kPlayerRowType, kindAt) || !Ask(menu::kControllerIndex, controllerAt)
            || !Ask(menu::kVoiceOutput, voiceAt) || !Ask(menu::kConnectivityRating, connectionAt) || !Ask(menu::kTeamColor, teamColorAt)
            || !Ask(kDead, isDeadAt) || !Ask(kLeft, hasLeftAt))
            continue;
        const bool isPlayer = Load32(kindAt) == kPlayerLine, isTeam = Load32(kindAt) == kTeamLine, isDead = Load32(isDeadAt) != 0;
        const uint32_t voice = Load32(voiceAt);

        // Lines for players and lines for teams look different. With teams, only the teams have a place
        CallMethod(ctx, base, line, kMayTakeLight, isPlayer ? 1u : 0u);
        Show(name, isPlayer);
        Show(teamName, isTeam);
        Show(color, isPlayer);
        Show(place, hasTeams ? isTeam : isPlayer);
        Show(score, true);
        const uint32_t user = Load32(screen + 6792), controllerOfScreen = Call(ctx, base, widget_get_controller, screen);
        const bool showsRound = True(Call(ctx, base, roster_can_show_teams, screen, controllerOfScreen, user));
        if (const uint32_t roundScore = Text(menu::kRoundScore); roundScore != 0)
            Show(roundScore, showsRound);
        // A dead player has a sign instead of the emblem. Whoever has left is grey
        Show(emblem, isPlayer && !isDead);
        Show(deadSign, isPlayer && isDead);
        Show(observer, false);
        Show(teamBar, isTeam);
        Call(ctx, base, widget_set_alternative_look, line, isPlayer && Load32(hasLeftAt) != 0 ? 1u : 0u);

        // How good the connection is: one picture of a row, at most the last one
        Show(connection, Load32(connectionAt) != kNone);
        const uint32_t pictures = TagData(Load32(connection + 264));
        uint32_t count = 0;
        if (pictures != 0)
            count = Signed16(Load32(pictures + 84) != 0 ? Load32(Load32(pictures + 88) + 52) : Load32(pictures + 96));
        const uint32_t last = count - 1;
        Store32(frame.Address(40), last);
        Store32(connection + kShownPicture, uint32_t(std::min(int32_t(Load32(connectionAt)), int32_t(last))));

        // The ring of light: speaks or is off before all others, then the controller, then the other signs
        const uint32_t controller = Load32(controllerAt);
        uint32_t light = kNone;
        if (voice == kSpeaks)
            light = kPictureSpeaks;
        else if (voice == kIsOff)
            light = kPictureOff;
        else if (controller != kNone)
            light = controller;
        else if (voice == kHasMicrophone)
            light = kPictureMicrophone;
        else if (voice == kIsMuted)
            light = kPictureMuted;
        Show(ring, light != kNone);
        if (light != kNone)
            Store32(ring + kShownPicture, light);
    }
    return ctx.r3.u32;
})

// Gives back what a part of a menu has for its picture; waits first until its work is over.
//   In:  r3 widget: the part: {.., +288 the picture, +292 memory, .., +300 the work, +304 done, +308 stop}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82491F68, picture_widget_drop, {
    const uint32_t widget = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(widget + 300) != kNone)
    {
        Barrier();
        // The thread for files looks at this number between two steps
        Exchange(base, widget + 308, 1u);
        Call(ctx, base, wait_until_done, widget + 304, kNoWaitText, 1u);
        Store32(widget + 300, kNone);
    }
    const uint32_t picture = Load32(widget + 288);
    if (picture != kNone)
    {
        Call(ctx, base, dynamic_picture_release, kDynamicPictures, picture);
        Store32(widget + 288, kNone);
    }
    // And the memory into which the file was read
    const uint32_t memory = Load32(widget + 292);
    if (memory == 0)
        return 0;
    const uint32_t result = Call(ctx, base, menu_memory_free, memory);
    Store32(widget + 292, 0);
    return result;
})

// Lets a picture be unpacked in the background, for a part of a menu. picture_unpack_step does the work.
//   In:  r3 widget: the part {.., +288 the picture, .., +300 the work, +304 done, .., +312 the result}
//        r4 format: the picture's format
//        r5 data: the packed picture
//        r6 size: how many bytes
//        r7 only handed on
//   Out: r3 = 1 if it was begun
// (name unconfirmed)
H3_REPLACE_INT(82492460, picture_widget_load_from_memory, {
    const uint32_t widget = ctx.r3.u32, format = ctx.r4.u32, data = ctx.r5.u32, size = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 368);
    // It may have another picture yet
    Call(ctx, base, picture_widget_drop, widget);
    // Room for a picture as large as the part
    const uint32_t widthAt = frame.Address(0), heightAt = frame.Address(4);
    bool isBegun = false;
    if (True(Call(ctx, base, picture_widget_get_size, widget, widthAt, heightAt)))
    {
        const uint32_t picture = Call(ctx, base, dynamic_picture_new, kDynamicPictures, Load32(widthAt), Load32(heightAt), format);
        Store32(widget + 288, picture);
        if (picture != kNone)
        {
            // What the thread for files gets {the packed picture, its size, the picture, +12, where to put the result}
            const uint32_t order = frame.Address(16), resultAt = widget + 312;
            Store32(order, data);
            Store32(order + 4, size);
            Store32(order + 8, picture);
            Store32(order + 12, fifth);
            Store32(order + 16, resultAt);
            Barrier();
            Exchange(base, resultAt, 0u);
            const uint32_t work = Call(ctx, base, file_work_add, 5u, order, 9u, kPictureDone, widget + 304, 1u);
            Store32(widget + 300, work);
            isBegun = work != kNone;
        }
    }
    if (!isBegun)
        Call(ctx, base, picture_widget_drop, widget);
    return isBegun ? 1 : 0;
})

// Loads a picture from a file step by step: opens the file, reads it, unpacks it.
//   In:  r3 work: the work {step, +4 the file, +8 its size, +12 memory, +16 how large it is, +20 the picture, +24 handed on to the unpacking,
//          +28 where 1 = stop, +32 where to put the result, +36 1 = the file is on a memory unit}
//   Out: r3 = 1 if the work is over, 0 if there is another step
// (name unconfirmed)
H3_REPLACE_INT(82492960, picture_file_load_step, {
    enum Step : uint32_t
    {
        kOpen = 0,
        kRead = 1,
        kUnpack = 2,
        kDone = 3
    };
    constexpr uint32_t kPicture = 0x6D617069, kHeadBytes = 8, kKindsOfPictures = 2;  // "mapi"
    const uint32_t work = ctx.r3.u32, fileAt = work + 4, sizeAt = work + 8;
    GuestFrame frame(ctx, base, 320);
    // Doesn't anybody want the picture any more?
    const bool stops = Load32(Load32(work + 28)) != 0;
    Barrier();
    bool goesOn = false, isLoaded = false;
    switch (Load32(work))
    {
    case kOpen:
        if (stops)
            break;
        // Open the file and see whether it is small enough
        {
            const uint32_t path = Call(ctx, base, file_reference_get_path, Load32(fileAt), 13u, frame.Address(16));
            Store8(work + 36, Call(ctx, base, content_open_file_on_storage, path));
        }
        if (!True(Call(ctx, base, file_open, Load32(fileAt), 1u, frame.Address(0))))
            break;
        goesOn = True(Call(ctx, base, file_get_size_by_name, Load32(fileAt), sizeAt)) && Load32(sizeAt) < Load32(work + 16);
        if (goesOn)
            Store32(work, kRead);
        else
            Call(ctx, base, file_close, Load32(fileAt));
        break;
    case kRead:
        // Read all of it at once
        goesOn = !stops && True(Call(ctx, base, file_read_bytes, Load32(fileAt), Load32(sizeAt), 1u, Load32(work + 12)));
        Call(ctx, base, file_close, Load32(fileAt));
        if (goesOn)
            Store32(work, kUnpack);
        break;
    case kUnpack:
    {
        if (stops)
            break;
        // Take it out of its packet. In front of the picture stand its kind (0 or 1) and its size, which must be right
        const uint32_t bytesAt = frame.Address(0);
        Store32(bytesAt, 0);
        const uint32_t content = Call(ctx, base, network_message_unpack, Load32(work + 12), Load32(sizeAt), kPicture, 1u, 3u, bytesAt);
        if (content == 0 || int32_t(Load32(bytesAt)) <= int32_t(kHeadBytes))
            break;
        const uint32_t size = Load32(content + 4);
        if (size != Load32(bytesAt) - kHeadBytes || Load32(content) >= kKindsOfPictures)
            break;
        isLoaded = True(Call(ctx, base, dynamic_picture_unpack, kDynamicPictures, Load32(work + 20), content + kHeadBytes, size, Load32(work + 24)));
        if (isLoaded)
            Store32(work, kDone);
        break;
    }
    }
    // Tell whoever waits for it whether the picture is there
    const uint32_t resultAt = Load32(work + 32);
    Barrier();
    Exchange(base, resultAt, isLoaded ? 1u : 0u);
    if (goesOn)
        return 0;
    // A file on a memory unit may be let go now
    if (Load8(work + 36) != 0)
        Call(ctx, base, stored_files_note_level, 1u);
    return 1;
})

// Unpacks a picture in the background and tells that it is done.
//   In:  r3 the work: {data, size, +8 the picture, +12, +16 where to put the result}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82492BA8, picture_unpack_step, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // If it can't be unpacked, whoever waits never gets the result, and shows no picture
    if (True(Call(ctx, base, dynamic_picture_unpack, kDynamicPictures, Load32(work + 8), Load32(work), Load32(work + 4), Load32(work + 12))))
    {
        const uint32_t resultAt = Load32(work + 16);
        Barrier();
        Exchange(base, resultAt, 1u);
    }
    return 1;
})

// Works out how large the text of a part of a menu gets when it is drawn.
//   In:  r3 widget: the part {.., +4 bits: 1 capital letters, 2 with a shadow, 4; .., +12 font, .., +20 color, +24, +28, +32 places to stop,
//          .., +64 how many of them}
//        r4 and r5: only handed on
//        r6 bounds: where it may be: {top, left, bottom, right}, 2 bytes each
//        r7 and r8: only handed on
//        r9 length: how many letters count
//        r10 behind
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82492FA0, text_widget_get_size, {
    const uint32_t widget = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, bounds = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32,
                   length = ctx.r9.u32, behind = ctx.r10.u32;
    const uint32_t ninth = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2416);
    constexpr uint32_t kMostLetters = 1024, kMostStops = 16, kFonts = 10, kShadow = 8;
    // The settings for drawing {functions, +4 bits, +8 font, +12 its letters, +16, +20, +24 color, .., +70 how many places to stop, +72 the places}
    const uint32_t text = frame.Address(304), drawer = frame.Address(48), bitsAt = drawer + 4, stopCountAt = drawer + 70;
    const uint32_t own = CallMethod(ctx, base, widget, 8, second, third, bounds, fifth, sixth, length);
    Call(ctx, base, text_drawer_prepare, drawer);
    Store32(drawer, kDrawerFunctions);
    // A copy of the text, as long as it is wanted
    if (own != 0 && Load16(own) != 0)
    {
        CopyText(text, own, kMostLetters);
        if ((Load32(widget + 4) & 1) != 0)
            Call(ctx, base, wide_string_to_upper, text, kMostLetters);
    }
    else
        Store16(text, 0);
    Store16(text + Signed16(length) * 2, 0);
    // Signs for buttons and the like become letters of the font
    Call(ctx, base, text_replace_special_characters, 0u, text, kMostLetters);
    // The rectangle. (The original makes fractions and whole numbers again of it, and those stay on the stack)
    const uint32_t top = SignedShort(bounds), left = SignedShort(bounds + 2), bottom = SignedShort(bounds + 4), right = SignedShort(bounds + 6),
                   room = frame.Address(0);
    const uint32_t numbers[] = {left, top, right, bottom};
    for (uint32_t i = 0; i < 4; ++i)
        Store64(frame.Address(8) + i * 8, uint64_t(int64_t(int32_t(numbers[i]))));
    Store16(room + 2, left);
    Store16(room, top);
    Store16(room + 6, right);
    Store16(room + 4, bottom);
    // The font of this part: a number that doesn't exist becomes the nearest one that does
    const uint32_t font = uint32_t(std::clamp(int32_t(Load32(widget + 12)), 0, int32_t(kFonts)));
    Store32(drawer + 8, font);
    const uint32_t letters = Call(ctx, base, font_get, font), color = Load32(widget + 20), bits = Load32(widget + 4);
    Store32(drawer + 12, letters);
    Store32(drawer + 24, color);
    Store32(drawer + 16, Load32(widget + 24));
    Store32(drawer + 20, Load32(widget + 28));
    const uint32_t withShadow = (bits & 2) != 0 ? Load32(bitsAt) | kShadow : Load32(bitsAt) & ~kShadow;
    Store32(bitsAt, (bits & 4) != 0 ? withShadow | 1 : withShadow & ~1u);
    // Places to which a tabulator jumps
    const uint32_t stopCount = Load32(widget + 64), knownStops = uint32_t(uint16_t(stopCount)) > kMostStops ? kMostStops : Signed16(stopCount);
    Store16(stopCountAt, knownStops);
    if (int16_t(knownStops) > 0)
        Call(ctx, base, memory_copy, drawer + 72, widget + 32, Signed16(knownStops) * 2);
    // The size comes from drawing without showing anything
    Call(ctx, base, scissor_set_rectangle, drawer, room);
    return Call(ctx, base, text_get_size, drawer, second, text, ninth, behind);
})

// Fills in the name of the map.
//   In:  r5 textAt: where to put it
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(82493590, fill_in_shown_map_name, {
    const uint32_t textAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 912);
    Call(ctx, base, memory_fill, frame.Address(16), 0u, 864u);
    // No map in the session: the one that is chosen in the menu.
    // Still none: the one that was shown last (another thread writes these two numbers)
    if (Load16(frame.Address(24)) == 0)
    {
        const uint32_t hasMap = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
        if (True(hasMap))
        {
            const uint32_t table = Load32(frame.Address(4)) != kNone ? Load32(kCampaignLevels) : Load32(kMatchLevels);
            Call(ctx, base, level_table_find, table, Load32(frame.Address(0)), frame.Address(16));
        }
    }
    if (Load16(frame.Address(24)) == 0)
    {
        const uint32_t campaign = Load32(kShownCampaign);
        Barrier();
        const uint32_t map = Load32(kShownMap);
        Barrier();
        if (campaign != kNone && map != kNone)
            Call(ctx, base, level_table_find, Load32(kCampaignLevels), map, frame.Address(16));
    }
    if (Load16(frame.Address(24)) != 0)
        Call(ctx, base, wide_string_copy_256, kMapName, frame.Address(24));
    Call(ctx, base, wchar_string_copy_1024, textAt, kMapName);
    return textAt;
})

// Fills in the time that is left before the match begins, as minutes and seconds.
//   In:  r5 textAt: where to put it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824938F0, fill_in_countdown, {
    const uint32_t textAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Nobody counts down when there is no session: "--:--"
    const uint32_t isRunning = Call(ctx, base, life_cycle_game_is_running);
    if (!True(isRunning))
    {
        Call(ctx, base, wchar_string_copy_1024, textAt, kNoTimeText);
        return textAt;
    }
    Store32(frame.Address(4), 0);
    const uint32_t countdownSeconds = Call(ctx, base, session_get_countdown_seconds);
    Store32(frame.Address(0), countdownSeconds);
    // Not less than 0
    const uint32_t secondsAt = int32_t(countdownSeconds) <= 0 ? frame.Address(4) : frame.Address(0);
    const uint32_t seconds = Load32(secondsAt);
    const uint32_t minutes = uint32_t(int32_t(seconds) / 60);
    return Call(ctx, base, wide_text_print_1024, textAt, kTimeFormat, minutes, seconds - (minutes * 60));
})

// Fills in how far a map is loaded, in percent.
//   In:  r5 textAt: where to put it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(824939C0, fill_in_map_progress, {
    const uint32_t textAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 912);
    // Another thread writes this number
    const uint32_t map = Load32(kShownMap);
    Barrier();
    const double nothing = Real(kZero);
    const uint32_t isKnown = Call(ctx, base, level_table_find, Load32(kCampaignLevels), map, frame.Address(16));
    double part = nothing;
    // Only if the map is known, its file can be found (its path is at +328 of what is known about the map)
    if (True(isKnown))
    {
        Call(ctx, base, map_get_progress, 0u, frame.Address(344), 0u);
        part = ctx.f1.f64;
    }
    const double hundred = Real(kHundred);
    return Call(ctx, base, wide_text_print_1024, textAt, kNumberFormat, ToWhole(Single(part * hundred)));
})

// Fills in a number that tells how good the connection is.
//   In:  r4 letter: which number, from the special letter 58394 on
//        r5 textAt: where to put it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82493B28, fill_in_connection_number, {
    constexpr uint32_t kFirstLetter = 58394;
    const uint32_t letter = ctx.r4.u32, textAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t address = frame.Address(32), natType = frame.Address(16), bytesAt = frame.Address(8), otherNumber = frame.Address(4);
    // A number of bytes as kilobytes
    // (The original keeps the whole number on the stack while it makes a fraction of it)
    const auto Kilobytes = [&](uint32_t bytes) {
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(bytes))));
        return Single(ToReal(bytes) * Real(kPerKilobyte));
    };
    uint32_t number = 0;
    Store32(frame.Address(0), 0);
    // Letters 0 to 3: the console's four numbers in the network. The others: how much was sent and received, and which kind of network it is
    if (True(Call(ctx, base, network_get_connection, address, natType, bytesAt, otherNumber)))
    {
        const uint32_t which = letter - kFirstLetter;
        switch (which)
        {
        case 0:
        case 1:
        case 2:
        case 3:
            number = Load32(address + which * 4);
            break;
        case 4:
        case 5:
            // With a fraction, unless it is 0
            if (const double kilobytes = Kilobytes(Load32(address + (which == 4 ? 20 : 16))); kilobytes != Real(kZero))
                return Call(ctx, base, wide_text_print_1024, textAt, kFractionFormat, h3::native::Whole{std::bit_cast<uint64_t>(kilobytes)});
            break;
        case 6:
            number = Load32(otherNumber);
            break;
        case 7:
            number = Load32(natType);
            break;
        case 27:
            number = ToWhole(Kilobytes(Load32(bytesAt)));
            Store32(frame.Address(0), number);
            break;
        }
    }
    return Call(ctx, base, wide_text_print_1024, textAt, kNumberFormat, number);
})

// Fills in a sign that moves: three pictures in turn, together half a second.
//   In:  r4 letter: which sign, 0xE456 or 0xE457
//        r5 textAt: where to put it
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(824944C8, fill_in_moving_sign, {
    const uint32_t letter = ctx.r4.u32, textAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kFirstPictures = 0xE133, kSecondPictures = 0xE136;  // letters of the font, three for each sign
    const uint32_t now = Load32(kMenuTime), sign = frame.Address(0);
    Barrier();
    // Which of the three pictures? Each stays for a sixth of a second
    const uint32_t time = now % 500, picture = time < 166 ? 0 : time < 333 ? 1 : 2;
    Store16(sign, letter == 0xE456 ? kFirstPictures + picture : letter == 0xE457 ? kSecondPictures + picture : '?');
    Store16(sign + 2, 0);
    Call(ctx, base, wchar_string_copy_1024, textAt, sign);
    return textAt;
})

namespace
{
    // The lists for searching a match: which groups of playlists there are, and which playlists in them. They come from the internet, and in a party
    // the
    // leading console sends its own to the others, so that all choose from the same ones
    namespace choices
    {
        constexpr uint32_t kGroupBits = 8;  // one bit for each group
        constexpr uint32_t kGroupCount = 12, kGroups = 16, kGroupBytes = 36;  // {(2 bytes) which one, (2 bytes) the number of its name, ..}
        constexpr uint32_t kPlaylistCount = 160, kPlaylists = 164, kPlaylistBytes = 48;  // {(2 bytes) which one, (2 bytes) its group, ..}
    }
    // Where they are; 0 if this console isn't in a party, or if they haven't come yet
    uint32_t FindChoices()
    {
        constexpr uint32_t kState = 424440, kHasChoices = 416384, kChoices = 416388;
        const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0;
        if (session == 0)
            return 0;
        // The states 4 to 9 of a session: it is established
        const uint32_t state = Load32(session + kState);
        return state >= 4 && state < 10 && (Load32(session + kHasChoices) & 1) != 0 ? session + kChoices : 0;
    }
}

// Collects which groups of playlists the lobby can choose from.
//   In:  r3 numbersAt: where to put their numbers
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82494A08, match_lobby_collect_groups, {
    const uint32_t numbersAt = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kMostGroups = 12;
    const uint32_t lists = FindChoices();
    if (lists == 0)
        return 0;
    // One bit for each group that is there
    const uint32_t groups = Load32(lists + choices::kGroupBits);
    uint32_t count = 0;
    for (uint32_t group = 0; group < kMostGroups; ++group)
        if ((ShiftBit(group) & groups) != 0)
            Store32(numbersAt + count++ * 4, group);
    return count;
})

// Gives the number of the name that belongs to a group of playlists. The first five are the same.
//   In:  r3 the group
//   Out: r3 = the number, or -1
// (name unconfirmed)
H3_REPLACE_INT(82494F08, match_group_get_name_number, {
    const uint32_t group = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kLastFixedGroup = 4;
    // The first five groups are always the same, and so are the numbers of their names
    if (group <= kLastFixedGroup)
        return group;
    // The others come from the internet
    const uint32_t lists = FindChoices();
    if (lists == 0)
        return kNone;
    const uint32_t count = Load32(lists + choices::kGroupCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const uint32_t entry = lists + choices::kGroups + i * choices::kGroupBytes; Load16(entry) == group)
            return uint32_t(Load16(entry + 2));
    return kNone;
})

// Collects the playlists of a group.
//   In:  r3 the group
//        r4 numbersAt: where to put their numbers, 2 bytes each
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82495068, match_lobby_collect_playlists, {
    const uint32_t group = ctx.r3.u32, numbersAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t lists = FindChoices();
    if (lists == 0)
        return 0;
    // Take those that belong to this group
    const uint32_t all = Load32(lists + choices::kPlaylistCount);
    uint32_t count = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(all); ++i)
        if (const uint32_t entry = lists + choices::kPlaylists + i * choices::kPlaylistBytes; SignedShort(entry + 2) == group)
            Store16(numbersAt + count++ * 2, Load16(entry));
    return count;
})

// Gives the number of the list of playlists that the lobby has.
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(82495168, match_lobby_get_choice_number, {
    GuestFrame frame(ctx, base, 16);
    // It is the first number in them
    const uint32_t lists = FindChoices();
    return lists != 0 ? Load32(lists) : 0;
})
