// Functions for the statistics of a multiplayer game, for the reports that are sent after it, and for the threads of the scripts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_statistics_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208F688, network_get_own_address);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820AADA8, hs_thread_record_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB278, script_thread_run);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82131060, screen_get_rectangle);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821C2700, game_options_find_player);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC680, data_new_at_index);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82244720, match_statistics_match_players);
H3_GAME_FUNCTION(82244B10, match_statistics_note_teams);
H3_GAME_FUNCTION(822450E0, statistics_add_event);
H3_GAME_FUNCTION(82246E60, match_find_unused_console);
H3_GAME_FUNCTION(82246F70, match_add_console);
H3_GAME_FUNCTION(82247028, session_find_console);
H3_GAME_FUNCTION(822473E8, player_get_place_for_event);
H3_GAME_FUNCTION(82247518, statistics_award_achievement);
H3_GAME_FUNCTION(82247650, statistics_note_winner);
H3_GAME_FUNCTION(82247D80, statistics_compare_shares);
H3_GAME_FUNCTION(8224A5D0, havok_state_take_state);
H3_GAME_FUNCTION(8224A6B0, report_players_part_make);
H3_GAME_FUNCTION(8224A710, match_statistics_take_session_players);
H3_GAME_FUNCTION(8224B748, profile_settings_copy);
H3_GAME_FUNCTION(8224B8B0, profile_controls_copy);
H3_GAME_FUNCTION(8224D098, hs_runtime_start_scripts);
H3_GAME_FUNCTION(8224D2F0, hs_global_get_value);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(8224E078, hs_conversions_fill);
H3_GAME_FUNCTION(8224E598, script_variable_write_to_game);
H3_GAME_FUNCTION(8224EEC0, script_runtime_take_state);
H3_GAME_FUNCTION(82277FB8, team_was_active);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(823AD388, file_write_author_block);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8247C7A8, user_settings_construct);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A0328, XUserGetXUID);
H3_GAME_FUNCTION(82609A70, XNetXnAddrToMachineId);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace statistics = h3::native::game::statistics;
    namespace kept = h3::native::game::statistics::kept;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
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
    constexpr uint32_t kNumberLimits = 0x827450E8;  // the smallest and the largest value of each number
    constexpr uint32_t kEventCount = 0x828C4048;  // how many events have been noted; after 1000 it begins at 0 again
    constexpr uint32_t kEvents = 0x82A3A2D0;  // the events, 36 bytes each

    // Notes which of a group of numbers are different from those that another console knows (bit 0 isn't part of a number).
    //   mark: gets 1 if one is; to: gets the new ones, with bit 0 set; own: the numbers now; known: those that the other one knows
    void NoteChangedNumbers(uint32_t mark, uint32_t to, uint32_t own, uint32_t known, uint32_t count)
    {
        for (uint32_t at = 0; at < count * 2; at += 2)
            if (((Load16(own + at) ^ Load16(known + at)) & ~1) != 0)
            {
                Store16(to + at, Load16(own + at) | 1);
                Store8(mark, 1);
            }
    }

    // Takes over those numbers of a group that have changed (bit 0 is set). Bit 0 of the old ones stays as it is.
    void TakeChangedNumbers(uint32_t to, uint32_t changed, uint32_t count)
    {
        for (uint32_t at = 0; at < count * 2; at += 2)
            if (const uint32_t now = Load16(changed + at); (now & 1) != 0)
                Store16(to + at, (now & ~1u) | (Load16(to + at) & 1));
    }

    // The parts of a report. Each one begins with four letters, +4 its length, +8 and +10 (2 bytes each) its version
    void PutPartHead(uint32_t at, uint32_t letters, uint32_t bytes, uint32_t version, uint32_t secondVersion)
    {
        Store32(at, letters);
        Store32(at + 4, bytes);
        Store16(at + 8, version);
        Store16(at + 10, secondVersion);
    }

    // How every such file begins: "_blf", then who has written it
    void PutFileHead(PPCContext& ctx, uint8_t* base, uint32_t report)
    {
        constexpr uint32_t kLetters = 0x5F626C66, kBytes = 48;
        PutPartHead(report, kLetters, kBytes, 1, 2);
        Store16(report + 12, 0xFFFE);  // whoever reads it can see from this that numbers begin with their highest byte
        Call(ctx, base, memory_fill, report + 14, 0u, 32u);
        Store8(report + 46, 0);
        Store8(report + 47, 0);
        Call(ctx, base, file_write_author_block, report + kBytes);
    }

    // How it ends: "_eof"
    void PutFileEnd(uint32_t at)
    {
        constexpr uint32_t kLetters = 0x5F656F66, kBytes = 17;
        PutPartHead(at, kLetters, kBytes, 1, 1);
        Store32(at + 12, 0);
        Store8(at + 16, 0);
    }

    // "clif": for the film of the match, nothing yet
    void PutFilmPart(uint32_t at)
    {
        constexpr uint32_t kLetters = 0x636C6966, kBytes = 24;
        PutPartHead(at, kLetters, kBytes, 1, 1);
        SetToZero(at + 12, 12);
    }

    // Adds 1 to a number of the statistics, but keeps it between two limits. The number has 15 bits; its lowest bit says that it was changed.
    //   limits: {(2 bytes) the smallest value, (2 bytes) the largest value}
    void CountOneMore(uint32_t at, uint32_t limits)
    {
        const uint32_t smallest = Load16(limits), largest = Load16(limits + 2), old = Load16(at);
        const uint32_t value = std::min(std::max((old >> 1) + 1, smallest), largest);
        Store16(at, value << 1 | (old & 1));
    }
}

// Begins the statistics of a match: notes the rules, the map, all players and their consoles.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82244308, match_statistics_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kMatchBeginTime = 0x828C404C, kListNumber = 0x82A33F84, kListName = 0x82A33F86, kListFirstByte = 0x82A33FC6;
    constexpr uint32_t kListSecondByte = 0x82A33FC7, kListIsRanked = 0x82A33FC8, kListNumbers = 0x82A33FCC, kHasTeams = 0x82A33FE0;
    constexpr uint32_t kMatchKey = 0x82A33FE8, kRuleFlags = 0x82A340F4, kMapName = 0x82A34254, kLevelNumber = 0x82A34294, kLevelPath = 0x82A34298;
    constexpr uint32_t kPlayerPlaces = 0x82A42F76, kPlaceSize = 22;  // {(byte) is there, .., +2 (byte) place, +3 (byte) ..}
    constexpr uint32_t kStatisticsSize = 0xF150, kRulesSize = 612, kPathSize = 260, kNameLetters = 33, kMostPlayers = 16, kMostTeams = 16;
    constexpr uint32_t kPlayerSize = 304, kPlayers = 0xE5A0, kGamePlayerSize = 296, kLookSize = 272;
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    if (!True(isRunning))
        return isRunning;
    // Begin with an empty record, and note when the match began
    Call(ctx, base, memory_fill, kMatchStatistics, 0u, kStatisticsSize);
    Store32(kEventCount, 0);
    Store32(kMatchBeginTime, Call(ctx, base, time_get_seconds, 0u));
    Store16(kListNumber, kNone);
    const uint32_t game = TlsSlot(ctx, kGame);
    Store64(kMatchKey, Load64(game + 24));
    // (The last letter is one too many: what follows writes over it)
    const auto CopyName = [&](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < kNameLetters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    };
    // Does the match come from a list of matches ("playlist")? Then note which one
    if (Load8(game + 468) != 0)
    {
        Store16(kListNumber, Load16(game + 476));
        CopyName(kListName, game + 482);
        Store8(kListFirstByte, Load8(game + 479));
        Store8(kListSecondByte, Load8(game + 480));
        Store8(kListIsRanked, Load8(game + 478));
        // Five numbers that are only handed on to the server
        Copy(kListNumbers, game + 548, 20);
    }
    // The rules, the map and the level
    Store64(kMatchKey, Load64(game + 24));
    Call(ctx, base, memory_copy, kStatisticsRules, game + 568, kRulesSize);
    CopyName(kMapName, game + 1192);
    Store32(kLevelNumber, Load32(game + 48));
    Call(ctx, base, memory_copy, kLevelPath, game + 52, kPathSize);

    // Each player: {(byte) is there, .., +8 the console, .., +14 four numbers of 2 bytes, .., +24 the name and how the player looks}
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t player = game + kPlayers + i * kGamePlayerSize, out = kStatisticsPlayers + i * kPlayerSize, console = player + 8;
        const uint32_t isThere = Load8(player);
        Store8(out, isThere);
        if (isThere == 0)
            continue;
        for (uint32_t k = 0; k < 8; k += 2)
            Store16(out + 2 + k, Load16(player + 14 + k));
        Call(ctx, base, memory_copy, out + 16, player + 24, kLookSize);
        // Is the console in the list already? If not, it is added
        const uint32_t known = Call(ctx, base, session_find_console, kMatchStatistics, console);
        Store8(out + 1, known);
        if (Signed8(known) == kNone)
            Store8(out + 1, Call(ctx, base, match_add_console, kMatchStatistics, console));
    }
    // The teams that have players: no place and no points yet
    const uint32_t hasTeams = Load8(kRuleFlags) & 1;
    Store8(kHasTeams, hasTeams);
    for (uint32_t i = 0; i < kMostPlayers && hasTeams != 0; ++i)
    {
        const uint32_t player = kStatisticsPlayers + i * kPlayerSize, team = Load32(player + 248);
        if (Load8(player) == 0 || team >= kMostTeams || Load8(kStatisticsTeams + team * 4) != 0)
            continue;
        Store8(kStatisticsTeams + team * 4, 1);
        Store8(kStatisticsTeamPlace + team * 4, kNone);
        Store16(kStatisticsTeamPoints + team * 4, 0);
    }
    // Nobody has a place in the order of the winners yet
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if (const uint32_t entry = kPlayerPlaces + i * kPlaceSize; Load8(entry) != 0)
            SetToZero(entry + 2, 2);
    Store8(kMatchStatistics, 1);

    // Statistics are kept, unless this console is only a client, or the game is a film that is played
    if (Load8(game + 20) != simulation::kClient)
    {
        const bool isLoaded = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
        if (!isLoaded || Load16(game + 320) == 0)
        {
            Store8(kKeepsStatistics, 1);
            Store8(kStatisticsAreFixed, 0);
            Call(ctx, base, match_statistics_match_players);
            Call(ctx, base, match_statistics_note_teams);
        }
    }
    // Ask for the account of the first user who has one, and for the number of this console. (Nobody uses them in the finished game)
    const uint32_t account = frame.Address(0), machine = frame.Address(8), address = frame.Address(16);
    SetToZero(account, 16);
    for (uint32_t user = 0; user < 4; ++user)
        if (Call(ctx, base, XUserGetXUID, user, account) == 0)
            break;
    if ((Call(ctx, base, network_get_own_address, address) & 0x80) != 0)
        Call(ctx, base, XNetXnAddrToMachineId, address, machine);
    return Call(ctx, base, match_statistics_take_session_players);
})

// Notes which teams take part.
//   In:  r3 first: given back
// (name unconfirmed)
H3_REPLACE_INT(82244B10, match_statistics_note_teams, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Only while statistics are kept, and as long as this match isn't over
    if (Load8(kKeepsStatistics) == 0 || (Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0))
        return first;
    for (uint32_t team = 0; team < statistics::kMost; ++team)
    {
        const uint32_t entry = kStatisticsTeams + team * statistics::kept::kTeamSize;
        if (True(Call(ctx, base, team_was_active, team)) && Load8(entry) == 0)
            Store8(entry, 1);
    }
    return ctx.r3.u32;
})

// Sets one of the numbers that are kept of a player and their team, within its limits. The lowest bit stays as it is: it says that the
// number has been changed.
//   In:  r3 player: the player's number, or kNone
//        r4 the team, or kNone
//        r5 which: which number
//        r6 amount: the new value
//   Out: r3 = what the last step leaves
// (name unconfirmed)
H3_REPLACE_INT(82244D00, statistics_set_number, {
    const uint32_t player = ctx.r3.u32, team = ctx.r4.u32, which = ctx.r5.u32, amount = ctx.r6.u32;
    constexpr uint32_t kNumbersOfPlayer = 524, kNumbersOfTeam = 51, kTeams = 16;  // 2 bytes each
    if (Load8(kKeepsStatistics) == 0 || Load8(kStatisticsAreFixed) != 0)
        return player;
    // Each number has a smallest and a largest value {.., +8 smallest, +10 largest, ..}
    const uint32_t limits = kNumberLimits + which * 16;
    const int32_t smallest = Load16(limits), largest = Load16(limits + 2);
    const uint32_t limited = uint32_t(std::min(std::max(int32_t(amount), smallest), largest));
    const auto Set = [&](uint32_t number) {
        const uint32_t value = (Load16(number) & 1) | (limited << 1);
        Store16(number, value);
        return value;
    };
    uint32_t result = player;
    if (player != kNone)
        result = Set(kStatisticsCounts + (player * kNumbersOfPlayer + which) * 2);
    // The same for the team, if it takes part
    if (team < kTeams && Load8(kStatisticsTeams + team * 4) != 0)
        Set(kStatisticsTeamCounts + (team * kNumbersOfTeam + which) * 2);
    return result;
})

// Notes the points and the place of a player at the end.
//   In:  r3 player: the player's number, or kNone; r4 points: their points; r5 place: their place
// (name unconfirmed)
H3_REPLACE_INT(82244E28, statistics_set_player_place, {
    constexpr uint32_t kPlayerPoints = 0x82A344DC;
    const uint32_t player = ctx.r3.u32, points = ctx.r4.u32, place = ctx.r5.u32;
    // Nothing is noted when no statistics are kept, or when they are finished already
    if (Load8(kKeepsStatistics) == 0)
        return ctx.r3.u32;
    if (!(Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0))
        return ctx.r3.u32;
    if (player == kNone)
        return ctx.r3.u32;
    // 304 bytes for each player. Someone who doesn't take part gets no place
    const uint32_t offset = player * 304;
    if (Load8(kStatisticsPlayers + offset) == 0)
        return ctx.r3.u32;
    Store16(kPlayerPoints + offset, points);
    Store8(kStatisticsPlayerPlace + offset, place);
    return ctx.r3.u32;
})

// Notes the points and the place of a team at the end.
//   In:  r3 the team
//        r4 points: its points; what is too large for 16 bits is cut off
//        r5 place: its place
// (name unconfirmed)
H3_REPLACE_INT(82244EA0, statistics_set_team_place, {
    const uint32_t team = ctx.r3.u32, points = ctx.r4.u32, place = ctx.r5.u32;
    // Nothing is noted when no statistics are kept, or when they are finished already
    if (Load8(kKeepsStatistics) == 0)
        return ctx.r3.u32;
    if (!(Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0))
        return ctx.r3.u32;
    // Only the 16 teams that exist, and only if the team takes part
    if (int32_t(team) < 0)
        return ctx.r3.u32;
    if (team >= 16)
        return ctx.r3.u32;
    const uint32_t offset = team << 2;
    if (Load8(kStatisticsTeams + offset) == 0)
        return ctx.r3.u32;
    // The points are stored in 16 bits: from -32768 to 32767
    if (int32_t(points) > -32768)
    {
        if (int32_t(points) >= 32767)
        {
            Store16(kStatisticsTeamPoints + offset, 0x7FFF);
            Store8(kStatisticsTeamPlace + offset, place);
            return ctx.r3.u32;
        }
        Store16(kStatisticsTeamPoints + offset, points);
        Store8(kStatisticsTeamPlace + offset, place);
        return ctx.r3.u32;
    }
    Store16(kStatisticsTeamPoints + offset, 0xFFFF8000);
    Store8(kStatisticsTeamPlace + offset, place);
    return ctx.r3.u32;
})

// Counts that a player has killed another one.
//   In:  r3 killer: the one
//        r4 victim: the other
//        r5 which: which of two numbers: 0 kills, 1 helped
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82244F60, statistics_count_kill, {
    const uint32_t killer = ctx.r3.u32, victim = ctx.r4.u32, which = ctx.r5.u32;
    constexpr uint32_t kLimits = 0x82745468, kLimitBytes = 16, kMostPlayers = 16;
    if (Load8(kKeepsStatistics) == 0 || Load8(kStatisticsAreFixed) != 0)
        return killer;
    // A table of who has killed whom: a row of 16 players for each player, two numbers for each pair
    const uint32_t number = (killer * kMostPlayers + victim) * 2 + which;
    CountOneMore(kStatisticsKillTable + number * 2, kLimits + which * kLimitBytes);
    return killer;
})

// Counts one more in the numbers that are kept for each kind of weapon.
//   In:  r3 player: the player's number
//        r4 which: which of the numbers
//        r5 weapon: the kind of weapon
//   Out: r3 = 1 if it was counted, otherwise as it came
// (name unconfirmed)
H3_REPLACE_INT(82245008, statistics_count_with_weapon, {
    const uint32_t player = ctx.r3.u32, which = ctx.r4.u32, weapon = ctx.r5.u32;
    constexpr uint32_t kLimits = 0x82745418, kWeapons = 0x82A3582C;  // kWeapons: for each player and weapon {(byte) 1 = used, .., +2 six numbers}
    constexpr uint32_t kLimitBytes = 16, kPlayerBytes = 1048, kWeaponBytes = 12;
    if (Load8(kKeepsStatistics) == 0 || Load8(kStatisticsAreFixed) != 0)
        return player;
    const uint32_t numbers = kWeapons + player * kPlayerBytes + weapon * kWeaponBytes;
    Store8(numbers, 1);
    CountOneMore(numbers + 2 + which * 2, kLimits + which * kLimitBytes);
    return 1;
})

// Adds an event to the list: who, what, when and where. After 1000 the oldest is written over.
//   In:  r3 the event, 36 bytes
// (name unconfirmed)
H3_REPLACE_INT(822450E0, statistics_add_event, {
    const uint32_t event = ctx.r3.u32;
    if (Load8(kKeepsStatistics) == 0)
        return ctx.r3.u32;
    if (Load8(kStatisticsAreFixed) != 0)
        return ctx.r3.u32;
    const uint32_t index = Load32(kEventCount);
    // Copy the 36 bytes of the event into its place
    Copy(index * 36 + kEvents, event, 36);
    // The next one of 1000 places: after the last one comes the first one again
    Store32(kEventCount, (index + 1) % 1000);
    return ctx.r3.u32;
})

// Notes a kill as an event, with the places of both players.
//   In:  r3 killer, r4 victim: the players
//        r5 bits: how it happened, from bit 2 on
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82245168, statistics_add_kill_event, {
    const uint32_t killer = ctx.r3.u32, victim = ctx.r4.u32, bits = ctx.r5.u32;
    constexpr uint32_t kKill = 1, kEventBytes = 36;
    GuestFrame frame(ctx, base, 80);
    if (Load8(kKeepsStatistics) == 0 || Load8(kStatisticsAreFixed) != 0)
        return killer;
    // {(byte) what it is, (byte) killer, (byte) victim, .., +4 and +16 where each was, +28 how, +32 seconds since the beginning}
    const uint32_t event = frame.Address(0);
    Call(ctx, base, memory_fill, event + 1, 0u, kEventBytes - 1);
    Store8(event + 1, killer);
    Store8(event + 2, victim);
    Store8(event, kKill);
    const uint32_t now = Call(ctx, base, time_get_seconds, 0u);
    Store32(event + 28, bits >> 2 & 0x3F);
    Store32(event + 32, now - Load32(kStatisticsStart));
    // Without a place for both of them, the event isn't kept
    uint32_t hasPlace = Call(ctx, base, player_get_place_for_event, killer, event + 4);
    if (True(hasPlace))
        hasPlace = Call(ctx, base, player_get_place_for_event, victim, event + 16);
    if (!True(hasPlace))
        return hasPlace;
    Call(ctx, base, statistics_add_event, event);
    return event;
})

// Takes over the statistics that the console which leads the game has sent.
//   In:  r3 message: the statistics
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82245320, match_statistics_take_from_host, {
    const uint32_t message = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // They are finished here already: nothing more is taken over
    if (Load8(kStatisticsAreDone) != 0)
        return message;
    // When it began and when it ended, as far as that is known
    Store8(kStatisticsHasPlaces, Load8(message + 1));
    Store32(kStatisticsStart, Load32(message + 4));
    Store8(kStatisticsAreValid, Load8(message + 8));
    Store32(kStatisticsEnd, Load32(message + 12));
    // The players (304 bytes each) and all their numbers
    Call(ctx, base, memory_copy, kStatisticsPlayers, message + 16, 4864u);
    Call(ctx, base, memory_copy, kStatisticsCounts, message + 4944, 0x4BE0u);
    // The 16 teams, 4 bytes each, two in each turn
    Copy(kStatisticsTeams, message + 4880, 64);
    // The consoles that take part, 22 bytes each
    const uint32_t copied = Call(ctx, base, memory_copy, kStatisticsConsoles, message + 0x5F30, 352u);
    if (Load8(message) == 0)
        return copied;
    // The match is over: now the winner is known
    Store8(kStatisticsAreDone, 1);
    return Call(ctx, base, statistics_note_winner);
})

// Reads those numbers that have changed from a message, and checks them against their limits.
//   In:  r3 stream: the message
//        r4 numbers: 2 bytes each: the number, times 2, and a bit: 1 = it has just changed
//        r5 numberCount: how many
//        r6 limits: 16 bytes for each {.., +8 (2 bytes) smallest, +10 (2 bytes) largest, +12 how many bits it needs}
//   Out: r3 = 1 if all are allowed
// (name unconfirmed)
H3_REPLACE_INT(822453F8, statistics_read_changed_numbers, {
    const uint32_t stream = ctx.r3.u32, numbers = ctx.r4.u32, limits = ctx.r6.u32;
    const int32_t count = int32_t(ctx.r5.u32);
    constexpr uint32_t kLimitBytes = 16, kHasChanged = 1;
    GuestFrame frame(ctx, base, 48);
    bool isValid = true;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t at = numbers + uint32_t(i) * 2, limit = limits + uint32_t(i) * kLimitBytes;
        // For each number one bit says whether it has changed; only then it follows, as the distance from the smallest one
        const uint32_t isChanged = Call(ctx, base, bitstream_read_bool, stream) & kHasChanged;
        Store16(at, (Load16(at) & ~kHasChanged) | isChanged);
        if (isChanged == 0)
            continue;
        const uint32_t distance = Call(ctx, base, bitstream_read_bits, stream, Load32(limit + 12)), number = Load16(limit + 8) + distance;
        // Too large: the message is broken, or somebody cheats
        isValid = isValid && int32_t(number) <= int32_t(Load16(limit + 10));
        Store16(at, (Load16(at) & kHasChanged) | number << 1);
    }
    return isValid ? 1 : 0;
})

// Compares the statistics now with those that another console knows, and writes down what has changed.
//   In:  r3 known: what the other console knows
//        r4 changes: gets the changes (see match_statistics_layout.h)
//   Out: r3 = 1 if there is something to send
H3_REPLACE_INT(82245FB8, match_statistics_make_changes, {
    const uint32_t known = ctx.r3.u32, changes = ctx.r4.u32;
    GuestFrame frame(ctx, base, 384);
    using namespace statistics;
    namespace to = statistics::changes;
    // When it began, what comes at its end, and whether it is over
    Store8(changes, Load8(kStatisticsHasPlaces));
    if (Load8(changes) != 0)
        Store32(changes + 4, Load32(kStatisticsStart));
    Store8(changes + 8, Load8(kStatisticsAreValid));
    if (Load8(changes + 8) != 0)
        Store32(changes + 12, Load32(kStatisticsEnd));
    Store8(changes + to::kIsOver, Load8(kStatisticsAreDone));
    // Does the other console know all this already?
    uint32_t isChanged = Load8(changes) != Load8(known + 1) || Load32(changes + 4) != Load32(known + 4) || Load8(changes + 8) != Load8(known + 8)
        || Load32(changes + 12) != Load32(known + 12) || Load8(changes + to::kIsOver) != Load8(known) ? 1 : 0;
    // The players: what they are like and who they are
    for (uint32_t i = 0; i < kMost; ++i)
    {
        constexpr uint32_t kPlace = 288;
        const uint32_t player = kStatisticsPlayers + i * kept::kPlayerSize, before = known + kept::kPlayersAt + i * kept::kPlayerSize;
        const uint32_t change = changes + to::kPlayersAt + i * to::kPlayerSize, record = change + to::kRecord, old = frame.Address(16);
        if (CompareBytes(player, before, kept::kPlayerSize) == 0)
            continue;
        // Whether they are there and their place are always sent, the rest only if something else has changed, too
        Store8(change, 1);
        Store8(record, Load8(player));
        Store8(record + kPlace, Load8(player + kPlace));
        Call(ctx, base, memory_copy, old, before, kept::kPlayerSize);
        Store8(old, Load8(player));
        Store8(old + kPlace, Load8(player + kPlace));
        if (CompareBytes(old, player, kept::kPlayerSize) != 0)
        {
            Call(ctx, base, memory_copy, record, player, kept::kPlayerSize);
            Store8(change + 1, 1);
        }
        isChanged = 1;
    }
    // The teams. A team has nothing but what is always sent, so "everything follows" is never set here
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t team = kStatisticsTeams + i * kept::kTeamSize, change = changes + to::kTeamsAt + i * to::kTeamSize;
        if (CompareBytes(team, known + kept::kTeamsAt + i * kept::kTeamSize, kept::kTeamSize) == 0)
            continue;
        Store8(change, 1);
        CopyBytes(change + to::kTeamRecord, team, kept::kTeamSize);
        Store32(frame.Address(0), Load32(team));
        isChanged = 1;
    }
    // The numbers of each player: general ones, medals, achievements, and five for each kind of weapon
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t own = kStatisticsCounts + i * kept::kPlayerNumbersSize, before = known + kept::kPlayerNumbersAt + i * kept::kPlayerNumbersSize;
        const uint32_t change = changes + to::kPlayerNumbersAt + i * to::kPlayerNumbersSize;
        NoteChangedNumbers(change + to::kOwnGeneral, change + to::kOwnGeneral + 1, own, before, kGeneralNumbers);
        NoteChangedNumbers(change + to::kOwnMedals, change + to::kOwnMedals + 2, own + kept::kOwnMedals, before + kept::kOwnMedals, kMedalNumbers);
        NoteChangedNumbers(change + to::kOwnAchievements, change + to::kOwnAchievements + 2, own + kept::kOwnAchievements,
            before + kept::kOwnAchievements, kAchievementNumbers);
        uint32_t isAny = Load8(change + to::kOwnGeneral) | Load8(change + to::kOwnMedals) | Load8(change + to::kOwnAchievements);
        for (uint32_t kind = 0; kind < kDamageKinds; ++kind)
        {
            const uint32_t at = kept::kOwnDamage + kind * kDamageSize + 2, mark = change + to::kOwnDamage + kind * kDamageSize;
            NoteChangedNumbers(mark, mark + 2, own + at, before + at, kDamageNumbers);
            isAny |= Load8(mark);
        }
        Store8(change, isAny);
        isChanged |= isAny;
    }
    // Who has killed whom how often
    for (uint32_t pair = 0; pair < kMost * kMost; ++pair)
    {
        const uint32_t at = pair * kept::kPairSize, change = changes + to::kPairsAt + pair * to::kPairSize;
        NoteChangedNumbers(change, change + 2, kStatisticsKillTable + at, known + kept::kPairsAt + at, kAgainstNumbers);
        isChanged |= Load8(change);
    }
    // The numbers of the teams
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t at = i * kept::kTeamNumbersSize, change = changes + to::kTeamNumbersAt + i * to::kTeamNumbersSize;
        NoteChangedNumbers(change, change + 2, kStatisticsTeamCounts + at, known + kept::kTeamNumbersAt + at, kGeneralNumbers);
        isChanged |= Load8(change);
    }
    // The consoles that take part
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t console = kStatisticsConsoles + i * kept::kConsoleSize, change = changes + to::kConsolesAt + i * to::kConsoleSize;
        if (CompareBytes(console, known + kept::kConsolesAt + i * kept::kConsoleSize, kept::kConsoleSize) == 0)
            continue;
        Call(ctx, base, memory_copy, change + to::kConsoleRecord, console, kept::kConsoleSize);
        Store8(change, 1);
        isChanged = 1;
    }
    return isChanged;
})

// Writes the changes that another console has sent into the statistics.
//   In:  r3 known: the statistics
//        r4 changes: the changes (see match_statistics_layout.h)
//   Out: r3 = nothing of use
H3_REPLACE_INT(822467B8, match_statistics_apply_changes, {
    const uint32_t known = ctx.r3.u32, changes = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    using namespace statistics;
    namespace from = statistics::changes;
    // The head: only the parts that are marked as sent are taken over
    Store8(known + 1, Load8(changes));
    if (Load8(changes) != 0)
        Store32(known + 4, Load32(changes + 4));
    Store8(known + 8, Load8(changes + 8));
    if (Load8(changes + 8) != 0)
        Store32(known + 12, Load32(changes + 12));
    Store8(known, Load8(changes + from::kIsOver));
    // The players: whether they are there and their place, or everything
    for (uint32_t i = 0; i < kMost; ++i)
    {
        constexpr uint32_t kPlace = 288;
        const uint32_t player = known + kept::kPlayersAt + i * kept::kPlayerSize, change = changes + from::kPlayersAt + i * from::kPlayerSize;
        const uint32_t record = change + from::kRecord;
        if (Load8(change) == 0)
            continue;
        Store8(player, Load8(record));
        Store8(player + kPlace, Load8(record + kPlace));
        if (Load8(change + 1) != 0)
            Call(ctx, base, memory_copy, player, record, kept::kPlayerSize);
    }
    // The teams: 4 bytes, sent as a whole
    for (uint32_t i = 0; i < kMost; ++i)
        if (const uint32_t change = changes + from::kTeamsAt + i * from::kTeamSize; Load8(change) != 0)
            CopyBytes(known + kept::kTeamsAt + i * kept::kTeamSize, change + from::kTeamRecord, kept::kTeamSize);
    // The numbers of each player
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t own = known + kept::kPlayerNumbersAt + i * kept::kPlayerNumbersSize, change = changes + from::kPlayerNumbersAt
            + i * from::kPlayerNumbersSize;
        if (Load8(change) == 0)
            continue;
        if (Load8(change + from::kOwnGeneral) != 0)
            TakeChangedNumbers(own, change + from::kOwnGeneral + 1, kGeneralNumbers);
        if (Load8(change + from::kOwnMedals) != 0)
            TakeChangedNumbers(own + kept::kOwnMedals, change + from::kOwnMedals + 2, kMedalNumbers);
        if (const uint32_t achievements = change + from::kOwnAchievements; Load8(achievements) != 0)
        {
            TakeChangedNumbers(own + kept::kOwnAchievements, achievements + 2, kAchievementNumbers);
            // Each of them that has just been reached is given to the player
            for (uint32_t which = 0; which < kAchievementNumbers; ++which)
                if (const uint32_t now = Load16(achievements + 2 + which * 2); (now & 1) != 0 && now > 1)
                    Call(ctx, base, statistics_award_achievement, i, which);
        }
        // Five numbers for each kind of weapon
        for (uint32_t kind = 0; kind < kDamageKinds; ++kind)
            if (const uint32_t weapon = change + from::kOwnDamage + kind * kDamageSize; Load8(weapon) != 0)
                TakeChangedNumbers(own + kept::kOwnDamage + kind * kDamageSize + 2, weapon + 2, kDamageNumbers);
    }
    // Who has killed whom how often
    for (uint32_t pair = 0; pair < kMost * kMost; ++pair)
        if (const uint32_t change = changes + from::kPairsAt + pair * from::kPairSize; Load8(change) != 0)
            TakeChangedNumbers(known + kept::kPairsAt + pair * kept::kPairSize, change + 2, kAgainstNumbers);
    // The numbers of the teams, and the consoles
    for (uint32_t i = 0; i < kMost; ++i)
        if (const uint32_t change = changes + from::kTeamNumbersAt + i * from::kTeamNumbersSize; Load8(change) != 0)
            TakeChangedNumbers(known + kept::kTeamNumbersAt + i * kept::kTeamNumbersSize, change + 2, kGeneralNumbers);
    for (uint32_t i = 0; i < kMost; ++i)
        if (const uint32_t change = changes + from::kConsolesAt + i * from::kConsoleSize; Load8(change) != 0)
            Call(ctx, base, memory_copy, known + kept::kConsolesAt + i * kept::kConsoleSize, change + from::kConsoleRecord, kept::kConsoleSize);
    return known;
})

// Looks for a console in the list that no player belongs to any more. First brings the list up to date.
//   In:  r3 match: the statistics {.., for each player 304 bytes {.., +1072 (byte) 1 = there is or was such a player, +1073 (byte) which
//          console of the list is theirs, or -1, ..}}
//   Out: r3 = its place, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82246E60, match_find_unused_console, {
    const uint32_t match = ctx.r3.u32;
    constexpr uint32_t kMostPlayers = 16, kMostConsoles = 16, kAddressBytes = 6, kPlayerBytes = 304;
    GuestFrame frame(ctx, base, 176);
    // The addresses of the consoles in the game now
    const uint32_t addresses = frame.Address(0);
    Call(ctx, base, memory_copy, addresses, TlsSlot(ctx, tls::kPlayersGlobals) + 12, kMostConsoles * kAddressBytes);
    uint32_t used = 0;  // one bit for each console of the list
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        // Is this player in the game now? Then look up which console of the list is theirs
        const uint32_t consoleAt = match + 1073 + i * kPlayerBytes, players = TlsSlot(ctx, kPlayers);
        if (int32_t(i) < int32_t(Load32(players + 56)))
            if (const uint32_t player = Load32(players + 68) + i * Load32(players + 36); Load16(player) != 0)
                if (const uint32_t console = SignedShort(player + 26); console != kNone)
                    Store8(consoleAt, Call(ctx, base, session_find_console, match, addresses + console * kAddressBytes));
        // Each console with a player counts as used, also when that player has left already
        if (Load8(consoleAt - 1) != 0 && Load8(consoleAt) != 0xFF)
            used |= ShiftBit(Signed8(Load8(consoleAt)));
    }
    for (uint32_t i = 0; i < kMostConsoles; ++i)
        if ((used & ShiftBit(i)) == 0)
            return i;
    return kNone;
})

// Adds a console to the list of those that took part.
//   In:  r3 match: the statistics
//        r4 address: its address, 6 bytes
//   Out: r3 = its place, or kNone if all 16 are taken
// (name unconfirmed)
H3_REPLACE_INT(82246F70, match_add_console, {
    const uint32_t match = ctx.r3.u32, address = ctx.r4.u32;
    constexpr uint32_t kMostConsoles = 16, kConsoles = 61424, kConsoleBytes = 22;  // {the address, +6 (byte) the place is used, ..}
    GuestFrame frame(ctx, base, 48);
    // Look for the first place that is free
    uint32_t index = 0;
    while (index < kMostConsoles && Load8(match + kConsoles + index * kConsoleBytes + 6) != 0)
        ++index;
    // All are taken: use one whose console has no player in the match
    if (index == kMostConsoles)
        index = Call(ctx, base, match_find_unused_console, match);
    if (index == kNone)
        return kNone;
    // Empty it, mark it as used and note the console's address
    const uint32_t console = match + kConsoles + index * kConsoleBytes;
    Call(ctx, base, memory_fill, console, 0u, kConsoleBytes);
    Store8(console + 6, 1);
    CopyBytes(console, address, 6);
    return index;
})

// Finds out for each player at which console they sit, if that isn't known yet.
//   In:  r3 match: the statistics
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82247160, match_find_consoles_of_players, {
    const uint32_t match = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    // The addresses of the consoles in the game now, 6 bytes each
    const uint32_t copied = Call(ctx, base, memory_copy, frame.Address(0), TlsSlot(ctx, tls::kPlayersGlobals) + 12, 96u);
    uint32_t result = copied;
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t playerConsoleAt = match + 1073 + player * 304;
        // Is this player in the game? The first two bytes of an entry in the table are 0 while it is free
        if (player == kNone || int32_t(player) < 0 || int32_t(player) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
            continue;
        const uint32_t size = Load32(TlsSlot(ctx, kPlayers) + 36);
        const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
        const uint32_t offset = size * player;
        const uint32_t entry = offset + entries;
        if (Load16(entry) == 0)
            continue;
        const uint32_t machine = SignedShort(entry + 26);
        // +26 is the player's console now, 255 means not known yet. A console that isn't in the list is added
        if (machine == kNone || Load8(playerConsoleAt) != 255)
            continue;
        const uint32_t known = Call(ctx, base, session_find_console, match, machine * 6 + frame.Address(0));
        Store8(playerConsoleAt, Signed8(known));
        result = known;
        if (Signed8(known) != kNone)
            continue;
        const uint32_t added = Call(ctx, base, match_add_console, match,
            SignedShort(entry + 26) * 6 + frame.Address(0));
        Store8(playerConsoleAt, added);
        result = added;
    }
    return result;
})

// Adds one number of a player up over all weapons of one kind.
//   In:  r3 player: the player's number
//        r4 which: which number
//        r5 kind: the kind of weapon, or 1 for all
//   Out: r3 = the sum
// (name unconfirmed)
H3_REPLACE_INT(82247260, statistics_sum_for_weapons, {
    constexpr uint32_t kKindOfWeapon = 0x82033FB0;
    const uint32_t player = ctx.r3.u32, which = ctx.r4.u32, kind = ctx.r5.u32;
    // Only when the statistics are finished
    if (Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0)
        return 0;
    // A player's numbers for weapons begin at 159 and there are 6 for each; the lowest bit isn't part of a number
    const uint32_t numbers = ((which + 159) << 1) + player * 1048 + kStatisticsCounts;
    uint32_t sum = 0;
    // Go through all 61 weapons. A list says of which kind each one is (2 are guns, 5 equipment ..)
    for (uint32_t weapon = 0; weapon < 61; ++weapon)
        if (kind == 1 || Load32(kKindOfWeapon + weapon * 4) == kind)
            sum += uint32_t(Load16(numbers + weapon * 12)) >> 1;
    return sum;
})

// Tells how many rounds the player who has completed the most of them has completed.
//   Out: r3 = how many
H3_REPLACE_INT(822472F8, match_get_rounds_completed, {
    using namespace statistics;
    uint32_t most = 0;
    for (uint32_t i = 0; i < kMost; ++i)
    {
        if (Load8(kStatisticsPlayers + i * kept::kPlayerSize) == 0)
            continue;
        // The lowest bit isn't part of the number: it only says that it has changed
        const uint32_t rounds = Load16(kStatisticsCounts + i * kept::kPlayerNumbersSize + number::kRoundsCompleted * 2) >> 1;
        if (rounds > most)
            most = rounds;
    }
    return most;
})

// Gives the place where a player is, or where they died.
//   In:  r3 the player
//        r4 out: gets the place
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(822473E8, player_get_place_for_event, {
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = TlsElement(ctx, kPlayers, player, 880);
    // +40 is the player's character, +44 the last one before it
    const uint32_t unit = Load32(entry + 40);
    if (unit != kNone)
    {
        Call(ctx, base, object_get_origin, unit, out);
        return 1;
    }
    const uint32_t lastUnit = Load32(entry + 44);
    // Dead: the last character lies where it happened
    if (lastUnit != kNone)
    {
        Call(ctx, base, object_get_origin, lastUnit, out);
        return 1;
    }
    return 0;
})

// Gives a prize ("achievement") to a player of the match, if they sit at this console.
//   In:  r3 player: the player's number in the statistics
//        r4 prize: which prize
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82247518, statistics_award_achievement, {
    const uint32_t player = ctx.r3.u32, prize = ctx.r4.u32;
    constexpr uint32_t kMostConsoles = 16, kConsoleBytes = 22, kMostPlayers = 16, kMostControllers = 4;
    GuestFrame frame(ctx, base, 16);
    const uint32_t playerOffset = player * 304;
    if (Load8(kStatisticsPlayers + playerOffset) == 0)
        return player;
    // Which of the consoles of the match is the player's, and its address (0 if the place isn't used any more)
    const uint32_t consoleIndex = Load8(kStatisticsPlayerConsole + playerOffset);
    if (consoleIndex >= kMostConsoles)
        return player;
    const uint32_t console = kStatisticsConsoles + consoleIndex * kConsoleBytes, address = Load8(console + 6) != 0 ? console : 0;
    // Who is that in the game that runs now? 296 bytes for each player {.., +58784 (byte) is there, +58788 the controller, +58792 the address}
    const uint32_t index = Call(ctx, base, game_options_find_player, kStatisticsPlayerNumber + playerOffset, address);
    if (index >= kMostPlayers)
        return index;
    const uint32_t entry = TlsSlot(ctx, kGame) + index * 296;
    if (Load8(entry + 58784) == 0)
        return index;
    // Only the console at which the player sits gives the prize
    const uint32_t controller = Load32(entry + 58788);
    if (controller >= kMostControllers || CompareBytes(entry + 58792, kOwnAddress, 6) != 0)
        return controller;
    return Call(ctx, base, user_unlock_achievement, controller, prize, 0u);
})

// Compares two players for the list at the end: first the places of their teams, then the teams, then their own places. The sorting only
// hands over two numbers of players; the statistics that they belong to were noted before it began (kResultsToSort).
//   In:  r3 first: where the number of the one is
//        r4 second: where the number of the other is
//   Out: r3 = -1 if the first one comes first, 0 for the same, 1 if the second one does
// (name unconfirmed)
H3_REPLACE_INT(82247720, statistics_compare_players, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, match = Load32(kResultsToSort);
    constexpr uint32_t kPlayerBytes = 304, kTeam = 1320, kPlace = 1360;                  // in the statistics: the players
    constexpr uint32_t kHasTeams = 96, kTeamPlaces = 5937, kTeamBytes = 4;               // and the teams
    const uint32_t one = match + Load32(first) * kPlayerBytes, other = match + Load32(second) * kPlayerBytes;
    const auto Compare = [](int32_t a, int32_t b) { return a < b ? -1 : a > b ? 1 : 0; };
    const auto CompareBytesAt = [&](uint32_t a, uint32_t b) { return Compare(int8_t(Load8(a)), int8_t(Load8(b))); };
    int32_t answer = 0;
    if (Load8(match + kHasTeams) != 0)
    {
        const uint32_t team = Load32(one + kTeam), otherTeam = Load32(other + kTeam);
        answer = CompareBytesAt(match + kTeamPlaces + team * kTeamBytes, match + kTeamPlaces + otherTeam * kTeamBytes);
        // Players of one team stand together
        if (answer == 0)
            answer = Compare(int32_t(team), int32_t(otherTeam));
    }
    if (answer == 0)
        answer = CompareBytesAt(one + kPlace, other + kPlace);
    // The same place: they stay in the order in which they are
    if (answer == 0)
        answer = Compare(int32_t(first), int32_t(second));
    return uint32_t(answer);
})

// Compares the places of two teams for the list at the end.
//   In:  r3 first: the number of the one
//        r4 second: the number of the other
//   Out: r3 = -1, 0 or 1
// (name unconfirmed)
H3_REPLACE_INT(822477E0, statistics_compare_teams, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    // The statistics whose teams are sorted; a team has 4 bytes from +5936 on, its place at +1
    const uint32_t match = Load32(kResultsToSort);
    const uint32_t firstPlace = uint32_t(Load8(((Load32(first) + 1484) << 2) + match + 1));
    const uint32_t secondPlace = uint32_t(Load8(((Load32(second) + 1484) << 2) + match + 1));
    if (int8_t(firstPlace) < int8_t(secondPlace))
        return kNone;
    if (int8_t(firstPlace) <= int8_t(secondPlace))
        return 0;
    return 1;
})

// Compares two players for the question who was the best of a match. What counts first depends on the kind of match (the flags they have
// brought home, how long they were the king ..), then come other numbers, and at last how many opponents they have defeated.
//   In:  r3 first: the number of the one
//        r4 second: the number of the other
//   Out: r3 = -1 if the first is better, 1 if the second is, 0 if they are equal or the match isn't over
// (name unconfirmed)
H3_REPLACE_INT(82247838, statistics_compare_results, {
    using namespace statistics::number;
    constexpr uint32_t kShareOfTeam = 254, kEnd = 255;  // instead of a number: statistics_compare_shares; nothing more
    constexpr uint32_t kUnusedKingNumber = 29;                  // "king-unused" in the game's own list; 27 is the time on the hill
    constexpr uint32_t kKinds = 10, kMostSteps = 5;
    // What is compared in each kind of match, one after the other until there is a difference
    static constexpr uint8_t kOrder[kKinds][kMostSteps] = {
        {kCtfFlagScores, kShareOfTeam, kCtfFlagGrabs, kCtfFlagReturns, kKills},                 // 1 capture the flag
        {kKills, kShareOfTeam, kDeaths, kAssists, kEnd},                                        // 2 slayer
        {kOddballTimeWithBall, kShareOfTeam, kKills, kEnd, kEnd},                               // 3 oddball
        {kUnusedKingNumber, kShareOfTeam, kKills, kEnd, kEnd},                                  // 4 king of the hill
        {kEnd, kEnd, kEnd, kEnd, kEnd},                                                         // 5 Forge: nobody wins
        {kVipTakedowns, kShareOfTeam, kVipTimeAsVip, kKills, kEnd},                             // 6 VIP
        {kJuggernautKills, kEnd, kEnd, kEnd, kEnd},                                             // 7 juggernaut
        {kTerritoriesCaptures, kShareOfTeam, kKills, kEnd, kEnd},                               // 8 territories
        {kAssaultBombDetonations, kShareOfTeam, kAssaultBombDisarms, kKills, kEnd},             // 9 assault
        {kInfectionZombieKills, kKills, kEnd, kEnd, kEnd},                                      // 10 infection
    };
    const uint32_t firstPlayer = Load32(ctx.r3.u32), secondPlayer = Load32(ctx.r4.u32);
    GuestFrame frame(ctx, base, 96 - 80);
    // The statistics were noted before the sorting began. What match_statistics_layout.h calls "kept" begins at +1056 of them
    constexpr uint32_t kIsOver = 96, kKindOfMatch = 112, kKept = 1056, kPlayers = kKept + kept::kPlayersAt;
    const uint32_t match = Load32(kResultsToSort);
    if (Load8(match + kIsOver) == 0)
        return 0;
    const uint32_t kind = Load32(match + kKindOfMatch);
    if (kind - 1 >= kKinds)
        return 0;
    for (const uint32_t what : kOrder[kind - 1])
    {
        if (what == kEnd)
            break;
        uint32_t result = 0;
        if (what == kShareOfTeam)
        {
            result = Call(ctx, base, statistics_compare_shares, match + kPlayers + firstPlayer * kept::kPlayerSize,
                match + kPlayers + secondPlayer * kept::kPlayerSize);
        }
        else
        {
            // Bit 0 isn't part of a number. More is better. That goes for deaths, too: who died more often counts as the better one
            const auto Number = [&](uint32_t player) {
                return uint32_t(Load16(match + kKept + kept::kPlayerNumbersAt + player * kept::kPlayerNumbersSize + what * 2)) >> 1;
            };
            const uint32_t firstNumber = Number(firstPlayer), secondNumber = Number(secondPlayer);
            result = firstNumber > secondNumber ? kNone : firstNumber < secondNumber ? 1 : 0;
        }
        if (result != 0)
            return result;
    }
    return 0;
})

// Compares which part of their teams' points two players have made.
//   In:  r3 player1: the one player
//        r4 player2: the other
//   Out: r3 = -1 if the first has made more, 1 if less, 0 if they are equal
// (name unconfirmed)
H3_REPLACE_INT(82247D80, statistics_compare_shares, {
    const uint32_t player1 = ctx.r3.u32, player2 = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTeam = 248, kPoints = 300, kTeamPoints = 5938;
    const uint32_t match = Load32(kResultsToSort);
    const double zero = Real(kZero);
    // A share is a player's points divided by those of the team; without points of the team it is 0
    const auto Share = [&](uint32_t player) {
        const double ofTeam = ToReal(SignedShort(match + kTeamPoints + Load32(player + kTeam) * kept::kTeamSize));
        return ofTeam > zero ? Single(ToReal(SignedShort(player + kPoints)) / ofTeam) : zero;
    };
    // The larger share comes first in the list
    const double share1 = Share(player1), share2 = Share(player2);
    return share1 > share2 ? kNone : share1 < share2 ? 1 : 0;
})

// Takes a piece of the game state for the table of parts of the physics, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224A450, havok_components_take_state, {
    constexpr uint32_t kTableConnectSlot260 = 0x82247FB0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kImpacts, kTableConnectSlot260);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224A4F0, havok_components_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kImpacts + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of shapes of parts of the physics, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224A510, havok_component_shapes_take_state, {
    constexpr uint32_t kTableConnectSlot492 = 0x82247FC8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kImpactLists, kTableConnectSlot492);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224A5B0, havok_component_shapes_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kImpactLists + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for a small state of the physics.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224A5D0, havok_state_take_state, {
    constexpr uint32_t kGameStateSetTls316 = 0x82247FE0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kImpactGlobals, kGameStateSetTls316);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224A670, havok_state_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, havok_state_take_state, out, name, kPlace, size);
})

// Prepares the part of a report that is about the four users of this console.
//   In:  r3 part: the memory for it {four letters, +4 how long the part is, +8 and +10 (2 bytes each) its version, .., +32 the settings of
//          the users}
//   Out: r3 = the part
// (name unconfirmed)
H3_REPLACE_INT(8224A6B0, report_players_part_make, {
    const uint32_t part = ctx.r3.u32;
    constexpr uint32_t kUsers = 4, kSettingsBytes = 2456, kLetters = 0x676C6370;  // "glcp"
    GuestFrame frame(ctx, base, 32);
    for (uint32_t user = 0; user < kUsers; ++user)
        Call(ctx, base, user_settings_construct, part + 32 + user * kSettingsBytes);
    Store32(part + 4, kUsers * kSettingsBytes + 16);
    Store32(part, kLetters);
    Store16(part + 8, 1);
    Store16(part + 10, 1);
    return part;
})

// Prepares the report about a multiplayer game that is sent to the game's makers: one part after the other, each with four letters, its
// length and its version.
//   In:  r3 report: the memory for it
//   Out: r3 = the report
// (name unconfirmed)
H3_REPLACE_INT(8224AB60, report_multiplayer_make, {
    const uint32_t report = ctx.r3.u32;
    constexpr uint32_t kPlayers = 16, kPlayerBytes = 286, kRulesBytes = 608;
    GuestFrame frame(ctx, base, 96);
    // Fills a part behind its head with 0. (The original counts also the head: 12 bytes, and 4 more in front of the content)
    const auto Clear = [&](uint32_t from, uint32_t bytes) { Call(ctx, base, memory_fill, report + from, 0u, bytes); };
    PutFileHead(ctx, base, report);
    PutPartHead(report + 128, 0x6D706764, 384, 2, 1);  // "mpgd": the game
    PutPartHead(report + 512, 0x6D706D6F, 104, 2, 1);  // "mpmo": the map
    // "mpvr": the rules, which aren't known yet
    Store32(report + 628, 0);
    Clear(632, kRulesBytes);
    Clear(632, kRulesBytes);
    PutPartHead(report + 616, 0x6D707672, 624, 3, 1);
    // "mppl": the players. (All of it becomes 0 afterwards)
    for (uint32_t i = 0; i < kPlayers; ++i)
    {
        const uint32_t player = 1256 + i * kPlayerBytes;
        Clear(player + 10, 200);
        Clear(player + 210, 72);
        Store32(report + player + 246, kNone);
        Store32(report + player + 242, kNone);
    }
    PutPartHead(report + 1240, 0x6D70706C, 4592, 2, 1);
    Clear(1256, kPlayers * kPlayerBytes);
    PutPartHead(report + 5832, 0x6D70746D, 80, 1, 1);  // "mptm": the teams
    Clear(5848, 64);
    PutPartHead(report + 5912, 0x6D706D61, 1424, 2, 1);  // "mpma", and "mps1" to "mps3": the statistics
    Clear(5928, 1408);
    PutPartHead(report + 7352, 0x6D707331, 16784, 2, 1);
    Clear(7368, 16768);
    PutPartHead(report + 24136, 0x6D707332, 1040, 2, 1);
    Clear(24152, 1024);
    PutPartHead(report + 25176, 0x6D707333, 1648, 2, 1);
    Clear(25192, 1632);
    PutPartHead(report + 7336, 0x5F706172, 19488, 1, 1);  // "_par": a part made of three parts, "mps1" to "mps3"
    Store32(report + 7348, 3);
    PutPartHead(report + 26824, 0x6D706576, 36016, 2, 1);  // "mpev": the events
    Clear(26840, 36000);
    Call(ctx, base, report_players_part_make, report + 62840);
    PutFilmPart(report + 72680);
    PutFileEnd(report + 72704);
    return report;
})

// Ends the four works of the reports; waits for those that still run.
//   In:  r3 reports: the reports {.., +352 the four works, 2456 bytes each {their functions, .., +6 (2 bytes) the state, ..}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224AE80, report_tasks_end, {
    const uint32_t reports = ctx.r3.u32;
    constexpr uint32_t kTaskFunctions = 0x8203E204, kTasks = 4, kFirstTask = 352, kTaskBytes = 2456;
    constexpr int32_t kWaits = 1, kStops = 3;  // from the first to the second one: it isn't over yet
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = kTasks; i > 0; --i)
    {
        const uint32_t task = reports + kFirstTask + (i - 1) * kTaskBytes;
        const int32_t state = Short(task + 6);
        Store32(task, kTaskFunctions);
        if (state >= kWaits && state <= kStops)
            Call(ctx, base, system_task_cancel, task);
    }
    return ctx.r3.u32;
})

// Prepares the report about a level of the campaign: one part after the other, each with four letters, its length and its version.
//   In:  r3 report: the memory for it
//   Out: r3 = the report
// (name unconfirmed)
H3_REPLACE_INT(8224B0B8, report_campaign_make, {
    const uint32_t report = ctx.r3.u32;
    constexpr uint32_t kEvents = 256, kFirstEvent = 77640, kEventBytes = 20;
    GuestFrame frame(ctx, base, 48);
    PutFileHead(ctx, base, report);
    Call(ctx, base, game_description_clear, report + 144);
    PutPartHead(report + 128, 0x676D6F70, 63520, 1, 1);  // "gmop": how the game was set
    Call(ctx, base, report_players_part_make, report + 63648);
    // What happened in the level: nothing yet
    for (uint32_t i = 0; i < kEvents; ++i)
        Store8(report + kFirstEvent + i * kEventBytes, 0);
    PutPartHead(report + 73488, 0x636D7270, 9288, 1, 1);  // "cmrp" and "cmrs": the results
    PutPartHead(report + 82776, 0x636D7273, 120, 1, 1);
    PutFilmPart(report + 82896);
    PutFileEnd(report + 82920);
    return report;
})

// Prepares the report about a search for other players.
//   In:  r3 report: the memory for it
//   Out: r3 = the report
// (name unconfirmed)
H3_REPLACE_INT(8224B308, report_matchmaking_make, {
    const uint32_t report = ctx.r3.u32;
    constexpr uint32_t kSteps = 16, kFirstStep = 25984, kStepBytes = 824;  // the steps of the search
    GuestFrame frame(ctx, base, 32);
    PutFileHead(ctx, base, report);
    for (uint32_t i = 0; i < kSteps; ++i)
        Store16(report + kFirstStep + i * kStepBytes + 216, 0);
    PutPartHead(report + 128, 0x6D716474, 39040, 1, 5);  // "mqdt": all of it
    PutFileEnd(report + 39168);
    return report;
})

// Notes in a report how large the picture is, and whether it is a wide one.
//   In:  r3 part: the part of the report
//   Out: r3 = where the picture's settings are
// (name unconfirmed)
H3_REPLACE_INT(8224B560, report_note_screen, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // {top, left, bottom, right}, 16 bits each
    Call(ctx, base, screen_get_rectangle, frame.Address(0));
    const uint32_t mode = Call(ctx, base, video_mode_get);
    const uint32_t top = SignedShort(frame.Address(0));
    const uint32_t bottom = SignedShort(frame.Address(4));
    const uint32_t isWide = Load32(mode + 12);
    // How wide it is, how high, and whether it is a wide one
    Store32(part + 16, SignedShort(frame.Address(6)) - SignedShort(frame.Address(2)));
    Store32(part + 20, bottom - top);
    Store32(part + 12, (isWide != 0 ? 1u : 0u));
    return mode;
})

// Notes in a report who sits at this console: how they are signed in, who they are, and their settings.
//   In:  r3 part: the part of the report {.., +16 the users, 2456 bytes each}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224B5D8, report_note_users, {
    const uint32_t part = ctx.r3.u32;
    constexpr uint32_t kUsers = 4, kUserSize = 2512, kEntrySize = 2456, kAccountSize = 392;
    constexpr uint32_t kWithoutAccount = 4, kSecondBit = 2;  // bits of a user
    GuestFrame frame(ctx, base, 48);
    uint32_t last = 0;
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        const uint32_t user = kConsoleUsers + i * kUserSize, entry = part + 16 + i * kEntrySize;
        const auto IsThere = [&] { return True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & kWithoutAccount) != 0; };
        if (!IsThere())
        {
            // Nobody: an empty entry
            Call(ctx, base, memory_fill, entry, 0u, kEntrySize);
            last = entry;
            continue;
        }
        // How this user is signed in {1 = is there, +1 without an account, +2, +3 with one, +4 over the network, +5, +6 as a guest of
        // somebody}
        Store8(entry, IsThere() ? 1 : 0);
        Store8(entry + 1, (Load16(user) & kWithoutAccount) != 0 ? 1 : 0);
        Store8(entry + 2, (Load16(user) & kSecondBit) != 0 ? 1 : 0);
        Store8(entry + 3, Call(ctx, base, user_is_signed_in, user));
        Store8(entry + 4, Call(ctx, base, local_user_is_online, user));
        Store8(entry + 5, Call(ctx, base, user_account_can_go_online, user));
        // The number of an account tells whether it is a guest's
        const int32_t controller = Short(user + 2);
        const uint32_t account = controller >= 0 && controller < 4 ? Load16(kOwnUserAccounts + uint32_t(controller) * kAccountSize) : 0;
        Store8(entry + 6, (account & 0xF) == 9 && (account & 0xC0) != 0 ? 1 : 0);
        // {+8 the number of the account, +16 the settings}
        Call(ctx, base, controller_get_account_number, user, entry + 8);
        last = Call(ctx, base, profile_settings_copy, entry + 16, user + 8);
    }
    return last;
})

// Copies the settings of a player, part by part.
//   In:  r3 out: where to put them
//        r4 the settings
// (name unconfirmed)
H3_REPLACE_INT(8224B748, profile_settings_copy, {
    const uint32_t out = ctx.r3.u32, settings = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The settings are copied number by number: the parts between them that aren't used stay out of the report
    Store32(out, Load32(settings));
    Store32(out + 4, Load32(settings + 4));
    Store32(out + 8, Load32(settings + 8));
    Store32(out + 12, Load32(settings + 12));
    Store8(out + 16, Load8(settings + 16));
    Store32(out + 20, Load32(settings + 20));
    Store32(out + 24, Load32(settings + 24));
    Store32(out + 28, Load32(settings + 28));
    // Five numbers in a row
    Copy(out + 32, settings + 32, 20);
    // The first group of settings
    Call(ctx, base, memory_copy, out + 56, settings + 56, 120u);
    Copy(out + 176, settings + 176, 24);
    // The next ones
    Call(ctx, base, memory_copy, out + 200, settings + 200, 52u);
    Copy(out + 252, settings + 252, 24);
    Store8(out + 276, Load8(settings + 276));
    Store8(out + 277, Load8(settings + 277));
    Store8(out + 278, Load8(settings + 278));
    Store32(out + 280, Load32(settings + 280));
    Store32(out + 284, Load32(settings + 284));
    Copy(out + 288, settings + 288, 32);
    // And how the player's buttons are set
    Call(ctx, base, profile_controls_copy, out + 320, settings + 320);
    return out;
})

// Copies a part of a player's settings: all of its 2114 bytes but the first four.
//   In:  r3 out: where to put it
//        r4 the settings
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8224B8B0, profile_controls_copy, {
    const uint32_t out = ctx.r3.u32, settings = ctx.r4.u32;
    constexpr uint32_t kFirst = 4, kBytes = 2114;
    // (The original copies each field on its own)
    CopyBytes(out + kFirst, settings + kFirst, kBytes - kFirst);
    return out;
})

// The script command "begin_random": does the steps in its brackets one by one, in a random order, each one once.
//   In:  r4 thread_: the script's thread
//        r5 isFirst: 1 when the command begins
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224BA50, hs_begin_random, {
    const uint32_t thread_ = ctx.r4.u32, isFirst = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kNodeSize = 24, kThreadSize = 1316;
    // What the command must remember lies on the thread's own stack: how many steps there are, one bit for each that is done, and the result
    // of the last one
    const uint32_t resultPlace = frame.Address(0), resultTo = frame.Address(4);
    const uint32_t countAt = Call(ctx, base, script_thread_stack_allocate, thread_, 2u, 1u, 0u);
    const uint32_t doneBits = Call(ctx, base, script_thread_stack_allocate, thread_, 4u, 2u, 0u);
    const uint32_t resultAt = Call(ctx, base, script_thread_stack_allocate, thread_, 4u, 2u, resultPlace);
    if (countAt == 0 || doneBits == 0 || resultAt == 0)
        return resultAt;
    // A script is a tree of nodes: {.., +8 the next one beside it, .., +16 the first one inside}
    const uint32_t nodes = Load32(kScriptNodes);
    const auto Node = [&](uint32_t node) { return Load32(nodes + 68) + (node & 0xFFFF) * kNodeSize; };
    const auto Next = [&](uint32_t node) { return Load32(Node(node) + 8); };
    const auto FirstStep = [&] {
        const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, thread_, kThreadSize);
        const uint32_t command = Load32(thread + SignedShort(thread + 16) + 36);
        return Next(Load32(Node(command) + 16));
    };
    uint32_t result = resultAt;
    if (True(isFirst))
    {
        // Count the steps, and note that none is done
        Store16(countAt, 0);
        for (uint32_t step = FirstStep(); step != kNone; step = Next(step))
            Store16(countAt, uint32_t(Load16(countAt)) + 1);
        Call(ctx, base, memory_fill, doneBits, 0u, uint32_t(Short(countAt) + 31 >> 5) * 4);
        result = doneBits;
    }
    // Begin at a random one, and take the first from there on that isn't done yet. The random number comes from the game's own row, so that a
    // film plays the same again
    const uint32_t choices = SignedShort(countAt), random = NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16;
    const uint32_t start = Signed16(random * choices >> 16), count = SignedShort(countAt);
    int32_t tried = 0;
    for (; tried < Short(countAt); ++tried)
    {
        // Behind the last one it goes on with the first
        const uint32_t which = Signed16(Remainder(start + uint32_t(tried), count));
        const uint32_t word = doneBits + uint32_t(int32_t(which) >> 5) * 4, bit = ShiftBit(which & 31);
        if ((Load32(word) & bit) != 0)
            continue;
        uint32_t step = FirstStep();
        for (int32_t i = 0; i < int32_t(which); ++i)
            step = Next(step);
        // Do it, let the result go to its place on the thread's stack, and note that it is done
        Store16(resultTo, 1);
        Store16(resultTo + 2, Load16(resultPlace));
        result = Call(ctx, base, script_thread_evaluate, thread_, step, Load32(resultTo), 0u);
        Store32(word, Load32(word) | bit);
        break;
    }
    // All are done: hand the last result back
    if (tried == Short(countAt))
        return Call(ctx, base, hs_thread_return, thread_, Load32(resultAt));
    return result;
})

// Writes a number of a script as text.
//   In:  r4 value_: the number
//        r5 out: gets the text
//        r6 size: how many letters fit there
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224C9B0, script_text_number, {
    constexpr uint32_t kFormat = 0x82040110;
    const uint32_t value_ = ctx.r4.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // (the last argument belongs to no part of the format; the original hands it on, too)
    return Call(ctx, base, text_print_limited, out, size, kFormat, value_);
})

// Copies a text of a script.
//   In:  r4 the text
//        r5 out: gets it
//        r6 size: how many letters fit there
//   Out: r3 = the same as argument 3
H3_REPLACE_INT(8224C9E8, script_text_copy, {
    const uint32_t text = ctx.r4.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, csstrncpy, out, text, size);
    Store8(out + size - 1, 0);
    return out;
})

// Makes all tables for running scripts: 320 threads, the numbers that scripts keep, lists of objects.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224CC40, hs_runtime_initialize, {
    constexpr uint32_t kThreadsName = 0x82040114, kSmallName = 0x82040124, kFourName = 0x82040138, kGlobalsName = 0x8204014C, kListsName = 0x82040158,
                kStateName = 0x8204016C, kThreadsHandle = 0x82783284, kSmallHandle = 0x82783290, kFourHandle = 0x8278329C,
                    kGlobalsHandle = 0x827832A8, kListsHandle = 0x827832B4, kStateHandle = 0x827832C0;
    constexpr uint32_t kThreadBytes = 1316, kGameGlobals = 1262, kGlobalBytes = 8;
    GuestFrame frame(ctx, base, 64);
    // Makes a table and notes in this thread's list where it is
    const auto MakeTable = [&](uint32_t slot, uint32_t name, uint32_t entries, uint32_t entryBytes, uint32_t handle) {
        const uint32_t table = Call(ctx, base, data_make, name, entries, entryBytes, 0u, handle);
        Store32(Load32(ctx.r13.u32) + slot, table);
    };
    // 320 threads that are the same on all consoles, and a small table that only says which of them are in use
    MakeTable(tls::kScriptThreads, kThreadsName, 320, kThreadBytes, kThreadsHandle);
    MakeTable(tls::kTrackedScriptThreads, kSmallName, 320, 12, kSmallHandle);
    // Four more that don't have to be the same, for example for what is typed into the console
    MakeTable(tls::kOtherScriptThreads, kFourName, 4, kThreadBytes, kFourHandle);
    // The variables, and lists of objects
    MakeTable(tls::kHsGlobals, kGlobalsName, 3072, kGlobalBytes, kGlobalsHandle);
    MakeTable(tls::kSharedScriptGlobals, kListsName, 280, 44, kListsHandle);
    const uint32_t state = Call(ctx, base, script_runtime_take_state, kStateHandle, kStateName, 0u, 8u);
    Store32(Load32(ctx.r13.u32) + tls::kScriptRuntime, state);
    // Only when there was memory for all of them: the variables and the lists begin empty {.., +41 (byte) 1 = it can be used, ..}
    const auto Table = [&](uint32_t slot) { return TlsSlot(ctx, slot); };
    if (Table(tls::kTrackedScriptThreads) != 0 && Table(tls::kScriptThreads) != 0 && Table(tls::kOtherScriptThreads) != 0
        && Table(tls::kHsGlobals) != 0 && Table(tls::kSharedScriptGlobals) != 0)
    {
        for (uint32_t slot : { tls::kHsGlobals, tls::kSharedScriptGlobals })
        {
            Store8(Table(slot) + 41, 1);
            Call(ctx, base, piece_store_reset, Table(slot));
        }
        // The first variables belong to the game itself; those of the scripts come behind them
        for (uint32_t global = 0; global < kGameGlobals; ++global)
            if (Call(ctx, base, data_new_at_index, Table(tls::kHsGlobals), global) != kNone)
                Store16(Load32(Table(tls::kHsGlobals) + 68) + global * kGlobalBytes + 2, kNone);
    }
    return Call(ctx, base, hs_conversions_fill);
})

// Prepares the scripts for a level: clears all threads, works out the first value of each number that the level's scripts keep, and
// starts the scripts.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224CE10, hs_runtime_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kGameVariables = 1262;             // the variables of the game come first, then those of the level
    constexpr uint32_t kIsOfGame = 0x8000, kObjectList = 31;  // a bit of a variable's number; a kind of value
    // {1 = ready, .., +3 (byte) 1 = the first values are worked out just now, +4 ..}
    const auto Runtime = [&] { return TlsSlot(ctx, tls::kScriptRuntime); };
    // No scripts are running
    uint32_t last = 0;
    for (const uint32_t threads : { tls::kTrackedScriptThreads, tls::kScriptThreads, tls::kOtherScriptThreads })
    {
        Store8(TlsSlot(ctx, threads) + 41, 1);
        last = Call(ctx, base, piece_store_reset, TlsSlot(ctx, threads));
    }
    Store8(Runtime(), 1);
    for (uint32_t i = 1; i < 4; ++i)
        Store8(Runtime() + i, 0);
    Store32(Runtime() + 4, kNone);
    if (Load32(kScenarioTagNumber) == kNone)
        return last;

    // A thread works out the first value of each variable of the level {.., +1024 how many, +1028 the variables}
    const uint32_t level = Load32(kScenario), thread = Call(ctx, base, hs_thread_record_new, 1u, kNone);
    Store8(Runtime() + 3, 1);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + 1024)); ++i)
    {
        // {.., +32 (2 bytes) the kind of its value, .., +36 how it is worked out}
        const uint32_t variable = Load32(Load32(kScenario) + 1028) + i * 40, number = i & 0x7FFF;
        Call(ctx, base, data_new_at_index, TlsSlot(ctx, tls::kHsGlobals), (i & kIsOfGame) != 0 ? number : number + kGameVariables);
        // {.., +2 (2 bytes) which script, .., +16 (2 bytes) how much of its memory is used, .., +29 bits: 1 = has to run, .., +52 its memory}
        const uint32_t state = TlsElement(ctx, tls::kScriptThreads, thread, 1316), used = Signed16(Load16(state + 16));
        Store16(state + 2, kNone);
        // Where the value goes: {(2 bytes) 2 = into a variable, (2 bytes) which one}
        const uint32_t target = frame.Address(0);
        Store32(target, 0);
        Store16(target, 2);
        Store16(target + 2, i);
        Store16(state + 52 + used, 0);
        Call(ctx, base, script_thread_evaluate, thread, Load32(variable + 36), Load32(target), 0u);
        if ((Load8(state + 29) & 1) != 0)
        {
            Call(ctx, base, script_thread_run, thread);
            // A list of objects has a user now {.., +4 (2 bytes) how many use it}
            const uint32_t list = Load16(variable + 32) == kObjectList ? Call(ctx, base, hs_global_get_value, Signed16(i)) : kNone;
            if (list != kNone)
            {
                const uint32_t users = TlsElement(ctx, tls::kObjectLists, list, 12) + 4;
                Store16(users, Load16(users) + 1u);
            }
        }
        // The game itself may look at this variable
        Call(ctx, base, script_variable_write_to_game, number);
    }
    Store8(Runtime() + 3, 0);
    // Then the scripts themselves begin
    Call(ctx, base, script_datum_delete_clearing_references, thread);
    return Call(ctx, base, hs_runtime_start_scripts);
})

// Starts a thread for each script of the level that begins by itself. A console that doesn't lead the game starts only some of them.
//   In:  r3 first: only handed back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8224D098, hs_runtime_start_scripts, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    enum { kStartup = 0, kDormant = 1, kContinuous = 2 };  // the other kinds of scripts are only called by others
    constexpr uint32_t kScripts = 1012, kScriptSize = 52, kKind = 32;  // in the level's description: {how many, +4 where they are}
    if (Load32(kScenarioTagNumber) == kNone)
        return first;
    const uint32_t scenario = Load32(kScenario);
    uint32_t result = first;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + kScripts)); ++i)
    {
        const uint32_t script = Load32(scenario + kScripts + 4) + i * kScriptSize;
        // The dormant ones run everywhere, the others only at the console that leads the game
        const uint32_t isGuest = Call(ctx, base, game_is_network_client);
        const int32_t kind = Short(script + kKind);
        const bool mayStart = kind == kDormant || (!True(isGuest) && (kind == kStartup || kind == kContinuous));
        // It gets a thread of its own
        result = mayStart ? Call(ctx, base, hs_thread_record_new, 0u, i) : isGuest;
    }
    return result;
})

// Turns a value of a script into yes or no.
//   In:  r3 the value
//   Out: r3 = 1 in the highest byte if it is 0
// (name unconfirmed)
H3_REPLACE_INT(8224DE30, script_value_to_flag, {
    const uint32_t value_ = ctx.r3.u32;
    return (value_ == 0 ? 1u : 0u) << 24;
})

// Fills the table of functions that turn one kind of a script's values into another: a row for the kind that is wanted, and in it an entry
// for each kind that is there.
//   Out: r3 = the address of the table
// (name unconfirmed)
H3_REPLACE_INT(8224E078, hs_conversions_fill, {
    constexpr uint32_t kScriptValueToFlag = 0x8224DE30, kShortToFlag = 0x8224DE50, kTextToFlag = 0x8224DE78, kHighShortToReal = 0x8224DEB0,
        kIntToRealBits = 0x8224DED8, kChoiceToReal = 0x8224DEF8, kRealToHighShort = 0x8224DF28, kRealBitsTruncateToInt = 0x8224DF50,
        kHighShortGet = 0x8224DF70, kHighShortMake = 0x8224DF80, kNamedObjectNewList = 0x8224DF98, kObjectListNewWith = 0x8224E020,
        kLeftover = 0x82250000, kStubReturnFalse = 0x8242D298, kAiReferenceGetObjectList = 0x825065E0, kToNothing = 0x827EB254,
        kFlagFromReal = 0x827EB3A4, kFlagFromShort = 0x827EB3A8, kFlagFromLong = 0x827EB3AC, kFlagFromText = 0x827EB3B0,
            kRealFromShort = 0x827EB4F4, kRealFromLong = 0x827EB4F8,
        kRealFromFirstChoice = 0x827EB5A0, kShortFromReal = 0x827EB63C, kShortFromLong = 0x827EB644, kLongFromReal = 0x827EB788,
            kLongFromShort = 0x827EB78C,
        kListFromCharacters = 0x827ED590, kListFromObject1 = 0x827ED648, kListFromObject2 = 0x827ED64C, kListFromObject3 = 0x827ED650,
            kListFromObject4 = 0x827ED654,
        kListFromObject5 = 0x827ED658, kListFromObject6 = 0x827ED65C, kListFromObject7 = 0x827ED660, kListFromName1 = 0x827ED664,
            kListFromName2 = 0x827ED668,
        kListFromName3 = 0x827ED66C, kListFromName4 = 0x827ED670, kListFromName5 = 0x827ED674, kListFromName6 = 0x827ED678,
            kListFromName7 = 0x827ED67C;
    // Anything can become "nothing": the function gives 0
    FillWords(kToNothing, kStubReturnFalse, 78);
    // Numbers and yes or no can be turned into each other
    Store32(kFlagFromReal, kScriptValueToFlag);
    Store32(kFlagFromShort, kShortToFlag);
    Store32(kFlagFromLong, kScriptValueToFlag);
    Store32(kFlagFromText, kTextToFlag);
    Store32(kRealFromShort, kHighShortToReal);
    Store32(kRealFromLong, kIntToRealBits);
    // 15 kinds are a choice from a list (difficulty, team ..). As a real number, that is its place in the list, counted from 1
    FillWords(kRealFromFirstChoice, kChoiceToReal, 15);
    Store32(kShortFromReal, kRealToHighShort);
    Store32(kShortFromLong, kHighShortMake);
    Store32(kLongFromReal, kRealBitsTruncateToInt);
    Store32(kLongFromShort, kHighShortGet);
    // A single object can become a list of objects
    Store32(kListFromObject1, kObjectListNewWith);
    Store32(kListFromObject2, kObjectListNewWith);
    Store32(kListFromObject3, kObjectListNewWith);
    Store32(kListFromObject4, kObjectListNewWith);
    Store32(kListFromObject5, kObjectListNewWith);
    Store32(kListFromObject6, kObjectListNewWith);
    Store32(kListFromObject7, kObjectListNewWith);
    // So can the name that an object has in the level (7 kinds of objects again), and a group of characters
    Store32(kListFromName1, kNamedObjectNewList);
    Store32(kListFromName2, kNamedObjectNewList);
    Store32(kListFromName3, kNamedObjectNewList);
    Store32(kListFromName4, kNamedObjectNewList);
    Store32(kListFromName5, kNamedObjectNewList);
    Store32(kListFromName6, kNamedObjectNewList);
    Store32(kListFromName7, kNamedObjectNewList);
    Store32(kListFromCharacters, kAiReferenceGetObjectList);
    return kLeftover;
})

// Marks a thread of a script so that it ends, if it still runs.
//   In:  r3 the thread
//   Out: r3 as it came
H3_REPLACE_INT(8224E988, kill_thread, {
    const uint32_t thread = ctx.r3.u32, entry = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    constexpr uint32_t kWaitsForEver = kNone, kIsOver = uint32_t(-2);  // in place of the time until which it sleeps
    constexpr uint32_t kMustEnd = 64;
    if (Load8(entry + 28) >= 5 || Load32(entry + 8) == kWaitsForEver || Load32(entry + 8) == kIsOver)
        return thread;
    // It wakes up at once, and the bit tells it to end
    const uint32_t bits = Load8(entry + 29);
    Store32(entry + 8, 0);
    Store8(entry + 29, bits | kMustEnd);
    return thread;
})

// Takes a piece of the game state for the table of threads of scripts, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EB00, script_threads_take_state, {
    constexpr uint32_t kTableConnectScriptThreads = 0x8224B9C8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kScriptThreads, kTableConnectScriptThreads);
})
