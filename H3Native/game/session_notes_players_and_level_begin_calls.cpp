// Functions for sessions, players and the start of a level: notes about a running game, picking up, objectives, and texts.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085690, device_is_busy_with);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208BFE0, game_is_begun);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A6598, file_writer_put);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(8216B9C8, memory_make_visible_to_chip);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(82195470, profiler_send_number);
H3_GAME_FUNCTION(82199360, game_change_structure_bsps);
H3_GAME_FUNCTION(82199C08, level_reset_loaded_tags);
H3_GAME_FUNCTION(8219A308, program_wait_for_ever);
H3_GAME_FUNCTION(821A11D0, cache_file_tags_load);
H3_GAME_FUNCTION(821A17E8, cache_file_tags_unload);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B65C0, seams_get_open_clusters);
H3_GAME_FUNCTION(821B66C8, structure_seams_join_part);
H3_GAME_FUNCTION(821B6A28, structure_seams_part_goes_away);
H3_GAME_FUNCTION(821B6E18, seams_state_write_begin);
H3_GAME_FUNCTION(821B6EF0, stream_set_no_level);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(82208668, game_engine_get_round_index);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(82216D90, player_input_start);
H3_GAME_FUNCTION(8226CE50, forge_rules_copy_valid);
H3_GAME_FUNCTION(82278638, rules_get_most_teams_on_map);
H3_GAME_FUNCTION(8229E7B0, match_get_best_points);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823B1E60, network_session_get_start_mode);
H3_GAME_FUNCTION(823B1FF8, session_get_openness);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CE9C8, session_get_system_address);
H3_GAME_FUNCTION(823D1660, session_parameters_get_player_limit);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(8246CB28, session_get_menu_state);
H3_GAME_FUNCTION(8246DB58, lobby_find_player);
H3_GAME_FUNCTION(82479060, report_get_number_for_user);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(8250D028, ai_task_initialize);
H3_GAME_FUNCTION(82511550, squad_set_task);
H3_GAME_FUNCTION(8257AF18, hopper_find_by_number);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
PPC_EXTERN_FUNC(sub_82580C78);
PPC_EXTERN_FUNC(sub_82580C88);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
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

    // The address by which the processor sees a piece of memory that the graphics chip uses, too
    uint32_t AddressForProcessor(uint32_t address)
    {
        return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF) - 0x40000000;
    }

    namespace actions = h3::native::actions;  // what units do, with the game's own names
}

// Does nothing. It stands where a function is needed but there is nothing to do.
// (name unconfirmed)
H3_REPLACE_INT(8208481C, do_nothing_8208481c, {
    return ctx.r3.u32;
})

// Sets the rules of one kind of game to the usual values, but keeps those of the old ones that may be kept.
//   In:  r3 the rules
//   Out: r3 = what the copying leaves
// (name unconfirmed)
H3_REPLACE_INT(82086D28, rules_make_valid_kind_ten, {
    constexpr uint32_t kPlace = 0x8203CB34;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 480);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, forge_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, forge_rules_copy_valid, rules, frame.Address(0));
})

// Finds one of the game's lists of texts by its number.
//   In:  r3 wanted: the number of the list
//   Out: r3 = the list, 272 bytes {the tag, +4 its number, ..}, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208B188, text_list_find_by_number, {
    const uint32_t wanted = ctx.r3.u32;
    // How many lists there are
    const uint32_t count = Load32(kTextListCount);
    if (int32_t(count) <= 0)
        return 0;
    // 272 bytes for each list. The number of the first one is at kTextListNumbers
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        const uint32_t numberAt = kTextListNumbers + index * 272;
        if (Load32(numberAt) == wanted)
            return index * 272 + kTextLists;
    }
    return 0;
})

// Tells whether a game runs or is being set up.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208BFE0, game_is_begun, {
    if (TlsSlot(ctx, kGame) != 0 && (Load8(TlsSlot(ctx, kGame)) != 0 || Load8(TlsSlot(ctx, kGame) + 1) != 0))
        return 1;
    return 0;
})

// Tells whether somebody with a profile sits at a controller.
//   In:  r3 controller: 0 to 3
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8208D880, controller_has_profile, {
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 2512 bytes for each controller, with the marks first. Mark 2 there: they have a profile
    const uint32_t offset = controller * 2512;
    const uint32_t controllerData = offset + kConsoleUsers;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, controllerData);
    // Either the console says so, or the game's own note about this controller
    return True(isSignedIn) || ((uint32_t(Load16(kConsoleUsers + offset)) >> 2) & 1) != 0 ? 1 : 0;
})

// Tells whether there is a session and its state is the first one.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82090988, session_is_hosted_here, {
    const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kMatchSessionNext) : 0;
    return Load32(session + 424440) == 0 || Load32(session + 20) != 1 ? 0 : 1;
})

// Describes the session of this console for others: which map and rules, how many players, who they are and how good, how long the
// game runs, and the points of the teams. The description goes to a service of the game's makers, and to consoles in the local
// network that look for games.
//   In:  r3 report: where to put it, 5064 bytes
//   Out: r3 = 1 if there is a session to tell about, else 0
// (name unconfirmed)
H3_REPLACE_INT(82090A28, session_describe_to_others, {
    const uint32_t report = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2208);
    constexpr uint32_t kEmptyText = 0x820009C0, kEmptyWideText = 0x82000A74, kBuildNumberAt = 0x8279E200;
    constexpr uint32_t kState = 424440, kMembers = 32, kConsoleBytes = 280, kPlayerBytes = 312, kMultiplayer = 2;
    // Only while there is a session, in one of the states with players in it
    const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0;
    if (Load8(kLifeCycle) == 0 || Load32(session + kState) == 0 || Load32(session + 24) == 0)
        return 0;
    if (const uint32_t state = Load32(session + kState); state < 4 || state >= 10)
        return 0;
    const uint32_t leader = Load32(session + 44), members = session + kMembers;

    // Which of its settings have a value (bit 0): the map, the film, the changed map with its name, the rules, and the "hopper", the kind of
    // game that was chosen in matchmaking
    const auto HasValue = [&](uint32_t setting) { return (Load32(session + setting) & 1) != 0; };
    const uint32_t mapInfo = HasValue(20528) ? session + 0x5034 : 0;
    const uint32_t film = HasValue(217664) ? session + 0x35354 : 0;
    const uint32_t mapName = HasValue(45176) && Load8(session + 45184) != 0 ? session + 0xB090 : 0;
    const uint32_t rules = HasValue(31504) && Load8(session + 31508) != 0 ? session + 0x7B18 : 0;
    const uint32_t hopper = HasValue(420784) ? Call(ctx, base, hopper_find_by_number, uint32_t(Load16(session + 420788))) : 0;

    // Copies a name with 2 bytes for each letter. There is room for `most` letters, and the last one is always the end
    const auto CopyName = [&](uint32_t to, uint32_t from, uint32_t most)
    {
        for (uint32_t i = 0; i < most; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (most - 1) * 2, 0);
    };

    // Begin with an empty report, then its version and kind, and the version of the game
    Call(ctx, base, memory_fill, report, 0u, 5064u);
    Store16(report + 2, 0);
    Store32(report + 16, 1);
    Store16(report, 7);
    Store32(report + 4, 5);
    Store32(report + 8, 0x2E4F);
    Store32(report + 12, Load32(kBuildNumberAt));
    // Which kind of session it is and which of the three of this console, for whom it is open, and who leads it
    Store32(report + 24, Load32(session + 24));
    Store32(report + 28, Load32(session + 20));
    Store32(report + 32, Call(ctx, base, session_get_openness));
    if (const uint32_t name = members + leader * kConsoleBytes + 120; Load16(name) != 0)
        CopyName(report + 36, name, 32);
    // How to reach it: the name, the key and the address of the session, and of its host
    Call(ctx, base, session_get_system_address, session, report + 102, report + 146);
    Call(ctx, base, memory_copy, report + 110, Load32(session + 48) * kConsoleBytes + members + 40, 36u);
    Store16(report + 100, Load8(kLifeCycle) != 0 ? Load32(kLifeCycleState) : 0);

    // How many places are taken and free. 0 is open for all, 1 for friends, 2 by invitation: there the players count as private ones
    enum : uint32_t { kOpenFree = 162, kPrivateFree = 164, kOpenTaken = 166, kPrivateTaken = 168 };
    // 16 players if nothing else is said
    const uint32_t mostPlayers = HasValue(20340) ? Load32(session + 20344) : 16, playerCount = Load32(session + 4552);
    const bool isFull = int32_t(Load32(session + 64)) >= int32_t(mostPlayers);
    const uint32_t freePlaces = isFull ? 0 : Call(ctx, base, session_parameters_get_player_limit, session) - playerCount;
    switch (const uint32_t openness = Load32(report + 32))
    {
    case 0:
        Store16(report + kOpenTaken, playerCount);
        if (!isFull)
            Store16(report + kOpenFree, freePlaces);
        break;
    case 1:
    case 2:
    case 3:
        if (!isFull && openness != 3)
            Store16(report + kPrivateFree, freePlaces);
        Store16(report + kPrivateTaken, playerCount);
    }
    // How the match will be started: 1 by the players themselves, 2 by matchmaking, 3 as a film
    const uint32_t startMode = Call(ctx, base, network_session_get_start_mode);
    Store16(report + 174, startMode >= 1 && startMode <= 3 ? startMode : 0);
    // The name of the hopper, at most 15 letters. Letters that aren't plain ones become a question mark
    if (hopper == 0)
    {
        Call(ctx, base, csstrncpy, report + 178, kEmptyText, 16u);
        Store8(report + 193, 0);
    }
    else
    {
        const uint32_t name = frame.Address(0), to = report + 178;
        Call(ctx, base, utf8_string_to_wide, hopper, name, 1024u);
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t letter = Load16(name + i * 2);
            Store8(to + i, i == 15 ? 0 : letter <= 127 ? letter : '?');
            if (letter == 0)
                break;
        }
    }
    // What the players do at the moment: 1 matchmaking, 2 lobby, 3 in a game, 4 after it; and in which menu they are
    Store16(report + 170, Call(ctx, base, network_session_get_mode));
    Store16(report + 172, Call(ctx, base, session_get_menu_state));
    // This replaces what was noted above: now only whether it is matchmaking counts
    Store16(report + 174, Call(ctx, base, network_session_get_start_mode) == 2 ? 2 : 1);

    // The rules and their name; the campaign and the map by their numbers, the difficulty (1 if it isn't said), and the map's name; the film's name
    Store32(report + 196, rules != 0 ? Load32(rules) : 0);
    CopyName(report + 200, rules != 0 ? rules + 20 : kEmptyWideText, 16);
    Store32(report + 232, mapInfo != 0 ? Load32(mapInfo) : kNone);
    Store32(report + 236, HasValue(31104) ? Load32(session + 0x7984) : 1);
    Store32(report + 240, mapInfo != 0 ? Load32(mapInfo + 4) : kNone);
    CopyName(report + 244, mapName != 0 ? mapName : kEmptyWideText, 16);
    CopyName(report + 276, film != 0 ? film : kEmptyWideText, 16);
    // Is it played in teams, and how many may there be on this map?
    const uint32_t hasTeams = rules != 0 ? uint32_t(Load8(rules + 260)) & 1 : 0;
    Store8(report + 308, hasTeams);
    Store16(report + 310, True(hasTeams) && mapInfo != 0 ? Call(ctx, base, rules_get_most_teams_on_map, rules, Load32(mapInfo + 4)) : 0);

    // The rules of the multiplayer game that runs, or 0
    const auto KindOfGame = [&] { return Load32(TlsSlot(ctx, kGame) + 16); };
    const auto RunningRules = [&] { return KindOfGame() == kMultiplayer ? TlsSlot(ctx, kGame) + 568 : 0; };
    const auto RoundCount = [&]
    {
        const uint32_t running = RunningRules();
        return running != 0 ? uint32_t(Load8(running + 262)) : 0;
    };
    // The points that are needed to win (if it is one, how many rounds there are), and the most points that somebody has
    if (True(Call(ctx, base, game_is_begun)) && KindOfGame() == kMultiplayer && True(Call(ctx, base, game_in_progress))
        && True(Call(ctx, base, game_engine_is_running)))
    {
        Store16(report + 312, Call(ctx, base, game_engine_get_points_to_win) == 1 ? RoundCount() : Call(ctx, base, game_engine_get_points_to_win));
        Store16(report + 314, Call(ctx, base, match_get_best_points));
    }
    else
    {
        Store16(report + 312, 0);
        Store16(report + 314, 0);
    }
    // Does a round run? The console's state is 3 or 15 then
    bool isRoundRunning = false;
    if (True(Call(ctx, base, game_in_progress)) && KindOfGame() == kMultiplayer)
        isRoundRunning = Short(report + 100) == 3 || Short(report + 100) == 15;

    // Each player: number, name and settings (280 bytes from +320 on), and the average of how good they are
    constexpr uint32_t kSkill = 176;
    uint32_t teamBits = 0, listed = 0;
    Store16(report + kSkill, 0);
    for (uint32_t member = Call(ctx, base, bit_vector16_first_set_4524, members); member != kNone; member = Call(ctx, base,
        bit_vector16_next_set_4524, members, member))
    {
        const uint32_t entry = members + member * kPlayerBytes, to = report + 320 + listed * 280;
        const uint32_t here = Call(ctx, base, lobby_find_player, entry + 4532);
        const uint32_t skill = here != kNone ? Call(ctx, base, report_get_number_for_user, here) : kNone;
        CopyBytes(to, entry + 4532, 8);
        Call(ctx, base, memory_copy, to + 8, entry + 4560, 272u);
        if (skill != kNone)
            Store16(report + kSkill, uint32_t(Load16(report + kSkill)) + skill);
        if (isRoundRunning)
        {
            if (const uint32_t team = Load32(entry + 4792); int32_t(team) >= 0 && int32_t(team) < 16)
                teamBits |= ShiftBit(team);
        }
        ++listed;
    }
    Store16(report + kSkill, listed != 0 ? Divide(SignedShort(report + kSkill), listed) : 0);
    Store16(report + 316, listed);
    if (isRoundRunning)
    {
        // Which kind of time counts (1 none, 2 minutes for each round), and how many seconds are left for this round ..
        enum : uint32_t { kWithoutEnd = 1, kWithMinutes = 2 };
        const uint32_t rounds = RoundCount(), round = Call(ctx, base, game_engine_get_round_index);
        const auto SecondsOfRound = [&] { return uint32_t(Load8(RunningRules() + 261)) * 60; };
        Store32(report + 4800, SecondsOfRound() != 0 ? kWithMinutes : kWithoutEnd);
        const int32_t left = Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 63884);
        Store32(report + 4804, uint32_t(left <= 0 ? 0 : left));
        // .. and together with the rounds that come after it
        const uint32_t roundsLeft = rounds - round;
        if (Load32(report + 4800) == kWithMinutes && int32_t(roundsLeft) > 1)
            Store32(report + 4804, SecondsOfRound() * (roundsLeft - 1) + Load32(report + 4804));
    }
    // The points of each team, and which teams have some or have players
    if (Load8(report + 308) == 0 || !isRoundRunning)
        return 1;
    Store32(report + 4808, 0);
    for (uint32_t team = 0; team < 8; ++team)
    {
        const uint32_t points = Call(ctx, base, team_get_points, team);
        Store32(report + 4812 + team * 4, points);
        if (points != 0 || (ShiftBit(team) & teamBits) != 0)
            Store32(report + 4808, ShiftBit(team) | Load32(report + 4808));
    }
    return 1;
})

// Tells whether the console's own messages may appear over the picture now.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820929E8, notifications_may_show, {
    if (Load8(kIsTestVersion) != 0 && Load8(kTestNoticeWasRead) == 0)
        return 0;
    return 1;
})

// While two groups join each other: is the group that this console leads at the last step, where the old group is left?
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82092A18, remote_join_leaves_old_group, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kThirdSession) : 0;
    if (Load32(kJoinError) != 0)
        return 0;
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (True(isHost) && (Load32(session + 416064) & 1) != 0)
    {
        // The steps have names in the game: 1 party_start_join, 2 party_join_host, 3 party_join_clients, 4 party_leave_old_squad,
        // 5 party_join_complete, 6 leave_group
        const uint32_t step = (Load32(session + 416064) & 1) != 0 ? session + 0x65948 : 0;
        return ((Load32(step) - 6) == 0 ? 1u : 0u);
    }
    return 0;
})

// The first state of the network's "life cycle", in which the console has no lobby yet. In every round it does this: as soon as there is a
// session, it goes on to the next state, "pre-game", which is the lobby.
//   In:  r3 state: this state {.., +12 the life cycle {.., +80 the session of the party, .., +96 a wish for another state ..}}
//   Out: r3 = what the last step leaves
// (name unconfirmed)
H3_REPLACE_INT(82094138, life_cycle_none_update, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lifeCycle = Load32(state + 12);
    const uint32_t session = Load32(lifeCycle + 80);
    // Not without a session (state 0), and not while the console is leaving it
    if (Load32(session + 424440) == 0)
        return state;
    const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
    if (True(isLeaving))
        return isLeaving;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // Only the console that leads the session changes what is shared. 1 is the lobby
    if (True(isHost))
        Call(ctx, base, session_parameter_set_number, session + 0x4F08, 1u);
    // The wish: +96 there is one, +100 the new state (1 is "pre-game"), +104 how many bytes it gets with it (none), +108 those
    Store32(lifeCycle + 104, 0);
    Store8(lifeCycle + 96, 1);
    Store32(lifeCycle + 100, 1);
    Store32(lifeCycle + 108, 0);
    Store32(lifeCycle + 112, 0);
    Store32(lifeCycle + 116, 0);
    Store32(lifeCycle + 120, 0);
    // The size is always 0 here, so nothing is copied. The compiler has put the general function for such wishes in here
    const uint32_t size = Load32(lifeCycle + 104);
    if (int32_t(size) <= 0)
        return lifeCycle + 108;
    const uint32_t newStateData = lifeCycle + 108;
    return Call(ctx, base, memory_copy, newStateData, 0u, size);
})

// Turns a text with one byte for each letter into one with two bytes. Letters that aren't plain ones become a small box.
//   In:  r3 the text
//        r4 out: where to put it
//        r5 size: how many letters fit there
//   Out: r3 = where in the text it stopped
H3_REPLACE_INT(82095140, text_widen, {
    const uint32_t text = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32;
    constexpr uint32_t kLastPlain = 127, kBox = 9633;  // the box stands for a letter that can't be shown
    uint32_t place = 0;
    for (; int32_t(place) < int32_t(size); ++place)
    {
        // The last place is for the 0 at the end
        const uint32_t letter = Load8(text + place);
        Store16(out + place * 2, place + 1 == size ? 0 : letter <= kLastPlain ? letter : kBox);
        if (letter == 0)
            break;
    }
    return text + place;
})

// Forgets all input of the players when a level begins. Nobody aims at anything, and the view of cinematics is not limited.
H3_REPLACE_INT(82098A78, player_control_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kUsers = 4, kInputBytes = 108, kInputs = 960, kWasUsed = 1419;
    const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals);
    SetToZero(control, 16);
    Store32(TlsSlot(ctx, tls::kPlayerControlDeterministic), 0);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        Call(ctx, base, player_control_begin, user, kNone);
        // {which body the user controls, +4 what is pressed ..}. It is new only if it was used before
        const uint32_t input = control + kInputs + user * kInputBytes;
        if (Load8(control + kWasUsed) == 0 || Load32(input) != kNone)
        {
            Store32(input, kNone);
            Call(ctx, base, player_input_start, kNone, input + 4);
        }
    }
    Store8(control + kWasUsed, 1);
    // The usual factors for the speed of turning
    StoreFloat(control + 1396, Real(kOne));
    StoreFloat(control + 1400, Real(kOne));
    StoreFloat(control + 1404, Real(kZero));
    Store8(control + 1392, 0);
    StoreFloat(control + 1408, Real(kZero));
    StoreFloat(control + 1412, Real(kZero));
    return ctx.r3.u32;
})

// Tells how much slower somebody walks who carries this weapon. Its tag has one number for walking forward and one for walking sideways, and
// says when they count.
//   In:  r3 the weapon
//        r4 isForward: 1 for walking forward, 0 for sideways
//        r5 isZoomed: 1 while the player looks through the weapon's scope
//   Out: f1 = the part of the speed that is lost, 0 for none
// (name unconfirmed)
H3_REPLACE_DOUBLE(82099200, weapon_get_movement_penalty, {
    const uint32_t weapon = ctx.r3.u32, isForward = ctx.r4.u32, isZoomed = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
    double amount = 0;
    // How large the penalty is
    if (True(isForward))
        amount = Real(definition + 892);
    else
        amount = Real(definition + 896);
    const uint32_t rule = SignedShort(definition + 888);
    // 0 always, 1 only while they look through the scope, 2 then, and also while none of the weapon's parts is in use
    if (rule == 1)
    {
        if (!True(isZoomed))
            return Real(kZero);
    }
    else if (rule == 2)
    {
        const uint32_t activeSlot = Call(ctx, base, weapon_any_trigger_is_held, weapon, kNone, 0u);
        if (True(activeSlot) && !True(isZoomed))
            return Real(kZero);
    }
    return amount;
})

// Tells whether a ball is inside a cone, or touches it. Used to find what somebody looks at.
//   In:  r3 place: the middle of the ball
//        r5 tip: the tip of the cone
//        r6 direction: where the cone points to
//        f1 radius: the radius of the ball
//        f2 length: the length of the cone
//        f3 sine: the sine of the cone's angle
//        f4 cosine: the cosine of it
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8209C2F8, sphere_is_in_cone, {
    constexpr uint32_t kTwo = 0x820242D8;
    const double cosine = ctx.f4.f64;
    const double sine = ctx.f3.f64;
    const double length = ctx.f2.f64;
    const double radius = ctx.f1.f64;
    const uint32_t place = ctx.r3.u32, tip = ctx.r5.u32, direction = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double placeY = Real(place + 4);
    const double tipY = Real(tip + 4);
    const double tipZ = Real(tip + 8);
    const double placeZ = Real(place + 8);
    const double placeX = Real(place);
    const double tipX = Real(tip);
    const double directionY = Real(direction + 4);
    const double directionZ = Real(direction + 8);
    const double directionX = Real(direction);
    const double dx = Single(placeX - tipX);
    const double alongX = directionX * dx;
    const double dz = Single(placeZ - tipZ);
    const double alongZ = directionZ * dz;
    const double dy = Single(placeY - tipY);
    const double alongY = Single(directionY * dy);
    const double alongYz = Single(alongZ + alongY);
    // How far the ball is along the direction of the cone
    const double along = Single(alongX + alongYz);
    // Not behind it, not too far away, and near enough to the middle line
    // The ball touches the cone if its middle is less than "radius" away from the cone's side. Both sides of the test are squares, so that
    // no root is needed
    if (!(along < -radius) && !(along > Single(radius + length))
        && !(Single(Single(Single(radius * sine) * Real(kTwo) + along) * along
        + Single(radius * radius)) < (Single((Single(Single(dy * dy + Single(dx * dx + Single(dz * dz))) * cosine)) * cosine))))
        return 1;
    return 0;
})

// Gives which player a user of this console follows with the view.
//   In:  r3 the user, or kNone
//   Out: r3 = the player, or kNone
// (name unconfirmed)
H3_REPLACE_INT(820A06A0, user_player_get_followed, {
    const uint32_t user = ctx.r3.u32;
    if (user == kNone)
        return kNone;
    return Load32(((user + 46) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
})

// Tells whether a player can swap weapons with a computer-controlled friend: they must look at each other, both must have a weapon, and
// each must be able to take the other one's.
//   In:  r3 the player
//        r4 ally: the friend
//   Out: r3 = 1 if they can
// (name unconfirmed)
H3_REPLACE_INT(820A1698, player_can_swap_weapon_with, {
    const uint32_t player = ctx.r3.u32, ally = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kFourFifths = 0x82022510;  // 0.8: the two directions may differ by 37 degrees at most
    constexpr uint32_t kNeverSwaps = 0x20, kPlayerBytes = 880;
    const uint32_t allyData = Data(ctx, ally), actor = Load32(allyData + 364);
    if (actor == kNone || Load32(allyData + 16) != kNone)
        return 0;
    // Some kinds of characters never swap
    const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(Actor(ctx, actor) + 92));
    if (general != 0 && (Load32(general) & kNeverSwaps) != 0)
        return 0;
    // What each of them holds in the hand
    const auto WeaponInHand = [&](uint32_t data)
    {
        const uint32_t slot = Signed8(Load8(data + 602));
        return slot != kNone ? Load32(data + 608 + slot * 4) : kNone;
    };
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, kPlayerBytes);
    const uint32_t allyWeapon = WeaponInHand(allyData), playerWeapon = WeaponInHand(Data(ctx, Load32(playerData + 40)));
    if (allyWeapon == kNone || playerWeapon == kNone)
        return 0;
    // The way from the player to the friend. They must be less than 1 apart, which is 3 m
    const uint32_t way = frame.Address(8), look = frame.Address(24), allyHead = frame.Address(40);
    Call(ctx, base, object_get_head_position, Load32(playerData + 40), look);
    Call(ctx, base, object_get_head_position, ally, allyHead);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(allyHead + i) - Real(look + i)));
    Call(ctx, base, vector3d_normalize, way);
    const double distance = ctx.f1.f64;
    if (!(distance > 0.0) || !(distance < 1.0))
        return 0;
    const auto AlongWay = [&](uint32_t direction)
    {
        const double upAndSide = Single(Real(direction + 8) * Real(way + 8) + Single(Real(direction + 4) * Real(way + 4)));
        return Single(Real(direction) * Real(way) + upAndSide);
    };
    // Does the player look at the friend?
    Copy(look, Data(ctx, Load32(playerData + 40)) + 424, 12);
    if (!(AlongWay(look) > Real(kFourFifths)))
        return 0;
    // A friend that thinks for itself turns to the player anyway. Others have to look at them
    if (Load32(Data(ctx, ally) + 364) == kNone)
    {
        const uint32_t allyLook = frame.Address(40);
        Call(ctx, base, object_get_orientation, ally, allyLook, 0u);
        if (!(AlongWay(allyLook) < 0.0))
            return 0;
    }
    // It must not be busy with something else, except for one of its small movements ("ai impulse")
    if (True(Call(ctx, base, unit_has_active_stimulus, ally)) && !True(Call(ctx, base, unit_does_action, ally, actions::kAiImpulse)))
        return 0;
    // Can each take the other's weapon?
    const auto CanTake = [&](uint32_t unit, uint32_t weapon)
    {
        const uint32_t ways = frame.Address(0);
        return True(Call(ctx, base, unit_get_ways_to_take_weapon, unit, weapon, 4u, ways)) && Load8(ways + 2) != 0;
    };
    return CanTake(ally, playerWeapon) && CanTake(Load32(playerData + 40), allyWeapon) ? 1 : 0;
})

// Finds the next kind of grenades of which a unit has any.
//   In:  r3 the unit
//        r4 now: the kind that it uses now, or -1
//        r5 direction: 0: the present one is fine, 1 forward, -1 back
//   Out: r3 = the kind, or kNone
H3_REPLACE_INT(820A1A18, unit_next_grenade_kind, {
    const uint32_t unit = ctx.r3.u32, now = ctx.r4.u32, direction = ctx.r5.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t first = int16_t(now) == -1 ? 0 : now;
    uint32_t kind = first;
    uint32_t found = kNone;
    // +652 is how many it has of each of the four kinds
    do
    {
        // Has it any of this kind?
        if (int8_t(uint32_t(Load8(Signed16(kind) + data + 652))) > 0)
        {
            if (Signed16(kind) != Signed16(first) || int16_t(direction) == 0)
                return kind;
            found = kind;
        }
        // Go on to the next one, in a circle of four
        uint32_t next = 0;
        if (int16_t(direction) >= 0)
        {
            next = int16_t(kind) == 3 ? 0 : Signed16(kind) + 1;
        }
        else if (int16_t(kind) == 0)
            next = 3;
        else
            next = Signed16(kind) - 1;
        kind = Signed16(next);
    } while (kind != Signed16(first));
    return found;
})

// Writes a piece of a saved film, if the film isn't larger than 100 MB yet.
//   In:  r3 film: the film that is recorded
//        r4 data: the piece
//        r5 size: how many bytes
//   Out: r3 = 1 if everything was written
H3_REPLACE_INT(820A6508, film_write, {
    const uint32_t film = ctx.r3.u32, data = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // 104857600 bytes are 100 MB. +65544 is how many there are already, and +65965 says that the limit doesn't count
    if (Load8(film + 65965) == 0 && int32_t(Load32(film + 65544) + size) > 104857600)
        return 0;
    Store32(frame.Address(0), 0);
    Call(ctx, base, file_writer_put, film + 0x10010, data, size, frame.Address(0));
    const uint32_t written = Load32(frame.Address(0));
    Store32(film + 65544, Load32(film + 65544) + written);
    if (written == size)
        return 1;
    return 0;
})

// Lets a player who has died come back at once: they get one life if they have none left, and need not wait any longer. It is used when a
// rule says that others may come back, for example when a flag was brought home.
//   In:  r3 the player
//   Out: r3 = what the telling leaves
// (name unconfirmed)
H3_REPLACE_INT(820A8458, player_let_come_back_now, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t playerData = 0;
    // The player's data, if the player still exists
    if (player != kNone && int32_t(uint32_t(uint16_t(player))) < int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
    {
        const uint32_t entryBytes = Load32(TlsSlot(ctx, kPlayers) + 36);
        const uint32_t players = Load32(TlsSlot(ctx, kPlayers) + 68);
        const uint32_t offset = entryBytes * uint32_t(uint16_t(player));
        const uint32_t entry = offset + players;
        const uint32_t salt = SignedShort(entry);
        if (salt != 0 && salt == uint32_t(int32_t(player) >> 16))
            playerData = entry;
    }
    // +710 is how many lives they have
    const uint32_t hasNoLives = Call(ctx, base, player_has_no_lives, player);
    if (True(hasNoLives))
    {
        Store16(playerData + 710, 1);
        // Tell the other consoles: 512 stands for the lives, 2048 for the time to wait
        Call(ctx, base, player_rules_changed, Signed16(player), 512u);
    }
    // How long they must wait
    Store32(playerData + 632, 0);
    Store32(playerData + 644, 0);
    return Call(ctx, base, player_rules_changed, Signed16(player), 2048u);
})

// Makes an entry for each task of all objectives of the level. An objective is what a group of characters has to do, such as holding a
// place; its tasks are the parts of that.
H3_REPLACE_INT(820A9C00, ai_objectives_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kTaskCount = 0x828C4954, kDefinitionBytes = 20, kObjectiveBytes = 10;
    // The scenario {.., +1820 how many objectives the level has, +1824 where they are}
    const uint32_t scenario = Load32(kScenario);
    // Empty the table first. Its byte +41 says that it may be used
    Store8(TlsSlot(ctx, tls::kObjectives) + 41, 1);
    uint32_t answer = Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kObjectives));
    Store16(kTaskCount, 0);
    if (int32_t(Load32(scenario + 1820)) <= 0)
        return answer;
    uint32_t taskCount = 0;
    // (The game counts with 16 bits here)
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 1820)); i = Signed16(i + 1))
    {
        const uint32_t definition = Load32(scenario + 1824) + i * kDefinitionBytes;
        // An entry of the table: {salt, +2 where its tasks begin, +4 and +6 nothing yet, +8 (byte) 1}
        answer = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kObjectives));
        const uint32_t objective = TlsElement(ctx, tls::kObjectives, answer, kObjectiveBytes);
        Store16(objective + 4, kNone);
        Store16(objective + 6, kNone);
        Store16(objective + 2, taskCount);
        Store8(objective + 8, 1);
        // Then its tasks
        for (uint32_t task = 0; int32_t(task) < int32_t(Load32(definition + 8)); task = Signed16(task + 1))
            answer = Call(ctx, base, ai_task_initialize, i, task);
        taskCount = Signed16(taskCount + Load32(definition + 8));
    }
    Store16(kTaskCount, taskCount);
    return answer;
})

// Gives all characters of a group an objective of the level, and one of its tasks, both by name.
//   In:  r3 characters: which characters
//        r4 objective: the objective's name, as a number
//        r5 task: the task's name, as a number, or 0
//   Out: r3 = always 1
H3_REPLACE_INT(820AA500, ai_set_objective_and_task, {
    const uint32_t characters = ctx.r3.u32, objective = ctx.r4.u32, task = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t scenario = Load32(kScenario), walk = frame.Address(0);
    // Which entry of a list has this name? (The game counts with 16 bits here)
    const auto FindName = [&](uint32_t name, uint32_t count, uint32_t firstName, uint32_t entryBytes) -> uint32_t
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(count); i = Signed16(i + 1))
            if (Load32(firstName + i * entryBytes) == name)
                return i;
        return kNone;
    };
    // 20 bytes for each objective of the level, the name first
    const uint32_t objectives = Load32(scenario + 1824);
    uint32_t foundObjective = FindName(objective, Load32(scenario + 1820), objectives, 20), foundTask = kNone;
    if (foundObjective != kNone && task != 0)
    {
        // 204 bytes for each of its tasks, with the name at +136
        const uint32_t definition = objectives + foundObjective * 20;
        foundTask = FindName(task, Load32(definition + 8), Load32(definition + 12) + 136, 204);
        // There is no such task: then they get no objective at all
        if (foundTask == kNone)
            foundObjective = kNone;
    }
    // Tell each of the characters
    Call(ctx, base, ai_reference_iterator_new, characters, walk);
    while (Call(ctx, base, squad_iterator_next_filtered, walk))
        Call(ctx, base, squad_set_task, Load32(walk + 24), foundObjective, foundTask, 0u);
    return 1;
})

// Gives a name for a script thread, to show it to the game's makers.
//   In:  r3 the thread
//   Out: r3 = the name: that of its script, or a fixed one for threads of another kind
H3_REPLACE_INT(820AB1D8, script_thread_get_name, {
    constexpr uint32_t kUnknownKind = 0x8204018C, kGlobalInitialize = 0x820401A4, kConsoleCommand = 0x820401B8;
    const uint32_t thread = ctx.r3.u32;
    const uint32_t threadData = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    // 0 a script of the level, 1 the first values of the scripts' variables, 2 a command that was typed in, 3 and 4 scripts, too
    const uint32_t kind = Load8(threadData + 28);
    if (kind > 4)
        return kUnknownKind;
    if (kind != 0 && kind != 3 && kind != 4)
    {
        if (kind == 1)
            return kGlobalInitialize;
        return kConsoleCommand;
    }
    // 52 bytes for each script of the level, and the name comes first
    const uint32_t script = SignedShort(threadData + 2);
    if (script != kNone)
        return Load32(Load32(kScenario) + 1016) + script * 52;
    return kUnknownKind;
})

// Is the graphics chip still busy with the group of commands that writes these counters?
//   In:  r3 counters: the memory for them {.., +12 which group of commands writes it, or 0}
//   Out: r3 = 1 if it is, 0 if they can be read
// (name unconfirmed)
H3_REPLACE_INT(821954E8, chip_counters_are_busy, {
    const uint32_t counters = ctx.r3.u32;
    const uint32_t commandGroup = Load32(counters + 12);
    if (commandGroup == 0)
        return 0;
    return Call(ctx, base, device_is_busy_with, commandGroup);
})

// Copies 480 bytes out of memory that the graphics chip writes: what a shader has worked out for the text on the screen.
//   In:  r3 object: the memory {.., +4 where it is, .., +12 which group of commands writes it}
//        r4 out: where to put the copy
//        r6 when: gets a time far away, or 0
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82195500, chip_counters_copy, {
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, when = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // First wait until the chip has finished writing
    const uint32_t inner = Load32(object + 12);
    if (inner != 0)
        Call(ctx, base, device_wait_for, inner);
    const uint32_t data = Load32(object + 4);
    Call(ctx, base, memory_copy, out, data, 480u);
    Call(ctx, base, memory_make_visible_to_chip, data, data + 480);
    // Who asks with this wants to know how long the answer counts: for ever
    if (when != 0)
        Store32(when, 0x2AAAAAAA);
    return 0;
})

// Handles a message to the measuring tool of the game's makers: which of its keys are held, and at a tick the values of all that are.
//   In:  r3 message: 16 a key goes up, 17 it goes down, 255 a tick
//        r4 which: the key
// (name unconfirmed)
H3_REPLACE_INT(82195570, controller_sliders_input, {
    const uint32_t message = ctx.r3.u32, which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    enum Message : uint32_t
    {
        kKeyUp = 16,
        kKeyDown = 17,
        kTick = 255
    };
    constexpr uint32_t kValues = 0x827CEC6C, kIsHeld = 0x827CEC88, kKeys = 7;
    constexpr uint32_t kIsKey = 0x40000;  // marks these numbers for the tool
    if (message == kKeyUp || message == kKeyDown)
        Store8(kIsHeld + which, message == kKeyDown ? 1 : 0);
    if (message != kTick)
        return message;
    // A tick: send the value of each key that is held
    uint32_t last = message;
    for (uint32_t i = 0; i < kKeys; ++i)
        if (Load8(kIsHeld + i) != 0)
        {
            ctx.f1.f64 = ToReal(Load32(kValues + i * 4));
            last = Call(ctx, base, profiler_send_number, i | kIsKey);
        }
    return last;
})

// Sets a 16-bit number to 0.
//   In:  r3 place: where it is
//   Out: r3 = the same address
H3_REPLACE_INT(82198158, short_clear, {
    const uint32_t place = ctx.r3.u32;
    Store16(place, 0);
    return ctx.r3.u32;
})

// Calls a function for each entry of an array, from the first to the last. The compiler puts this in where an array of objects begins.
//   In:  r3 the array
//        r4 size: the size of an entry
//        r5 count: how many
//        r6 the function
H3_REPLACE_INT(82198250, array_construct, {
    const uint32_t array = ctx.r3.u32, size = ctx.r4.u32, count = ctx.r5.u32, function = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (int32_t(count - 1) < 0)
        return array;
    // The function sets one entry up, and gets its address. (It doesn't look at the other three arguments)
    for (uint32_t i = 0; i < count; ++i)
        CallIndirect(ctx, base, function, array + i * size, size, count, function);
    return ctx.r3.u32;
})

// The same for the end of an array of objects: from the last entry to the first.
//   In:  r3 the array
//        r4 size: the size of an entry
//        r5 count: how many
//        r6 the function
H3_REPLACE_INT(82198298, array_destruct, {
    const uint32_t array = ctx.r3.u32, size = ctx.r4.u32, count = ctx.r5.u32, function = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // The object's own function takes it down
    for (int32_t i = int32_t(count - 1); i >= 0; --i)
        CallIndirect(ctx, base, function, array + uint32_t(i) * size, size, count, function);
    return ctx.r3.u32;
})

// The start of the game's own code: begins a thread that watches for crashes, and then runs the game until it ends.
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(821982E8, program_main, {
    constexpr uint32_t kPlace = 0x82198338;
    GuestFrame frame(ctx, base, 16);
    const uint32_t thread = Call(ctx, base, sub_82580C78, 0u, 0xA0000u, kPlace, 0u, 0u, 0u);  // with 640 KB of stack
    if (thread != 0)
        Call(ctx, base, sub_82580C88, thread, kNone);
    Call(ctx, base, program_wait_for_ever);
    return 0;
})

// Tells whether a file lies on the part of the hard disk that the game uses for itself ("cache0:" and "cache1:"). After a change there the
// system must write out what it holds back.
//   In:  r3 path: the file's path
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821985D8, path_is_on_utility_drive, {
    const uint32_t path = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kDriveSign = 0x82000AE4, kCache0 = 0x82021314, kCache1 = 0x82021334;
    if (Load8(kHasStorage) == 0)
        return 0;
    // There must be a name of a drive in front of the ":\"
    if (Call(ctx, base, csstrstr, path, kDriveSign) <= path)
        return 0;
    // There are two such drives
    return Call(ctx, base, csstrstr, path, kCache0) != 0 || Call(ctx, base, csstrstr, path, kCache1) != 0 ? 1 : 0;
})

// Makes the system write out what it still holds back for files on the game's own part of the hard disk.
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82198870, utility_drive_flush, {
    GuestFrame frame(ctx, base, 16);
    if (Load8(kHasStorage) != 0)
        Call(ctx, base, XFlushUtilityDrive);
    return 1;
})

// Gets memory from the program's own store. This is what "new" does.
//   In:  r3 size: how many bytes
//   Out: r3 = the memory
H3_REPLACE_INT(821989E0, memory_new, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t store = Call(ctx, base, library_global_get);
    return Call(ctx, base, RtlAllocateHeap, store, 0u, size);
})

// Gives memory back to the program's own store. This is what "delete" does.
//   In:  r3 the memory, or 0
H3_REPLACE_INT(82198A18, memory_delete, {
    const uint32_t memory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (memory == 0)
        return 0;
    const uint32_t store = Call(ctx, base, library_global_get);
    return Call(ctx, base, RtlFreeHeap, store, 0u, memory);
})

// Makes the table for seams at the start of the program. A seam is where two parts of a level meet; there, both have the same corners.
//   Out: r3 = the table
H3_REPLACE_INT(82198A58, structure_seams_initialize, {
    constexpr uint32_t kName = 0x8203BCC0, kMemoryKind = 0x8274B8B4;
    GuestFrame frame(ctx, base, 16);
    // First what is known about the parts of the level, then 0x850C bytes in which the main thread writes the state of the seams
    Call(ctx, base, memory_fill, kStructureTable, 0u, 2304u);
    const uint32_t table = Call(ctx, base, seams_state_write_begin, kMemoryKind, kName, 0u, 0x850Cu);
    Store32(tls::kStructureSeams + Load32(ctx.r13.u32), table);
    return table;
})

// Forgets all seams when a level begins.
H3_REPLACE_INT(82198AB8, structure_seams_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSeams = 64, kSeamBytes = 516, kRows = 32, kRowBytes = 16;
    // No part of the level and no scene is active yet
    Store32(kActiveZones, 0);
    Store32(kActiveCinematics, 0);
    const uint32_t seams = TlsSlot(ctx, tls::kStructureSeams), links = seams + 1024;
    Call(ctx, base, memory_fill, links, 0u, uint32_t(kSeams * kSeamBytes));
    Store32(seams + 34048, 0);
    Store32(seams + 34052, 0);
    Store32(seams + 34056, 0);
    // A seam: {which two parts it joins, +16 rows}. Every row begins with four single bytes, and kNone (255) in them stands for "nothing"
    for (uint32_t i = 0; i < kSeams; ++i)
    {
        const uint32_t seam = links + i * kSeamBytes;
        Store16(seam, kNone);
        for (uint32_t row = 0; row < kRows; ++row)
            Store32(seam + 16 + row * kRowBytes, kNone);
    }
    return links;
})

// Connects parts of the level that were just loaded with the others along their seams.
//   In:  r3 parts: one bit for each new part
H3_REPLACE_INT(82198B88, structure_seams_initialize_for_new_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLevelParts = 16;
    const uint32_t partsBefore = Load32(kActiveParts), level = Load32(kScenarioTagNumber);
    uint32_t last = parts;
    // New parts first look up which seams they have
    for (uint32_t part = 0; part < kLevelParts; ++part)
    {
        const uint32_t bit = ShiftBit(part);
        if ((bit & parts) != 0 && (Load32(TlsSlot(ctx, tls::kStructureSeams) + 34056) & bit) == 0)
            last = Call(ctx, base, structure_seams_join_part, level, part);
    }
    // Then all parts, old and new, find out what is behind each seam
    for (uint32_t part = 0; part < kLevelParts; ++part)
    {
        if ((ShiftBit(part) & (partsBefore | parts)) != 0)
            last = Call(ctx, base, seams_get_open_clusters, level, TlsSlot(ctx, tls::kStructureSeams) + part * 64, part);
    }
    return last;
})

// Takes parts of the level that go away out of the seams.
//   In:  r3 parts: one bit for each part
H3_REPLACE_INT(82198C48, structure_seams_dispose_from_old_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The level's tag knows the seams of all its parts
    const uint32_t value = Load32(kScenarioTagNumber);
    uint32_t answer = parts;
    // One bit for each of the 16 parts
    for (uint32_t part = 0; part < 16; ++part)
    {
        if ((ShiftBit(part) & parts) != 0)
            answer = Call(ctx, base, structure_seams_part_goes_away, value, part);
    }
    return answer;
})

// Looks whether the level that is wanted is the one that is loaded, so that the game needn't load it again. If it is another one, the
// old one is forgotten.
//   In:  r3 campaign: the number of the campaign, or kNone if any will do
//        r4 mapNumber: the number of the map; kNone or -2 if any will do
//        r5 file: the level's file
//   Out: r3 = 1 if it is there already
// (name unconfirmed)
H3_REPLACE_INT(82198C98, level_is_loaded_already, {
    const uint32_t campaign = ctx.r3.u32, mapNumber = ctx.r4.u32, file = ctx.r5.u32;
    constexpr uint32_t kSecondMemory = 0x82946258, kSecondMemorySize = 0x8294625C;
    constexpr uint32_t kAnyMap = 0xFFFFFFFE, kReadOnly = 2;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, cache_file_tags_load, file)))
        return 0;
    // The level's own tag {.., +4 its campaign, +8 its map, ..}
    const uint32_t level = TagData(Load32(kScenarioTagNumber));
    const bool isCampaign = campaign == kNone || Load32(level + 4) == campaign;
    const bool isMap = mapNumber == kNone || mapNumber == kAnyMap || Load32(level + 8) == mapNumber;
    if (isCampaign && isMap)
    {
        Call(ctx, base, level_reset_loaded_tags);
        // It is there. Two pieces of its memory are protected against writing again. That can't be done with memory that has large pages (16 MB):
        // its address is the one by which the processor sees the chip's memory
        const auto Protect = [&](uint32_t memoryAt, uint32_t sizeAt) {
            if (const uint32_t memory = Load32(memoryAt); AddressForProcessor(memory) != memory)
                Call(ctx, base, XPhysicalProtect, memory, Load32(sizeAt), uint32_t(kReadOnly));
        };
        Protect(kLevelPartitionMemory, kLevelPartitionSize);
        Protect(kSecondMemory, kSecondMemorySize);
        return 1;
    }
    // Another one: nothing is loaded any more
    Call(ctx, base, cache_file_tags_unload);
    Store32(kScenarioTagNumber, kNone);
    Store32(kScenario, 0);
    Store32(kGameGlobalsTag, 0);
    Store32(kZoneSet, kNone);
    Store32(kActiveParts, 0);
    return 0;
})

// Forgets the loaded level.
//   Out: r3 = what the closing of its file leaves
// (name unconfirmed)
H3_REPLACE_INT(82198E00, level_unload, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, stream_set_no_level);
    const uint32_t result = Call(ctx, base, cache_file_tags_unload);
    // Nobody may use the level's tags from here on
    Store32(kScenarioTagNumber, kNone);
    Store32(kScenario, 0);
    Store32(kGameGlobalsTag, 0);
    Store32(kZoneSet, kNone);
    Store32(kActiveParts, 0);
    return result;
})

// Works out which parts of the level have to be loaded and which can go, for another set of parts ("zone set"), and then changes to it.
//   In:  r3 zoneSet: the set
//   Out: r3 = what the change leaves
H3_REPLACE_INT(82199260, zone_set_choose, {
    const uint32_t zoneSet = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSetBytes = 36;
    const uint32_t scenario = Load32(kScenario), zones = frame.Address(0);
    // A set in the scenario: {name, .., +12 its parts, +16 the zones it needs, +20 the zones it forbids, +24 ..}
    const auto OfSet = [&](uint32_t at) { return zoneSet != kNone ? Load32(Load32(scenario + 88) + zoneSet * kSetBytes + at) : 0; };
    const uint32_t wanted = OfSet(12), toAdd = OfSet(16), toRemove = OfSet(20), active = Load32(kActiveZones);
    // What is there now
    const uint32_t game = TlsSlot(ctx, kGame), partsNow = Load32(game + 4), zonesNow = Load32(game + 8), cutscenesNow = Load32(game + 12);
    // For the loader: the zones and the cutscenes that are loaded now, and those that shall be. The cutscenes stay as they are
    Store32(zones, zonesNow);
    Store32(zones + 4, cutscenesNow);
    Store32(zones + 12, cutscenesNow);
    Store32(zones + 8, (toAdd | zonesNow) & ~toRemove);
    return Call(ctx, base, game_change_structure_bsps, zoneSet, partsNow, wanted, wanted | active, zones, active);
})

// Waits for ever. The program comes here when the game has ended: a console game has nowhere to go back to, it only stops when the console
// is switched off or starts another program.
// (name unconfirmed)
H3_REPLACE_INT(8219A308, program_wait_for_ever, {
    while (true)
        std::this_thread::sleep_for(std::chrono::seconds(1));  // (the original goes round without a rest)
    return ctx.r3.u32;
})
