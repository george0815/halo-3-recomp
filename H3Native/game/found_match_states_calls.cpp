// Functions for the states that follow when players for a match were found: telling the server, choosing the host, choosing the map,
// ending the match, and showing the results to all.
//
// What a console does in the network is a chain of states, the "life cycle" (names and numbers in types/network_names.h). Here are the
// states 12 (all sign the match), 13 (choose the host), 14 (choose the map), 15 (play), 16 (write the results) and 17 (after the match).
// Each state is an object {functions, .., +12 the life cycle, .., +40 one bit for each step that is done, +44 when it began}.
// The life cycle: {.., +80 the group's session, .., +88 the match's session, .., +96 (byte) another state is wanted, +100 which one,
// +104 how many bytes it gets, +108 those bytes}. A session: {.., +20272 bit 0: it has a mode, +20280 that mode, set by the leader}.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208D9C8, network_get_game_mode);
H3_GAME_FUNCTION(82090A28, session_describe_to_others);
H3_GAME_FUNCTION(821264E8, network_sessions_active);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(8224A860, report_multiplayer_send);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B0C68, session_choose_who_may_join);
H3_GAME_FUNCTION(823B5A50, map_choice_set);
H3_GAME_FUNCTION(823C4C78, statistics_send_results);
H3_GAME_FUNCTION(823C4D80, statistics_send_start);
H3_GAME_FUNCTION(823C4F00, statistics_get_state);
H3_GAME_FUNCTION(823C96C8, session_set_places);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CBC88, session_all_consoles_have_flag);
H3_GAME_FUNCTION(823CBD38, session_any_console_has_flag);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823DD2E8, playlist_get_least_players);
H3_GAME_FUNCTION(823DD4A8, life_cycle_leave_match_session);
H3_GAME_FUNCTION(823DE560, lobby_choose_playlist);
H3_GAME_FUNCTION(823DE720, session_all_are_in_main_menu);
H3_GAME_FUNCTION(823DE8A0, matchmaking_make_teams);
H3_GAME_FUNCTION(823DEDD0, search_progress_set);
H3_GAME_FUNCTION(823E1048, session_begin_change_of_host);
H3_GAME_FUNCTION(823E8890, registering_history_is_done);
H3_GAME_FUNCTION(823E9920, life_cycle_voting_update_loading);
H3_GAME_FUNCTION(823E9CD0, voting_update_while_open);
H3_GAME_FUNCTION(823E9EC0, voting_update_after);
H3_GAME_FUNCTION(823EA068, voting_choose_match);
H3_GAME_FUNCTION(823EA270, voting_load_rules);
H3_GAME_FUNCTION(823EA398, voting_load_map_variant);
H3_GAME_FUNCTION(823EA4B0, voting_load_files);
H3_GAME_FUNCTION(823EB2B8, found_match_send_results);
H3_GAME_FUNCTION(823EB3D0, session_find_first_real_user);
H3_GAME_FUNCTION(823EBD18, matchmaking_give_match_up);
H3_GAME_FUNCTION(823EBD68, results_update_leader);
H3_GAME_FUNCTION(823EC0E8, results_update_party);
H3_GAME_FUNCTION(823EC868, results_get_countdown);
H3_GAME_FUNCTION(823EC908, results_find_group_of_console);
H3_GAME_FUNCTION(823EC9B8, results_party_may_go);
H3_GAME_FUNCTION(823ECB80, party_note_idle_leader);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823F7940, party_note_changed_settings);
H3_GAME_FUNCTION(823F8B20, session_settings_have_arrived);
H3_GAME_FUNCTION(823FDA08, system_session_set_places);
H3_GAME_FUNCTION(823FDF00, system_session_begin_game);
H3_GAME_FUNCTION(823FDFB0, system_session_end_game);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(82400D30, user_is_idle);
H3_GAME_FUNCTION(82400F70, console_network_note_changes);
H3_GAME_FUNCTION(82402E88, registering_ask_for_history);
H3_GAME_FUNCTION(82406D00, remote_join_cancel);
H3_GAME_FUNCTION(82406DF8, party_ask_to_join);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(82412E50, shared_changed_map_set_all);
H3_GAME_FUNCTION(82413140, shared_match_rules_set);
H3_GAME_FUNCTION(824151F0, shared_match_start_set_all);
H3_GAME_FUNCTION(8243CDB8, gathering_state_fill);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(8257C118, match_weigh_repeated_opponents);
H3_GAME_FUNCTION(8257C2D0, recent_entries_add);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNoFacts = 0x820266C0;  // facts for the next state: nothing
    constexpr uint32_t kProgramNumber = 0x8279E200;  // the number of this version of the program
    constexpr uint32_t kGatheringBits = 0x82F1F720;  // the steps that are done while players are gathered
    constexpr uint32_t kChoosingBits = 0x82F24118;  // the steps that are done while the match is put together
    constexpr uint32_t kIsInLobby = 0x83090D4C;  // 1 when a lobby was opened
    constexpr uint32_t kRulesFileIsComing = 0x8316F4DC;  // (byte) 1 while the server still sends the file with the rules
    constexpr uint32_t kMapFileIsComing = 0x83170680;  // (byte) 1 while the server still sends the file with the changed map
    constexpr uint32_t kRulesFromServerBits = 0x8317F74C;  // (byte) in the rules from the server; bit 0: with teams
    constexpr uint32_t kMapFromServerLevel = 0x8317F9B0;  // in the changed map from the server: which level it belongs to

    // What time is it, in milliseconds? The clock may be held at one time
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // The steps that the state in which the results are shown has done: bits of its 2 bytes at +40
    enum ResultSteps : uint32_t
    {
        kPartyIsOpen = 1 << 2,       // this party lets the others in, and has told them where it is
        kIsJoining = 1 << 3,         // this party is on its way into another one
        kPartyIsDecided = 1 << 5,    // it is clear who goes on with whom
        kNumberIsNoted = 1 << 7,     // the number of the party's session was noted when the time was over
        kWaitsForServer = 1 << 8     // it waits for what the server has to send
    };

    // The steps that the state in which the map is chosen has done: bits of its byte at +40
    enum VotingSteps : uint32_t
    {
        kChoosesMatch = 1 << 0,  // another match has to be taken
        kLoadsFiles = 1 << 1,    // the match is chosen; its files are being loaded
        kTimeCounts = 1 << 2,    // everybody was there
        kHasRules = 1 << 3,
        kHasMap = 1 << 4
    };

    // One of the sessions that this console is in (kPartySession or kOtherSession), or 0 if it isn't open
    uint32_t OpenSession(uint32_t which)
    {
        const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(which) : 0;
        return session != 0 && Load32(session + 424440) != 0 ? session : 0;
    }

    // Messages to other consoles can be kept back for a while. For which session are those that are kept now?
    enum MessagesFor : uint32_t
    {
        kForNobody = 0,
        kForLobby = 1,
        kForMatchLater = 2,  // the match's session, but it is too early to send any
        kForMatch = 3,
        kForNobodyNow = 4
    };

    // From now on messages are kept for another session: sends what was kept until now
    void KeepMessagesFor(PPCContext& ctx, uint8_t* base, uint32_t session)
    {
        if (Load32(kMessagesAreKept) != session)
            Call(ctx, base, session_send_kept_messages);
        Store32(kMessagesAreKept, session);
    }

    // A step on the way to the match ends: notes how long it took. If the usual step doesn't follow, the way ends here: notes that for
    // the report {+8 the players have stopped it, +9.. (one byte for each step) here it ended}
    //   secondsAt: where the time goes in the manager; failedAt: this step's place in the report
    void EndStep(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t next, uint32_t secondsAt, uint32_t usualNext, uint32_t failedAt)
    {
        constexpr uint32_t kReport = 128, kStoppedBits = 420980, kStopped = 0x66C78;
        const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), report = manager + kReport;
        if (!True(Call(ctx, base, session_is_host, lobby)))
            return;
        const uint32_t began = Load32(state + 44);
        Store32(manager + secondsAt, uint32_t(int32_t(Now(ctx, base) - began) / 1000));
        if (Load32(next + 8) == usualNext)
            return;
        if ((Load32(lobby + kStoppedBits) & 1) != 0 && Load8(lobby + kStopped) != 0)
            Store8(report + 8, 1);
        Store8(report + failedAt, 1);
        Call(ctx, base, gathering_state_fill, report);
    }
}

// Too few or too many players of the wrong kinds are there: looks for the smallest group without which teams can be made.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = the consoles to throw out, one bit each, or 0
// (name unconfirmed)
H3_REPLACE_INT(823E7358, matchmaking_find_players_to_drop, {
    constexpr uint32_t kTeamsDoNotWork = 18, kMostConsoles = 16, kMostPlayers = 16;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1088);
    const uint32_t match = Load32(Load32(state + 12) + 88);
    // Who is there {.., +4 how many players, +8 which entries are used, +12 for each console {console, party}, .., +460 how many parties,
    // .., +472 for each party (32 bytes) {how many players, ..}}
    const uint32_t group = frame.Address(0);
    if (Call(ctx, base, matchmaking_describe_group, match, group) != kTeamsDoNotWork)
        return 0;
    const uint32_t playlist = Load32(kOnlineSettings), kind = Load32(playlist + 60);
    if (kind != 2 && kind != 3)
        return 0;
    // Would teams be possible if these parties were not there?
    const auto CanMakeTeams = [&](uint32_t without) { return True(Call(ctx, base, matchmaking_make_teams, state, 0u, without)); };
    const uint32_t least = Call(ctx, base, playlist_get_least_players, playlist);
    if (int32_t(Load32(group + 4)) <= int32_t(least) || CanMakeTeams(0))
        return 0;

    const auto IsUsed = [&](uint32_t i) { return (Load32(group + 8) & ShiftBit(i)) != 0; };
    const auto Console = [&](uint32_t i) { return Load32(group + 12 + i * 8); };
    const auto Party = [&](uint32_t i) { return Load32(group + 16 + i * 8); };
    // The own party stays
    const uint32_t ownConsole = Load32(match + 19092);
    uint32_t ownParty = kNone;
    for (uint32_t i = 0; i < kMostConsoles && ownParty == kNone; ++i)
        if (IsUsed(i) && Console(i) == ownConsole)
            ownParty = Party(i);

    // Leave out one party after the other, the smallest first, until it works
    const int32_t partyCount = int32_t(Load32(group + 460));
    uint32_t left = 0;
    bool isFound = false;
    for (uint32_t size = 1; size < kMostPlayers && !isFound; ++size)
        for (uint32_t party = 0; int32_t(party) < partyCount && !isFound; ++party)
        {
            if (party == ownParty || Load32(group + 472 + party * 32) != size)
                continue;
            left |= ShiftBit(party);
            isFound = CanMakeTeams(left);
        }
    if (!isFound)
        return 0;
    uint32_t consoles = 0;
    for (uint32_t i = 0; i < kMostConsoles; ++i)
        if (IsUsed(i) && (ShiftBit(Party(i)) & left) != 0)
            consoles |= ShiftBit(Console(i));
    return consoles;
})

// The host sets the plan for a match (432 bytes). If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +44 the plan
//        r4 choice: the new plan
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823E7620, match_plan_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kPlanBytes = 432;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Is it the plan that is there now? Bit 0 of +40 says that there is one
    const uint32_t plan = setting + 44;
    bool isSame = (Load32(setting + 40) & 1) != 0;
    for (uint32_t i = 0; isSame && i < kPlanBytes; ++i)
        isSame = Load8(plan + i) == Load8(choice + i);
    if (isSame)
        return 1;
    // It is new: copy it, and note that no console has it yet
    Call(ctx, base, memory_copy, plan, choice, kPlanBytes);
    Store32(setting + 40, Load32(setting + 40) | 1);
    SetToZero(setting + 24, 16);
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// The state in which the best host is looked for: when that is done, the host also becomes the leader, and the next state is told to
// all.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E76F0, life_cycle_choosing_host_update, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t match = Load32(Load32(state + 12) + 88), isHost = Call(ctx, base, session_is_host, match);
    if (!True(isHost))
        return isHost;
    // The menu shows that this is step 3 of the search; the other seven numbers aren't used in this step
    const uint32_t progress = frame.Address(0);
    Store32(progress, 3);
    for (uint32_t i = 4; i < 32; i += 4)
        Store32(progress + i, 0);
    uint32_t leftover = Call(ctx, base, search_progress_set, match + 0x66CB0, progress);
    // Bit 1 of +40: the best host has been looked for
    if ((Load8(state + 40) & 1) == 0)
    {
        leftover = Call(ctx, base, session_begin_change_of_host, match, 1u, state + 49, state + 48);
        if (!True(leftover))
            return leftover;
        // The host becomes the leader, too, if the session is in the middle of a match. +40 and +19096 count the changes, so that all are told
        const uint32_t matchState = Load32(match + 424440);
        if (matchState >= 4 && matchState < 10 && True(Call(ctx, base, session_is_host, match)))
        {
            const uint32_t ownPeer = Load32(match + 19092);
            if (Load32(match + 44) != ownPeer)
            {
                Store32(match + 44, ownPeer);
                Store32(match + 40, Load32(match + 40) + 1);
                Store32(match + 19096, Load32(match + 19096) + 1);
            }
        }
        Store8(state + 40, Load8(state + 40) | 1);
    }
    // Go on when everybody is there: 12 is the number of the next state
    const uint32_t allAreReady = Call(ctx, base, session_peers_are_established, match + 32);
    return !True(allAreReady) ? allAreReady : Call(ctx, base, session_parameter_set_number, match + 0x4F08, 12u);
})

// The state in which the best host is looked for begins: notes the time.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E79B0, life_cycle_choosing_host_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12);
    const uint32_t match = Load32(manager + 88);
    Call(ctx, base, life_cycle_leave_match_session, state);
    const uint32_t isHost = Call(ctx, base, session_is_host, match);
    Store8(state + 49, isHost);
    if (Load8(kClockIsHeld) != 0)
    {
        Store32(state + 44, Load32(kHeldTime));
        Store8(state + 48, 0);
        Store8(state + 40, 0);
        Call(ctx, base, session_choose_who_may_join, 3u);
        KeepMessagesFor(ctx, base, kForNobodyNow);
        return ctx.r3.u32;  // whatever the last function left
    }
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(state + 44, now);
    Store8(state + 48, 0);
    Store8(state + 40, 0);
    Call(ctx, base, session_choose_who_may_join, 3u);
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which the best host is looked for ends: notes how long it took.
//   In:  r3 state: the state of the console's life cycle
//        r4 next: the next state
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E7A60, life_cycle_choosing_host_end, {
    constexpr uint32_t kSeconds = 276, kVoting = 14, kEndedHere = 13;
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    EndStep(ctx, base, state, next, kSeconds, kVoting, kEndedHere);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which the match is told to the server (12, arbitration): says which state comes next.
//   In:  r3 state: the state of the console's life cycle {.., +12 the life cycle {.., +80 the group's session, .., +88 the match's, .., +96
//        (byte) another state is wanted, +100 which, +104 how many bytes it needs, +108 those}}
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
// (name unconfirmed)
H3_REPLACE_INT(823E80D8, life_cycle_registering_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12);
    const uint32_t match = Load32(manager + 88);
    const uint32_t lobby = Load32(manager + 80);
    // What the session does at the moment (setting "session-mode")
    const uint32_t mode = (Load32(match + 20272) & 1) != 0 ? Load32(match + 20280) : 0;
    uint32_t answer = 0;
    const uint32_t modeMinusTwo = mode - 2;
    switch (modeMinusTwo)
    {
    case 0:
    case 1:
    case 10:
    {
        // 2, 3 and 12: all have signed. The next state looks for the best host (13); it needs no facts
        Store32(manager + 104, 0);
        Store8(manager + 96, 1);
        Store32(manager + 100, 13);
        Store32(manager + 108, 0);
        Store32(manager + 112, 0);
        Store32(manager + 116, 0);
        Store32(manager + 120, 0);
        const uint32_t bytesForNext = Load32(manager + 104);
        if (int32_t(bytesForNext) <= 0)
            return 2;
        const uint32_t factsForNext = manager + 108;
        Call(ctx, base, memory_copy, factsForNext, 0u, bytesForNext);
        return 2;
    }
    case 8:
    case 9:
    {
        // 10: the match was given up. The leader of the group lets it search again (6)
        if (modeMinusTwo == 8)
        {
            const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
            if (True(isHost))
                Call(ctx, base, session_parameter_set_number, lobby + 0x4F08, 6u);
        }
        if ((Load32(lobby + 20272) & 1) == 0)
            return 0;
        const uint32_t lobbyMode = Load32(lobby + 20280);
        if (lobbyMode != 6)
        {
            // The group still takes part in a match: stay
            if (lobbyMode == 9)
                return 1;
            return 0;
        }
        Store8(manager + 96, 1);
        // The search begins anew (7), with 12 bytes of facts: nothing is known
        Store32(manager + 100, 7);
        Store32(manager + 104, 12);
        Store32(manager + 108, 0);
        Store32(manager + 112, 0);
        Store32(manager + 116, 0);
        Store32(manager + 120, 0);
        const uint32_t size = Load32(manager + 104);
        // Tell the next state what it needs
        if (int32_t(size) > 0)
        {
            const uint32_t facts = manager + 108;
            Call(ctx, base, memory_copy, facts, kNoFacts, size);
        }
        return 2;
    }
    default:
        return 0;
    }
    return answer;
})

// The state in which the match is told to the server begins: nobody can join any more.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E8250, life_cycle_registering_begin, {
    constexpr uint32_t kFromHost = 1, kNobodyMayJoin = 256;
    // In a session: the list of the consoles, and in it how often the lead and the places have changed, and how many places there are
    constexpr uint32_t kMembers = 32, kPlaceChanges = 40, kOpenPlaces = 52, kPrivatePlaces = 56, kSetting = 60, kIsNew = 61;
    constexpr uint32_t kListChanges = 19096, kParameter = 0x4F08, kSystemSession = 426736;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Leave what isn't needed, and begin with nothing: no step done, no facts about the players
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store32(state + 40, 0);
    Call(ctx, base, memory_fill, state + 56, 0u, 392u);
    Store32(state + 44, Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds));
    Store32(state + 48, 0);
    const uint32_t match = Load32(Load32(state + 12) + 88);
    if (True(Call(ctx, base, session_is_host, match)))
    {
        // The host closes the session of the match: no place is free any more, and tells it to the network service of the console
        Call(ctx, base, party_note_changed_settings, match + kParameter, kNobodyMayJoin);
        Store32(state + 40, Load32(state + 40) | 1);
        Call(ctx, base, session_set_places, match + kMembers, 0u, 0u, 0u);
        const uint32_t session = Load32(match + kMembers);
        Store8(match + kIsNew, 1);
        Call(ctx, base, system_session_set_places, Load32(session + kSystemSession), Load32(match + kOpenPlaces),
            Load32(match + kPrivatePlaces), Load8(match + kSetting), kFromHost);
        Store32(match + kPlaceChanges, Load32(match + kPlaceChanges) + 1);
        Store32(match + kListChanges, Load32(match + kListChanges) + 1);
    }
    // The lobby is closed, too. Messages that were kept for another reason are sent now
    Call(ctx, base, session_choose_who_may_join, 3u);
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return 0;
})

// The state in which the match is told to the server ends: notes how long it took, and what has failed.
//   In:  r3 state: the state of the console's life cycle
//        r4 next: the next state
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E8388, life_cycle_registering_end, {
    constexpr uint32_t kSeconds = 272, kChoosingHost = 13, kReport = 128, kStoppedBits = 420980, kStopped = 0x66C78;
    constexpr uint32_t kIsRegistered = 1 << 18, kHasFailed = 1 << 16;  // steps
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), report = manager + kReport;
    if (!True(Call(ctx, base, session_is_host, lobby)))
        return ctx.r3.u32;
    const uint32_t began = Load32(state + 44);
    Store32(manager + kSeconds, uint32_t(int32_t(Now(ctx, base) - began) / 1000));
    if (Load32(next + 8) == kChoosingHost)
        return ctx.r3.u32;

    // The way to the match ends here. Why? For the report {+8 the players have stopped it, +11 it ended in this step, +12 the service
    // has refused it, +16 it took too long to register the match, +17 .. or for the others to do the same}
    if ((Load32(lobby + kStoppedBits) & 1) != 0 && Load8(lobby + kStopped) != 0)
        Store8(report + 8, 1);
    const auto IsRegistered = [&] { return (Load32(state + 40) & kIsRegistered) != 0; };
    const auto TookTooLong = [&](uint32_t sinceAt, uint32_t limit) {
        const uint32_t since = Load32(sinceAt);
        return int32_t(Now(ctx, base) - since) >= int32_t(Load32(limit) * 1000);
    };
    if (!IsRegistered() && TookTooLong(state + 44, kRegisteringSeconds))
        Store8(report + 16, 1);
    else if (IsRegistered() && TookTooLong(state + 48, kRegisteredSeconds))
        Store8(report + 17, 1);
    Store8(report + 11, 1);
    if ((Load32(state + 40) & kHasFailed) != 0)
        Store8(report + 12, 1);
    return Call(ctx, base, gathering_state_fill, report);
})

// Before a match: asks the server for the older results of all players, and waits for the answer.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E8530, registering_fetch_history, {
    // What was done already (bits at +40), and the state of the service
    enum Steps : uint32_t { kWasAsked = 2, kWaits = 4, kHasFailed = 0x100 };
    enum Service : uint32_t { kIdle = 0, kWorks = 1, kHasAnswer = 2, kFailed = 3 };
    constexpr uint32_t kSteps = 40, kResults = 56, kResultsSize = 392;
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12), steps = Load32(state + kSteps), match = Load32(manager + 88);
    const uint32_t systemSession = Load32(match + 426736);
    const auto Note = [&](uint32_t step) { Store32(state + kSteps, Load32(state + kSteps) | step); };
    // The match goes on without the results
    const auto GiveUp = [&] {
        const uint32_t answer = Call(ctx, base, registering_history_is_done, state);
        Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 8);
        Note(kHasFailed);
        return answer;
    };

    uint32_t answer = state;
    if ((steps & kWasAsked) == 0 && Load32(kHistoryState) == kWorks)
    {
        // The service still works for somebody else: wait
        if ((steps & kWaits) == 0)
            Store32(state + kSteps, steps | kWaits);
    }
    else if ((steps & kWasAsked) == 0)
    {
        // Ask for the results of these players, with the number that all sign the match with
        const h3::native::Whole matchNumber{Load64((Load32(match + 416320) & 1) != 0 ? match + 0x65A48 : 0)};
        if ((steps & kWaits) != 0)
            Store32(state + kSteps, Load32(state + kSteps) & ~uint32_t(kWaits));
        answer = Call(ctx, base, registering_ask_for_history, systemSession, matchNumber);
        if (!True(answer))
            answer = GiveUp();
        Note(kWasAsked);
    }

    // Is the answer there?
    if ((Load32(state + kSteps) & (kWasAsked | kHasFailed)) != kWasAsked)
        return answer;
    const uint32_t service = Load32(kHistoryState);
    if (service == kIdle || service == kFailed)
        return GiveUp();
    if (service != kHasAnswer)
        return answer;
    // It has to be the one for this match
    if (systemSession != Load32(kHistoryUser))
        return GiveUp();
    Call(ctx, base, memory_copy, state + kResults, kHistoryValues, kResultsSize);
    return Call(ctx, base, registering_history_is_done, state);
})

// Notes that the older results of the players are there, or can't be had.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E8890, registering_history_is_done, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 2 in the report about the search, bit 3 of this state's steps
    Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 4);
    Store32(state + 40, Load32(state + 40) | 8);
    const uint32_t isHost = Call(ctx, base, session_is_host, Load32(Load32(state + 12) + 88));
    // The host has one more step to do with it (bit 4)
    if (!True(isHost))
        return isHost;
    Store32(state + 40, Load32(state + 40) | 16);
    return isHost;
})

// Before a match: tells the network service of the console that a match begins, and waits for the answer.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E8900, registering_begin_match, {
    // How far this is (bits of the state)
    constexpr uint32_t kHasBegun = 1 << 9, kIsDone = 1 << 10, kHasFailed = 1 << 11;
    // What the network service says about a session
    constexpr uint32_t kServiceIsBusy = 1 << 8, kServiceIsDone = 1 << 9, kServiceHasFailed = 1 << 10;
    constexpr uint32_t kRegistered = 64, kNotRegistered = 128;  // bits for the statistics about looking for a match
    constexpr uint32_t kMemberIsReady = 7;                    // a bit of each console of a session
    constexpr uint32_t kSystemSession = 426736;                // in a session: the number of the console's own session
    const uint32_t state = ctx.r3.u32, bits = state + 40;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), party = Load32(manager + 80);
    const uint32_t systemSession = Load32(match + kSystemSession);
    const auto SetBit = [](uint32_t word, uint32_t bit) { Store32(word, Load32(word) | bit); };
    // Begin with the match and with the party that came here together
    if ((Load32(bits) & kHasBegun) == 0)
    {
        Call(ctx, base, system_session_begin_game, systemSession);
        Call(ctx, base, system_session_begin_game, Load32(party + kSystemSession));
        SetBit(bits, kHasBegun);
    }
    // Is there an answer?
    if ((Load32(bits) & (kIsDone | kHasFailed)) == 0)
    {
        const uint32_t answer = frame.Address(0);
        Call(ctx, base, system_session_get_flags, answer, systemSession);
        const uint32_t service = Load16(answer);
        const bool isDone = (service & kServiceIsDone) != 0;
        if ((service & kServiceIsBusy) == 0 && (isDone || (service & kServiceHasFailed) != 0))
        {
            SetBit(kReportMatchmakingBits, isDone ? kRegistered : kRegistered | kNotRegistered);
            SetBit(bits, isDone ? kIsDone : kIsDone | kHasFailed);
        }
    }
    // The host gives up if one of the consoles says that it can't
    if (True(Call(ctx, base, session_is_host, match)) && True(Call(ctx, base, session_any_console_has_flag, match + 32, kMemberIsReady)))
        Call(ctx, base, matchmaking_give_match_up, state);
    return 0;
})

// Before a match: sends the start of the match to the server with all players, and waits for the answer.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E8A48, registering_send_start, {
    const uint32_t state = ctx.r3.u32;
    // The steps at +40: sent, done, it has failed, it waits until the server is free
    constexpr uint32_t kWasSent = 1 << 12, kIsDone = 1 << 13, kHasFailed = 1 << 14, kWaits = 1 << 15;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t match = Load32(Load32(state + 12) + 88), systemSession = Load32(match + 426736), stepsAt = state + 40;
    if ((Load32(stepsAt) & kWasSent) == 0)
    {
        // 1: another request still runs
        if (Call(ctx, base, statistics_get_state) == 1)
            Store32(stepsAt, Load32(stepsAt) | kWaits);
        else
        {
            Store32(stepsAt, Load32(stepsAt) & ~kWaits);
            // Which playlist it is, and who takes part since the beginning
            const uint32_t playlist = (Load32(match + 420784) & 1) != 0 ? match + 0x66BB4 : 0;
            const uint32_t players = (Load32(match + 21088) & 1) != 0 && Load8(match + 21096) != 0 ? match + 0x52D8 : 0;
            // The numbers of the playlist and the players go into the report: its number, +3 is it ranked, +6 has it teams, and five others. (Some of
            // them are handed over on the stack)
            Store32(frame.Address(12), players);
            Store32(frame.Address(4), Load32(playlist + 32));
            ctx.f1.f64 = Real(playlist + 12);
            ctx.f2.f64 = Real(playlist + 16);
            Call(ctx, base, statistics_send_start, systemSession, Load16(playlist), Load8(playlist + 3), Load8(playlist + 6), Load32(playlist + 8),
                0u, 0u, Load32(playlist + 24));
            Store32(stepsAt, Load32(stepsAt) | kWasSent);
        }
    }
    const uint32_t steps = Load32(stepsAt);
    if ((steps & kWasSent) != 0 && (steps & kIsDone) == 0)
    {
        // Is it done? 1 it still runs, 2 all requests have ended
        const uint32_t requests = Call(ctx, base, statistics_get_state);
        if (requests == 2)
        {
            Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 256);
            Store32(stepsAt, Load32(stepsAt) | kIsDone);
        }
        // Nothing was asked at all: that counts as a failure. (Bit 6 of the report and bit 10 belong to another step; the original sets them here,
        // too)
        else if (requests == 0)
        {
            Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 64 | 512);
            Store32(stepsAt, Load32(stepsAt) | 1024 | kHasFailed);
        }
    }
    const uint32_t isHost = Call(ctx, base, session_is_host, match);
    if (!True(isHost))
        return isHost;
    // Flag 9 of a console: it couldn't do this step. Then the match is given up
    const uint32_t hasFailed = Call(ctx, base, session_any_console_has_flag, match + 32, 9u);
    return True(hasFailed) ? Call(ctx, base, matchmaking_give_match_up, state) : hasFailed;
})

// Says whether all consoles have done all steps before the match, and without an error.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823E8C10, registering_is_done, {
    const uint32_t state = ctx.r3.u32;
    constexpr uint32_t kSettingOfRank = 1 << 8;
    // Flags of a console: it has told the network service about the match, it has told the server
    constexpr uint32_t kHasBegun = 6, kHasSent = 8;
    GuestFrame frame(ctx, base, 64);
    const uint32_t steps = Load32(state + 40), match = Load32(Load32(state + 12) + 88);
    // A step has one bit for "done", most have another one for "with an error"
    const auto IsDone = [steps](uint32_t done) { return (steps >> done & 1) != 0; };
    const auto IsFine = [&](uint32_t done, uint32_t error) { return IsDone(done) && !IsDone(error); };
    const auto AllHave = [&](uint32_t flag) { return True(Call(ctx, base, session_all_consoles_have_flag, match + 32, 0u, flag)); };
    // The older results of the players are here
    const bool hasHistory = IsFine(3, 8);
    // Everybody has got what the players can win or lose. (That is setting 8 of the session)
    const bool hasSettings = IsDone(7) && True(Call(ctx, base, session_settings_have_arrived, match + 0x4F08, kSettingOfRank));
    // The network service knows about the match, and then the server, too; from every console
    const bool hasBegun = IsFine(10, 11) && AllHave(kHasBegun);
    const bool hasSent = IsFine(13, 14) && AllHave(kHasSent);
    return hasHistory && hasSettings && hasBegun && hasSent ? 1 : 0;
})

// Before a match: calculates for the players of this console what they can win or lose against the others, and tells it to all.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E8E18, registering_calculate_risk, {
    constexpr uint32_t kMemberBytes = 312, kUserFileBytes = 4056;
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t mayLoseAt = frame.Address(16), percentAt = frame.Address(20), opponents = frame.Address(32);
    const uint32_t match = Load32(Load32(state + 12) + 88), members = match + 32;
    const uint32_t playlist = (Load32(match + 420784) & 1) != 0 ? match + 420788 : 0;
    const uint32_t ownConsole = Load32(match + 19092);
    // Members of the session: 312 bytes each {.., +4540 which console, .., +4556 which user, .., +4624 the account, .., +4792 the team}
    const auto Member = [members](uint32_t player) { return members + player * kMemberBytes; };

    for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members); player != kNone;
         player = Call(ctx, base, bit_vector16_next_set_4524, members, player))
    {
        const uint32_t member = Member(player);
        if (Load32(member + 4540) != ownConsole)
            continue;
        // The accounts of all who play against this one
        const uint32_t team = Load32(member + 4792);
        uint32_t count = 0;
        for (uint32_t other = Call(ctx, base, bit_vector16_first_set_4524, members); other != kNone;
             other = Call(ctx, base, bit_vector16_next_set_4524, members, other))
        {
            if (Load32(Member(other) + 4792) != team)
                Store64(opponents + count++ * 8, Load64(Member(other) + 4624));
        }
        // Note them as opponents of this user. Who plays too often against the same ones wins less (+44 to +56 of the playlist)
        uint32_t mayLose = 1, percent = 100;
        Store32(percentAt, 0);
        Store8(mayLoseAt, 0);
        if (int32_t(count) > 0 && int32_t(Load32(playlist + 44)) > 0)
        {
            Call(ctx, base, recent_entries_add, Load32(member + 4556), uint32_t(Load16(playlist)), opponents, count);
            Store32(frame.Address(12), mayLoseAt);
            Store32(frame.Address(4), percentAt);
            Call(ctx, base, match_weigh_repeated_opponents, Load32(member + 4556), uint32_t(Load16(playlist)), Load32(playlist + 44),
                Load32(playlist + 48), Load32(playlist + 52), Load32(playlist + 56), opponents, count);
            mayLose = Load8(mayLoseAt);
            percent = Load32(percentAt);
        }
        // The file of the user {(byte) bits: 1 it is there, 2 the match can't be lost, .., how many percent the match counts}. Both go to the
        // others together with how the player looks
        if (const uint32_t user = Load32(member + 4556); (Load8(kUserFilesUsers + user * kUserFileBytes) & 1) != 0)
        {
            Store32(kUserFilesUserRisk + user * kUserFileBytes, percent);
            Call(ctx, base, user_send_looks, user);
        }
        const uint32_t user = Load32(member + 4556), file = kUserFilesUsers + user * kUserFileBytes;
        if (const uint32_t bits = Load8(file); (bits & 1) != 0)
        {
            Store8(file, True(mayLose) ? bits & ~2u : bits | 2);
            Call(ctx, base, user_send_looks, user);
        }
    }
    Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 32);
    Store32(state + 40, Load32(state + 40) | 64);
    return kNone;
})

// Describes for the menu the match that was put together: the map, the rules, and which players want another one.
//   In:  r3 state: the state of the console's life cycle
//        r4 description: gets the facts {4 when they are there, +4 the name of the playlist (32 letters), +68 how many players are in the
//        own lobby, +72 and how many in the match, +76 and +77 two settings of the playlist, +80 (28 bytes) how the vote goes,
//        +108 who of this console's players wants another match, one bit each, +112 the number of the map, or NONE, +116 the map's name
//        (32 letters), +180 the kind of rules, +184 their name (32 letters)}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E9000, matchmaking_describe_ready_match, {
    // Where the settings of the match's session are in it: each {.., +40 bit 0: it has arrived, +44 the content}
    constexpr uint32_t kMap = 20488, kRules = 31464, kMapChanges = 45136, kPlaylists = 416344, kPlaylist = 420744, kVote = 421040;
    constexpr uint32_t kIsReady = 4, kLetters = 32;
    constexpr uint32_t kOwnConsole = 19092, kPlayers = 32, kPlayerSize = 312, kConsole = 4540, kWantsAnother = 4636, kPlayerCount = 4552;
    constexpr uint32_t kPlaylistSize = 48;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    const auto Setting = [&](uint32_t at) { return (Load32(match + at + 40) & 1) != 0 ? match + at + 44 : 0; };
    const auto CopyName = [](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < kLetters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (kLetters - 1) * 2, 0);
    };

    // Is the match complete?
    const uint32_t vote = Setting(kVote);
    if (vote == 0 || Setting(kPlaylists) == 0 || Setting(kPlaylist) == 0 || Load32(vote) != kIsReady)
        return ctx.r3.u32;
    Store32(description, kIsReady);
    Copy(description + 80, vote + 4, 28);

    // Which players of this console want another match?
    const uint32_t ownConsole = Load32(match + kOwnConsole), players = match + kPlayers, wantAnother = description + 108;
    Store32(wantAnother, 0);
    for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, players); player != kNone;
        player = Call(ctx, base, bit_vector16_next_set_4524, players, player))
    {
        const uint32_t entry = players + player * kPlayerSize;
        if (Load32(entry + kConsole) != ownConsole)
            continue;
        const uint32_t others = Load32(wantAnother) & ~ShiftBit(player);
        Store32(wantAnother, Load8(entry + kWantsAnother) != 0 ? others | ShiftBit(player) : others);
    }

    // The map and the rules, with their names
    const uint32_t map = Setting(kMap), rulesSetting = Setting(kRules), changesSetting = Setting(kMapChanges);
    if (map != 0 && rulesSetting != 0 && changesSetting != 0)
    {
        // Both begin with whether there are any
        const uint32_t rules = Load8(rulesSetting) != 0 ? rulesSetting + 4 : 0;
        const uint32_t mapChanges = Load8(changesSetting + 4) != 0 ? changesSetting + 12 : 0;
        Store32(description + 112, Load32(map + 4));
        Store32(description + 180, Load32(rules));
        CopyName(description + 184, rules + 20);
        CopyName(description + 116, mapChanges + 8);
    }
    else
    {
        // They aren't known yet
        Store32(description + 180, 0);
        Store32(description + 112, kNone);
        Call(ctx, base, memory_fill, description + 184, 0u, kLetters * 2);
        Call(ctx, base, memory_fill, description + 116, 0u, kLetters * 2);
    }

    // Look for the name of the playlist: {.., +160 how many there are, +164 for each (48 bytes) {its number, .., +16 its name}}
    const uint32_t playlists = Setting(kPlaylists), playlist = Setting(kPlaylist);
    const int32_t count = int32_t(Load32(playlists + 160));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = playlists + 164 + uint32_t(i) * kPlaylistSize;
        if (Load16(entry) != Load16(playlist))
            continue;
        Call(ctx, base, utf8_string_to_wide, entry + 16, description + 4, kLetters);
        break;
    }
    Store8(description + 76, Load8(playlist + 3));
    Store8(description + 77, Load8(playlist + 6));
    Store32(description + 68, Load32(lobby + kPlayerCount));
    Store32(description + 72, Load32(match + kPlayerCount));
    return ctx.r3.u32;
})

// The state in which the map is chosen (14): the players may refuse the first one; then the files are loaded, and the match begins.
//   In:  r3 state: the state of the console's life cycle {.., +12 its manager, .., +40 (byte) see VotingSteps, .., +48 when it began}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823E93B8, life_cycle_voting_update, {
    // In the session of the match: what is told to all consoles about the way to the match {what it is about, +4 more about that}
    constexpr uint32_t kProgressIsKnown = 421080, kProgressSent = 0x66CB0, kProgress = 0x66CDC, kIsVote = 4, kMembers = 32;
    // How the vote goes {what happens now, +4 percent loaded, +8 seconds left, +12 votes against it, +16 players, +20 which match, +24 ?}
    constexpr uint32_t kVoteSize = 28, kWhichMatch = 20;
    enum Now : uint32_t { kHasNotBegun = 0, kIsOpen = 1, kIsLoading = 2 };
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t vote = frame.Address(0), told = frame.Address(32);
    const uint32_t match = Load32(Load32(state + 12) + 88);
    FillWords(vote, 0, kVoteSize / 4);
    if ((Load32(match + kProgressIsKnown) & 1) != 0 && Load32(match + kProgress) == kIsVote)
        Copy(vote, match + kProgress + 4, kVoteSize);

    // Only the host leads the vote
    if (!True(Call(ctx, base, session_is_host, match)))
        return ctx.r3.u32;
    const uint32_t steps = Load8(state + 40);
    if ((steps & (kChoosesMatch | kLoadsFiles)) == 0 && True(Call(ctx, base, session_is_host, match))
        && True(Call(ctx, base, session_peers_are_established, match + kMembers)))
    {
        // Everybody is there: from now on the time counts
        if ((steps & kTimeCounts) == 0)
        {
            Store8(state + 40, steps | kTimeCounts);
            Store32(state + 48, ::Now(ctx, base));
        }
        const uint32_t now = Load32(vote);
        if (now == kHasNotBegun || now == kIsLoading)
            Call(ctx, base, life_cycle_voting_update_loading, state, vote);
        else if (now == kIsOpen)
            Call(ctx, base, voting_update_while_open, state, vote);
        else
            Call(ctx, base, voting_update_after, state, vote);
    }
    if ((Load8(state + 40) & kChoosesMatch) != 0)
        Call(ctx, base, voting_choose_match, state, Load32(vote + kWhichMatch));
    if ((Load8(state + 40) & kLoadsFiles) != 0)
        Call(ctx, base, voting_load_files, state, vote);

    // Tell all others
    Store32(told, kIsVote);
    Copy(told + 4, vote, kVoteSize);
    return Call(ctx, base, search_progress_set, Load32(Load32(state + 12) + 88) + kProgressSent, told);
})

// The state in which the map is chosen begins: notes the time.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E9730, life_cycle_voting_begin, {
    constexpr uint32_t kVoteRuns = 1, kIsLed = 4;  // steps
    enum { kNobodyMayJoin = 3 };
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 40, 0);
    // Now begins the state, the vote, and the wait for the others
    for (const uint32_t at : {44u, 48u, 52u})
        Store32(state + at, Now(ctx, base));
    // The host leads the vote
    if (True(Call(ctx, base, session_is_host, Load32(Load32(state + 12) + 88))))
        Store8(state + 40, Load8(state + 40) | kVoteRuns | kIsLed);
    Call(ctx, base, session_choose_who_may_join, uint32_t(kNobodyMayJoin));
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which the map is chosen ends: notes how long it took.
//   In:  r3 state: the state of the console's life cycle
//        r4 next: the next state
//   Out: r3 = nothing of use
H3_REPLACE_INT(823E9838, life_cycle_voting_end, {
    constexpr uint32_t kSeconds = 280, kInMatch = 15, kEndedHere = 14;
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    EndStep(ctx, base, state, next, kSeconds, kInMatch, kEndedHere);
    return ctx.r3.u32;  // whatever the last function left
})

// Takes the rules for the match from the file that the server has sent, as soon as it is there.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = 1 if the rules are set, or the file is still being fetched
// (name unconfirmed)
H3_REPLACE_INT(823EA270, voting_load_rules, {
    constexpr uint32_t kPlaylist = 0x66BB4, kPlaylistIsThere = 420784, kRules = 0x7AE8;  // in the match
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // How far is the file? It couldn't be fetched, it is there, or it is still being fetched
    if (Load8(kRulesFileIsGood) != 0)
        return 0;
    if (Load8(kRulesFileIsRead) == 0)
        return Load8(kRulesFileIsComing) != 0;
    // Is it the file for this kind of match (with or without teams)?
    const uint32_t match = Load32(Load32(state + 12) + 88);
    const uint32_t playlist = (Load32(match + kPlaylistIsThere) & 1) != 0 ? match + kPlaylist : 0;
    if (Load8(playlist + 6) != (Load8(kRulesFromServerBits) & 1)
        || !True(Call(ctx, base, shared_match_rules_set, match + kRules, kRulesFromServer)))
        return 0;
    Store8(state + 40, Load8(state + 40) | kHasRules);
    return 1;
})

// Takes the changed level for the match from the file that the server has sent, as soon as it is there.
//   In:  r3 state: the state of the console's life cycle
//        r4 choice: which of the possible maps
//   Out: r3 = 1 if the level is set, or the file is still being fetched
// (name unconfirmed)
H3_REPLACE_INT(823EA398, voting_load_map_variant, {
    constexpr uint32_t kMaps = 0x667F8, kMapsAreThere = 419828, kMapVariant = 0xB050, kMapSize = 108;  // in the match
    const uint32_t state = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // How far is the file? It couldn't be fetched, it is there, or it is still being fetched
    if (Load8(kMapFileIsGood) != 0)
        return 0;
    if (Load8(kMapFileIsRead) == 0)
        return Load8(kMapFileIsComing) != 0;
    const uint32_t match = Load32(Load32(state + 12) + 88);
    const uint32_t maps = (Load32(match + kMapsAreThere) & 1) != 0 ? match + kMaps : 0;
    // The changed level counts only if it belongs to the map that was chosen
    if (!True(Call(ctx, base, shared_changed_map_set_all, match + kMapVariant, kMapFromServer))
        || Load32(maps + choice * kMapSize) != Load32(kMapFromServerLevel))
        return 0;
    Store8(state + 40, Load8(state + 40) | kHasMap);
    return 1;
})

// Loads the rules and the level of the chosen match. If one can't be used, the next of the four choices is tried.
//   In:  r3 state: the state of the console's life cycle {.., +40 (byte) see VotingSteps, .., +52 when the files were loaded}
//        r4 vote: how the vote goes: +20 which of the four matches
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823EA4B0, voting_load_files, {
    constexpr uint32_t kWhichMatch = 20, kMatchCount = 4;
    constexpr uint32_t kMatchesAreKnown = 419828, kMatches = 0x667F8, kMatchSize = 108, kChosenMap = 0x5008;  // in the match's session
    // What is told about the level {the campaign, +4 the level, +8 the name of its file, 128 letters}
    constexpr uint32_t kSettingSize = 256, kMap = 4, kFileName = 8, kNameSize = 128;
    const uint32_t state = ctx.r3.u32, vote = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    const auto Has = [&](uint32_t steps) { return (Load8(state + 40) & steps) == steps; };
    bool hasFailed = false, isReady = false;
    if (!Has(kHasRules) && !True(Call(ctx, base, voting_load_rules, state)))
        hasFailed = true;
    if (!Has(kHasMap) && !True(Call(ctx, base, voting_load_map_variant, state, Load32(vote + kWhichMatch))))
        hasFailed = true;
    if (!hasFailed && Has(kHasRules | kHasMap))
    {
        // Both files are there. Is the level there, too?
        const uint32_t match = Load32(Load32(state + 12) + 88), setting = frame.Address(0), name = setting + kFileName;
        const uint32_t matches = (Load32(match + kMatchesAreKnown) & 1) != 0 ? match + kMatches : 0;
        Call(ctx, base, memory_fill, setting, 0u, kSettingSize);
        const uint32_t map = Load32(matches + Load32(vote + kWhichMatch) * kMatchSize);
        Store32(setting, kNone);
        Store32(setting + kMap, map);
        Call(ctx, base, map_get_file_name, kNone, map, name, kNameSize);
        isReady = Load8(name) != 0 && True(Call(ctx, base, map_choice_set, match + kChosenMap, setting));
        hasFailed = !isReady;
    }

    if (hasFailed)
    {
        // Try the next one. If none is left the match is given up
        const uint32_t next = Load32(vote + kWhichMatch) + 1;
        if (int32_t(next) >= int32_t(kMatchCount))
            Call(ctx, base, matchmaking_give_match_up, state);
        else
        {
            Store32(vote + kWhichMatch, next);
            Store8(state + 40, Load8(state + 40) | kChoosesMatch);
        }
    }
    else if (isReady)
        Store32(state + 52, Now(ctx, base));
    else
        return ctx.r3.u32;  // it still loads
    Store8(state + 40, Load8(state + 40) & ~kLoadsFiles);
    return ctx.r3.u32;
})

// The state after a match with players who were found: sends the results to the server, ends the match for the network service, and
// waits for all.
//   In:  r3 state: the state of the console's life cycle: +40 one bit for each step that is done
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823EACA0, life_cycle_end_found_match_update, {
    // How far this is (bits of the state, 2 bytes)
    constexpr uint32_t kHasPlayerResults = 1 << 1, kServiceWasTold = 1 << 3, kServiceIsDone = 1 << 4, kReportWasTried = (1 << 5) | (1 << 6);
    constexpr uint32_t kReportWasSent = 1 << 7, kHasBegun = 1 << 8, kHasNoResults = 1 << 9, kIsDone = 1 << 10;
    // What the network service says about a session
    constexpr uint32_t kServiceIsBusy = 1 << 11, kServiceHasEnded = 1 << 12, kServiceHasFailed = 1 << 13;
    constexpr uint32_t kMatchIsOver = 1024;  // of the bits for the statistics about looking for a match
    constexpr uint32_t kHasAnswered = 10;    // a bit of each console of a session
    constexpr uint32_t kMemberSize = 280, kMostMembers = 16, kNoAnswer = 3;
    constexpr uint32_t kSystemSession = 426736;  // in a session: the number of the console's own session
    const uint32_t state = ctx.r3.u32, bits = state + 40;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), party = Load32(manager + 80), members = match + 32;
    const auto Has = [&](uint32_t bit) { return (Load16(bits) & bit) != 0; };
    const auto Set = [&](uint32_t bit) { Store16(bits, Load16(bits) | bit); };
    const auto IsHost = [&] { return True(Call(ctx, base, session_is_host, match)); };
    const auto HasResults = [&] { return Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0; };
    const auto Finish = [&] {
        Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | kMatchIsOver);
        Set(kIsDone);
    };

    // The last step: the host sends the report about the match. The others have nothing to send; they wait for one more round
    const auto SendReport = [&] {
        if (!Has(kReportWasSent) && IsHost())
        {
            const uint32_t results = HasResults() ? kMatchStatistics : 0;
            const bool isGood = results == 0 || Load8(results + 1) == 0 || True(Call(ctx, base, report_multiplayer_send, results));
            Store16(bits, isGood ? Load16(bits) | kReportWasSent : Load16(bits) & ~kReportWasSent);
        }
        else if ((Load16(bits) & (1 << 6)) == 0)
            Set(kReportWasTried);
        else
            Finish();
    };
    // Tell the console's network service that the match is over, and the party's session, too. Then ask whether that has worked
    const auto EndForService = [&] {
        const uint32_t session = Load32(match + kSystemSession);
        if (!Has(kServiceWasTold))
        {
            Call(ctx, base, system_session_end_game, session);
            Call(ctx, base, system_session_end_game, Load32(party + kSystemSession));
            Set(kServiceWasTold);
        }
        if (Has(kServiceIsDone))
            return;
        const uint32_t answer = frame.Address(0);
        Call(ctx, base, system_session_get_flags, answer, session);
        const uint32_t service = Load16(answer);
        if ((service & kServiceIsBusy) == 0 && (service & (kServiceHasEnded | kServiceHasFailed)) != 0)
            Set(kServiceIsDone);
    };

    if (!Has(kHasBegun))
    {
        // Without results there is less to do
        const bool hasResults = HasResults() && True(Call(ctx, base, console_is_online));
        Store16(bits, hasResults ? Load16(bits) & ~kHasNoResults : Load16(bits) | kHasNoResults);
        Set(kHasBegun);
    }
    if (!Has(kIsDone))
    {
        if (!Has(kHasNoResults) && !Has(kHasPlayerResults))
            Call(ctx, base, found_match_send_results, state);  // send the results of the players
        else if (!Has(kHasNoResults) && !Has(kServiceIsDone))
            EndForService();
        else
            SendReport();
    }
    // Go on if all consoles have answered and are ready
    if (IsHost() && Has(kIsDone) && True(Call(ctx, base, session_all_are_in_main_menu, state, match))
        && True(Call(ctx, base, session_all_consoles_have_flag, members, 0u, kHasAnswered)))
        Call(ctx, base, session_parameter_set_number, match + 0x4F08, 5u);

    // It takes too long
    const uint32_t begin = Load32(state + 44);
    const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    if (int32_t(now - begin) <= int32_t(Load32(kEndOfMatchSeconds) * 1000))
        return 0;
    if (!Has(kIsDone))
        Finish();
    if (!IsHost() || !True(Call(ctx, base, session_all_are_in_main_menu, state, match)))
        return 0;
    const auto HasAnswered = [&](uint32_t member) { return (Load32(members + member * kMemberSize + 276) & (1 << kHasAnswered)) != 0; };
    const auto Drop = [&](uint32_t member) { Call(ctx, base, session_host_drops_console, match, member, kNoAnswer); };
    // If this console itself isn't ready, it is all over
    if (const uint32_t self = Load32(match + 19092); !HasAnswered(self))
    {
        Drop(self);
        Call(ctx, base, matchmaking_give_match_up, state);
        return 0;
    }
    // Drop those who don't answer. First look for all of them, because dropping changes the list
    uint32_t silent = 0;
    for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone; member = Call(ctx, base,
        bit_vector16_next_set, members, member)) if (!HasAnswered(member)) silent |= ShiftBit(member);
    for (uint32_t member = 0; member < kMostMembers; ++member)
        if ((silent & ShiftBit(member)) != 0)
            Drop(member);
    return 0;
})

// The state after a match with players who were found: says whether to go on to the results.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823EB120, life_cycle_end_found_match_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 10 of the steps: all is done. The session must have left the mode 4 (a match runs), too
    if (((uint32_t(Load16(state + 40)) >> 10) & 1) == 0)
        return 1;
    const uint32_t manager = Load32(state + 12);
    const uint32_t match = Load32(manager + 88);
    if ((Load32(match + 20272) & 1) != 0 && Load32(match + 20280) == 4)
        return 1;
    Store32(manager + 104, 0);
    Store8(manager + 96, 1);
    // Next: the results (17). It needs no facts
    Store32(manager + 100, 17);
    Store32(manager + 108, 0);
    Store32(manager + 112, 0);
    Store32(manager + 116, 0);
    Store32(manager + 120, 0);
    const uint32_t size = Load32(manager + 104);
    if (int32_t(size) > 0)
    {
        const uint32_t facts = manager + 108;
        Call(ctx, base, memory_copy, facts, 0u, size);
    }
    return 2;
})

// The state after a match with players who were found begins: notes the time, and that no step is done yet.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823EB1C8, life_cycle_end_found_match_begin, {
    enum { kNobodyMayJoin = 3 };
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nobody can join any more, and messages to others aren't kept back
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store16(state + 40, 0);
    Store32(state + 44, Now(ctx, base));
    Call(ctx, base, session_choose_who_may_join, uint32_t(kNobodyMayJoin));
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return Call(ctx, base, console_network_note_changes);
})

// The state in which a match with found players runs ends: the measuring of the connections begins anew, and the menu comes back.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823EB258, life_cycle_found_match_end, {
    const uint32_t state = ctx.r3.u32;
    const uint32_t watcher = Load32(Load32(state + 12) + 92);
    // +138760 of the part that measures the connections: it rested while the match ran
    if (Load8(watcher + 138760) != 0)
    {
        Store8(watcher + 139088, 1);
        Store8(watcher + 138760, 0);
        Store8(watcher + 139089, 1);
    }
    if (Load8(kStaysInMatch) != 0)
        return state;
    return Call(ctx, base, main_request_menu);
})

// Does nothing.
H3_REPLACE_INT(823EB2B0, unused_function_823eb2b0, {
    return ctx.r3.u32;
})

// After a match with found players: waits until the server has time, sends the results, and waits for the end of that.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823EB2B8, found_match_send_results, {
    enum Step : uint32_t { kIsSent = 1, kIsOver = 2, kWaits = 4 };
    constexpr uint32_t kIsBusy = 1, kSteps = 40;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t steps = Load16(state + kSteps), session = Load32(Load32(state + 12) + 88);
    const auto ServerIsBusy = [&] { return Call(ctx, base, statistics_get_state) == kIsBusy; };
    const auto Set = [&](uint32_t step) { Store16(state + kSteps, Load16(state + kSteps) | step); };
    if ((steps & kIsSent) == 0)
    {
        // Another request still runs: note that this one has to wait for it
        if (ServerIsBusy())
            Set(kWaits);
        else
        {
            const uint32_t results = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0 ? kMatchStatistics : 0;
            Store16(state + kSteps, Load16(state + kSteps) & ~uint32_t(kWaits));
            Call(ctx, base, statistics_send_results, Load32(session + 426736), results);
            Set(kIsSent);
        }
    }
    // It is sent. When the server isn't busy any more, that is over, too
    if ((Load16(state + kSteps) & (kIsSent | kIsOver)) == kIsSent && !ServerIsBusy())
        Set(kIsOver);
    return ctx.r3.u32;  // whatever the last function left
})

// Looks for the first user of a console who isn't a guest.
//   In:  r3 members: the list of the session
//        r4 peer: the console
//   Out: r3 = the player's place in the list, or kNone
H3_REPLACE_INT(823EB3D0, session_find_first_real_user, {
    const uint32_t members = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t player = kNone, user = kNone;
    // 312 bytes for each member {.., +4540 the console, .., +4556 which user there, .., +4624 the account}. The user with the smallest number counts
    for (uint32_t member = Call(ctx, base, bit_vector16_first_set_4524, members); member != kNone;
        member = Call(ctx, base, bit_vector16_next_set_4524, members, member))
    {
        const uint32_t entry = members + member * 312, itsUser = Load32(entry + 4556);
        if (Load32(entry + 4540) != peer || (user != kNone && int32_t(itsUser) >= int32_t(user)))
            continue;
        // An account for the network begins with 0009; one of the bits 00C0 is set for a guest
        const uint32_t accountBits = Load16(entry + 4624);
        if ((accountBits & 0xF) == 9 && (accountBits & 0xC0) != 0)
            continue;
        user = itsUser;
        player = member;
    }
    return player;
})

// The state after a match in which all players still are together: shows the results, counts the time down, and lets parties join each
// other.
//   In:  r3 state: the state of the console's life cycle: +40 one bit for each step that is done
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823EB910, life_cycle_results_update, {
    const uint32_t state = ctx.r3.u32;
    constexpr uint32_t kLevelIsGone = 1, kIsNearlyOver = 16, kIsOver = 64;                                   // steps that are done, at +40
    constexpr uint32_t kReportLevelIsGone = 0x800, kReportIsOver = 0x4000, kReportIsLeader = 0x8000;         // in the report about matchmaking
    constexpr uint32_t kMainMenu = 3, kTimeOver = 52;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    const uint32_t countdown = frame.Address(0);  // {(byte) does it run, +4 how many seconds are left}
    const auto IsDone = [&](uint32_t step) { return (Load16(state + 40) & step) != 0; };
    const auto NoteStep = [&](uint32_t step) { Store16(state + 40, Load16(state + 40) | step); };
    const auto Report = [&](uint32_t bit) { Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | bit); };
    Call(ctx, base, lobby_choose_playlist, state);
    Call(ctx, base, party_note_idle_leader, state);
    // Step 1: the level is gone and the main menu is there, so that the results can be shown
    if (!IsDone(kLevelIsGone) && True(Call(ctx, base, game_in_progress)) && Load8(kStaysInMatch) == 0
        && Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu)
    {
        Report(kReportLevelIsGone);
        NoteStep(kLevelIsGone);
    }
    // Step 2: the time for looking at them is nearly over
    if (!IsDone(kIsNearlyOver))
    {
        Call(ctx, base, results_get_countdown, state, countdown);
        if (Load8(countdown) != 0 && int32_t(Load32(countdown + 4)) <= int32_t(Load32(kResultsSeconds)))
        {
            Store8(kIsInLobby, 1);
            NoteStep(kIsNearlyOver);
        }
    }
    // Step 3: it is over. Note when
    if (!IsDone(kIsOver))
    {
        Call(ctx, base, results_get_countdown, state, countdown);
        if (Load8(countdown) != 0 && Load32(countdown + 4) == 0)
        {
            NoteStep(kIsOver);
            Report(kReportIsOver);
            Store32(state + kTimeOver, Load8(kClockIsHeld) == 0 ? Call(ctx, base, system_milliseconds) : Load32(kHeldTime));
        }
    }
    // Does this console lead its party?
    if (Load32(lobby + 40) != kNone && Load32(lobby + 44) == Load32(lobby + 19092))
        Report(kReportIsLeader);
    else
        Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) & ~kReportIsLeader);
    // The host of the match looks for a leader, and the host of the party decides what the party does
    if (True(Call(ctx, base, session_is_host, match)))
        Call(ctx, base, results_update_leader, state);
    const uint32_t isHostOfParty = Call(ctx, base, session_is_host, lobby);
    return True(isHostOfParty) ? Call(ctx, base, results_update_party, state) : isHostOfParty;
})

// The state in which the results are shown (17): says which state comes next.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823EBAF8, life_cycle_results_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12);
    const uint32_t match = Load32(manager + 88);
    const uint32_t lobby = Load32(manager + 80);
    if ((Load32(match + 20272) & 1) == 0)
        return 0;
    const uint32_t mode = Load32(match + 20280);
    // 5: after a match, all stay together. 10: given up; then the leader decides whether the group searches again (6) or goes to
    // the lobby (1)
    if (mode != 5)
    {
        if (mode != 10)
            return 0;
        const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
        if (True(isHost))
        {
            const uint32_t wantedMode = Load8(kResultsLeadToLobby) == 0 ? 6 : 1;
            Call(ctx, base, session_parameter_set_number, lobby + 0x4F08, wantedMode);
        }
    }
    // What does the group's own session do?
    if ((Load32(lobby + 20272) & 1) == 0)
        return 0;
    const uint32_t lobbyMode = Load32(lobby + 20280);
    if (lobbyMode != 1)
    {
        if (lobbyMode != 6)
        {
            if (lobbyMode != 9)
                return 0;
            return 1;
        }
        Store8(manager + 96, 1);
        // The search begins anew (7), with 12 bytes of facts: nothing is known
        Store32(manager + 100, 7);
        Store32(manager + 104, 12);
        Store32(manager + 108, 0);
        Store32(manager + 112, 0);
        Store32(manager + 116, 0);
        Store32(manager + 120, 0);
        const uint32_t bytesForNext = Load32(manager + 104);
        // Tell the next state what it needs
        if (int32_t(bytesForNext) <= 0)
            return 2;
        const uint32_t factsForNext = manager + 108;
        Call(ctx, base, memory_copy, factsForNext, kNoFacts, bytesForNext);
        return 2;
    }
    Store32(manager + 104, 0);
    Store8(manager + 96, 1);
    // Back to the lobby (1), without facts
    Store32(manager + 100, 1);
    Store32(manager + 108, 0);
    Store32(manager + 112, 0);
    Store32(manager + 116, 0);
    Store32(manager + 120, 0);
    const uint32_t bytesForLobby = Load32(manager + 104);
    if (int32_t(bytesForLobby) > 0)
    {
        const uint32_t factsForLobby = manager + 108;
        Call(ctx, base, memory_copy, factsForLobby, 0u, bytesForLobby);
    }
    return 2;
})

// The state in which the results are shown begins: no step is done yet.
//   In:  r3 state: the state of the console's life cycle
//        r4 old: the state before
//   Out: r3 = nothing of use
H3_REPLACE_INT(823EBC48, life_cycle_results_begin, {
    constexpr uint32_t kFromOtherLobby = 6, kHasJoined = 64;
    enum { kNobodyMayJoin = 3 };
    const uint32_t state = ctx.r3.u32, old = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store16(kReportPlaylist, kNone);
    Store32(kReportProblem, 0);
    Store16(state + 40, 0);
    for (const uint32_t at : {52u, 56u, 44u, 48u})
        Store32(state + at, 0);
    Store32(state + 60, kNone);
    Call(ctx, base, session_choose_who_may_join, uint32_t(kNobodyMayJoin));
    KeepMessagesFor(ctx, base, kForNobodyNow);
    // This console has just come over to another party
    if (Load32(old + 8) == kFromOtherLobby)
        Store16(state + 40, Load16(state + 40) | kHasJoined);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which the results are shown ends: the lobby counts as opened.
//   In:  r3 state: the state of the console's life cycle
H3_REPLACE_INT(823EBCE8, life_cycle_results_end, {
    const uint32_t state = ctx.r3.u32;
    if (((uint32_t(Load16(state + 40)) >> 4) & 1) != 0)
        return ctx.r3.u32;
    Store8(kIsInLobby, 1);
    Store16(state + 40, uint32_t(Load16(state + 40)) | 16);
    return ctx.r3.u32;
})

// The match can't be made or is over: nobody can join any more, and all consoles are told to go.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
H3_REPLACE_INT(823EBD18, matchmaking_give_match_up, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t match = Load32(Load32(state + 12) + 88);
    Call(ctx, base, session_set_places, match + 32, 0u, 0u, 0u);
    return Call(ctx, base, session_parameter_set_number, match + 0x4F08, 10u);
})

// After a match: lets a party join together with another one if its players want that, and keeps the messages back while it goes on.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823EC0E8, results_update_party, {
    // Parts of the match's session: a playlist that players can stay together for, and which parties want to
    constexpr uint32_t kHasPlaylist = 420784, kPlaylist = 0x66BB4, kGroupsSetting = 0x66DC4, kGroupsWanted = 0x67274;
    constexpr uint32_t kSettingBits = 40, kSettingValue = 44, kIsKnown = 1, kIsAskedFor = 2;
    // One party that wants to stay with others {.., +4 the console that lets them in, +8 the consoles that want to come, one bit each,
    // +12 (byte) 1 when its address is known, +13 the address of its session}. There is a bit for each party before the first one
    constexpr uint32_t kGroupSize = 72, kGroupsSize = 1156, kSpeaker = 4, kGuests = 8, kHasAddress = 12, kAddress = 13, kAddressSize = 60;
    constexpr uint32_t kConsoleSize = 280, kPlayerSize = 312, kWantsToStay = 4637, kMatchStart = 0x677C8, kStepOfSession = 0x4F08;
    constexpr uint32_t kWantsBit = 1 << 12;             // in the bits for the menu
    enum : uint32_t { kForAll = 0, kForNobody = 3 };    // who may join the party (I am not sure what the numbers mean)
    enum : uint32_t { kAllStay = 0, kNobodyComes = 3 };  // what the party's consoles are told (I am not sure of these, either)
    constexpr int32_t kTellEvery = 500;                 // milliseconds
    const uint32_t state = ctx.r3.u32, manager = Load32(state + 12), lobby = Load32(manager + 80), match = Load32(manager + 88);
    GuestFrame frame(ctx, base, 1408);
    const auto Has = [&](uint32_t step) { return (Load16(state + 40) & step) != 0; };
    const auto Set = [&](uint32_t step) { Store16(state + 40, Load16(state + 40) | step); };
    const auto Clear = [&](uint32_t step) { Store16(state + 40, Load16(state + 40) & ~step); };
    const auto TellParty = [&](uint32_t what) { Call(ctx, base, shared_match_start_set_all, Load32(Load32(state + 12) + 80) + kMatchStart,
        what); };
    // Messages between the sessions are kept back in one of a few ways: a change sends what was kept
    const auto KeepMessages = [&](uint32_t how) {
        KeepMessagesFor(ctx, base, how);
    };
    const uint32_t setting = match + kGroupsSetting;
    const auto GroupsAreKnown = [&] { return (Load32(setting + kSettingBits) & kIsKnown) != 0; };
    const auto Groups = [&] { return GroupsAreKnown() ? setting + kSettingValue : 0; };
    const auto GroupAt = [&](uint32_t group) { return Groups() + group * kGroupSize; };
    const auto IsThere = [&](uint32_t group) { return (ShiftBit(group) & Load32(Groups())) != 0; };
    const auto OwnConsole = [&] { return Load32(match + 19092); };

    // Writes into the shared list where this party is: at once if this console leads the match, else it asks the leader to do it
    const auto TellAddress = [&](uint32_t group, uint32_t address) {
        const uint32_t value = frame.Address(96), entry = value + group * kGroupSize;
        Call(ctx, base, memory_fill, value, 0u, kGroupsSize);
        Store32(value, Load32(value) | ShiftBit(group));
        Call(ctx, base, memory_copy, entry + kSpeaker, GroupAt(group) + kSpeaker, kGroupSize);
        Store8(entry + kHasAddress, 1);
        Call(ctx, base, memory_copy, entry + kAddress, address, kAddressSize);
        if (True(Call(ctx, base, session_is_established_host, setting)))
            CallMethod(ctx, base, setting, 48, value);
        else if (True(Call(ctx, base, setting_may_be_asked_for, setting)))
        {
            Call(ctx, base, memory_copy, match + kGroupsWanted, value, kGroupsSize);
            Store32(setting + kSettingBits, Load32(setting + kSettingBits) | kIsAskedFor);
            CallMethod(ctx, base, setting, 4);
        }
    };

    // While the time still runs: if others come to this party, lets them in and says where it is. If it goes to others, nobody may join it
    const auto OpenOrClose = [&](uint32_t group) {
        if (Load32(GroupAt(group) + kSpeaker) != OwnConsole())
        {
            if (!Has(kPartyIsOpen))
                return;
            Call(ctx, base, session_choose_who_may_join, kForNobody);
            KeepMessages(4);
            Clear(kPartyIsOpen);
            return;
        }
        Call(ctx, base, session_choose_who_may_join, kForAll);
        KeepMessages(1);
        const uint32_t address = frame.Address(32), number = frame.Address(16);
        if (!True(Call(ctx, base, system_session_get_description, Load32(lobby + 426736), 0u, address, number)))
            return;
        const bool isFirst = !Has(kPartyIsOpen);
        if (isFirst)
        {
            Store32(state + 48, Now(ctx, base));
            Set(kPartyIsOpen);
        }
        // Do the others know it already? If not, they are told, but at most twice in a second
        const uint32_t known = GroupAt(group);
        if (Load8(known + kHasAddress) != 0 && CompareBytes(known + kAddress, address, kAddressSize) == 0)
            return;
        const uint32_t toldAt = Load32(state + 48);
        if (!isFirst && int32_t(Now(ctx, base) - toldAt) < kTellEvery)
            return;
        TellAddress(group, address);
        Store32(state + 48, Now(ctx, base));
    };

    // Has everybody who wanted to come arrived in this party? The consoles of both sessions are compared by their addresses
    const auto AllHaveCome = [&](uint32_t group) {
        const uint32_t inMatch = match + 32, inParty = lobby + 32;
        if (!True(Call(ctx, base, session_peers_are_established, inMatch))
            || !True(Call(ctx, base, session_peers_are_established, inParty))) return false;
        uint32_t arrived = 0;
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set, inMatch); i != kNone; i = Call(ctx, base, bit_vector16_next_set, inMatch,
            i))
        {
            if ((ShiftBit(i) & Load32(GroupAt(group) + kGuests)) == 0)
                continue;
            for (uint32_t k = Call(ctx, base, bit_vector16_first_set, inParty); k != kNone; k = Call(ctx, base, bit_vector16_next_set,
                inParty, k)) if (True(Call(ctx, base, network_addresses_are_same_console, inMatch + 40 + i * kConsoleSize,
                inParty + 40 + k * kConsoleSize))) arrived |= ShiftBit(i);
        }
        return arrived == Load32(GroupAt(group) + kGuests);
    };

    // The time is over: brings the parties together. true: that is done, or it can't be done
    const auto Join = [&](bool wantsToStay) {
        const uint32_t own = OwnConsole(), group = Call(ctx, base, results_find_group_of_console, state, own);
        if (!wantsToStay)
            return true;
        const bool isKnown = group != kNone && GroupsAreKnown();
        if (isKnown && !IsThere(group))
            return true;
        // Is there a party that lets this one in, and does this console go with it?
        const uint32_t entry = GroupAt(group);
        if (!isKnown || (ShiftBit(own) & Load32(entry + kGuests)) == 0 || Load32(entry + kSpeaker) == kNone || Load8(entry + kHasAddress) == 0)
        {
            if (!Has(kNumberIsNoted))
                TellParty(kNobodyComes);
            return true;
        }
        if (!Has(kNumberIsNoted))
        {
            Store32(state + 60, Load32(lobby + 64));
            Set(kNumberIsNoted);
        }
        if (Load32(entry + kSpeaker) == OwnConsole())
            return AllHaveCome(group);
        if (Has(kIsJoining))
            return false;
        // The address is {8 bytes the session's number, 36 where its leader is, 16 its key}
        const uint32_t address = entry + kAddress;
        if (!True(Call(ctx, base, party_ask_to_join, 0u, 0u, 0u, 2u, address, address + 44, address + 8)))
            return true;
        Set(kIsJoining);
        return false;
    };

    if (!Has(kPartyIsDecided))
    {
        const uint32_t countdown = frame.Address(8);  // {(byte) 1 if it runs, +4 how many seconds are left}
        const uint32_t leader = Load32(lobby + 44), playlist = (Load32(match + kHasPlaylist) & 1) != 0 ? match + kPlaylist : 0;
        Call(ctx, base, results_get_countdown, state, countdown);
        // Does the leader of this party want to stay with the others? The menu shows it
        bool wantsToStay = false;
        if (Load8(playlist + 5) != 0)
        {
            const uint32_t members = lobby + 32, player = Call(ctx, base, session_find_first_real_user, members, leader);
            wantsToStay = player != kNone && Load8(members + player * kPlayerSize + kWantsToStay) != 0;
        }
        const uint32_t menuBits = Load32(kReportMatchmakingBits);
        if (((menuBits & kWantsBit) != 0) != wantsToStay)
            Store32(kReportMatchmakingBits, wantsToStay ? menuBits | kWantsBit : menuBits & ~kWantsBit);

        // Not while one of the sessions is just changing
        bool isDone = false;
        if (!True(Call(ctx, base, network_sessions_active)))
        {
            if (Has(kIsJoining))
            {
                // On the way into the other party. When that has come to an end, it is over
                const uint32_t mode = Call(ctx, base, network_get_game_mode);
                if (mode != 1)
                {
                    if (mode != 0)
                    {
                        TellParty(kNobodyComes);
                        isDone = true;
                    }
                    Call(ctx, base, remote_join_cancel);
                    Clear(kIsJoining);
                }
            }
            else
            {
                if (wantsToStay && GroupsAreKnown())
                {
                    const uint32_t group = Call(ctx, base, results_find_group_of_console, state, OwnConsole());
                    if (group != kNone && IsThere(group))
                        OpenOrClose(group);
                }
                if (Load8(countdown) != 0 && Load32(countdown + 4) == 0)
                    isDone = Join(wantsToStay);
            }
        }
        if (isDone)
        {
            if (Has(kNumberIsNoted) && Load32(lobby + 64) == Load32(state + 60))
                TellParty(kNobodyComes);
            Set(kPartyIsDecided);
        }
    }

    // It is decided: back to the lobby, or on to the next match, as soon as all results are there
    if (!Has(kPartyIsDecided) || !True(Call(ctx, base, results_party_may_go, state)))
        return 0;
    constexpr uint32_t kLeaves = 13, kLobby = 1, kNextMatch = 6;
    uint32_t next = Load8(kResultsLeadToLobby) == 0 ? kNextMatch : kLobby;
    if (True(Call(ctx, base, session_any_console_has_flag, lobby + 32, kLeaves)))
    {
        Call(ctx, base, shared_match_start_set_all, lobby + kMatchStart, kAllStay);
        next = kLobby;
    }
    Call(ctx, base, session_parameter_set_number, lobby + kStepOfSession, next);
    return 0;
})

// Gives how long the players still stay together after a match.
//   In:  r3 state: the state of the console's life cycle
//        r4 countdown: gets +0 whether it runs, +4 how many seconds
//   Out: r3 = 1 if it is known, 0 if not
H3_REPLACE_INT(823EC868, results_get_countdown, {
    const uint32_t state = ctx.r3.u32, countdown = ctx.r4.u32;
    const uint32_t manager = Load32(state + 12);
    const uint32_t match = Load32(manager + 88);
    Store32(countdown, 0);
    Store32(countdown + 4, 0);
    // At first the time that the playlist allows (+40)
    const uint32_t playlist = (Load32(match + 420784) & 1) != 0 ? match + 0x66BB4 : 0;
    Store32(countdown + 4, Load32(playlist + 40));
    if ((Load32(match + 421080) & 1) == 0)
        return ctx.r3.u32;
    const uint32_t progress = (Load32(match + 421080) & 1) != 0 ? match + 0x66CDC : 0;
    // 5: a match is over. Then {+4 the time runs, +8 seconds left} count
    if (Load32(progress) != 5)
        return ctx.r3.u32;
    const uint32_t seconds = Load32(progress + 8);
    Store32(countdown, Load32(progress + 4));
    Store32(countdown + 4, seconds);
    return ctx.r3.u32;
})

// Looks for the group (the team) to which the players of a console belong.
//   In:  r3 state: the state of the console's life cycle
//        r4 peer: the console
//   Out: r3 = the group, or kNone
// (name unconfirmed)
H3_REPLACE_INT(823EC908, results_find_group_of_console, {
    const uint32_t state = ctx.r3.u32, peer = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t match = Load32(Load32(state + 12) + 88), members = match + 32;
    // 312 bytes for each member {.., +4540 the console, .., +4792 the team}
    for (uint32_t member = Call(ctx, base, bit_vector16_first_set_4524, members); member != kNone;
        member = Call(ctx, base, bit_vector16_next_set_4524, members, member))
    {
        const uint32_t entry = members + member * 312;
        if (Load32(entry + 4540) != peer)
            continue;
        // +3 of the playlist: it is ranked. Only then the teams stay together; otherwise all are one group (0)
        const uint32_t playlist = (Load32(match + 420784) & 1) != 0 ? match + 0x66BB4 : 0;
        const uint32_t group = Load8(playlist + 3) != 0 ? Load32(entry + 4792) : 0;
        if (group != kNone)
            return group;
    }
    // Nobody of that console is there any more
    return kNone;
})

// After a match: says whether all has come from the server that must be shown, or the time for it is over.
//   In:  r3 state: the state of the console's life cycle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823EC9B8, results_party_may_go, {
    constexpr uint32_t kHasResults = 14, kPlayerSize = 312;
    constexpr uint32_t kFromServer[] = { 4672, 4732, 4800, 4816 };  // for each player 1 when that part has come (I don't know which is what)
    const uint32_t state = ctx.r3.u32, manager = Load32(state + 12), over = Load32(state + 52);
    const uint32_t members = Load32(manager + 80) + 32, match = Load32(manager + 88);
    GuestFrame frame(ctx, base, 80);
    // The results stay for some time in any case
    if (int32_t(Now(ctx, base) - over) < int32_t(Load32(kPartyResultsTime)))
        return 0;
    // All consoles of the party are connected, and all of the match have the results
    if (!True(Call(ctx, base, session_peers_are_established, members))
        || !True(Call(ctx, base, session_all_consoles_have_flag, match + 32, 0u, kHasResults))) return 0;
    if ((Load16(state + 40) & kWaitsForServer) == 0)
    {
        Store32(state + 56, Now(ctx, base));
        Store16(state + 40, Load16(state + 40) | kWaitsForServer);
    }
    // Has the server sent everything about each player?
    bool isComplete = true;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone && isComplete; i = isComplete
        ? Call(ctx, base, bit_vector16_next_set_4524, members, i) : i) for (const uint32_t part : kFromServer) isComplete = isComplete
        && Load8(members + i * kPlayerSize + part) != 0;
    if (isComplete)
        return 1;
    // If not, it isn't waited for too long
    const uint32_t since = Load32(state + 56);
    return int32_t(Now(ctx, base) - since) > int32_t(Load32(kPartyResultsLimit));
})

// After a match: notes for the report if nobody at the console that leads the party is there any more (nobody has touched a controller).
//   In:  r3 state: the state of the lobby {.., +12 the sessions {.., +80 the party}}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823ECB80, party_note_idle_leader, {
    constexpr uint32_t kPlayerSize = 312, kConsole = 4540, kUser = 4556;  // the players of a session, from +32 on
    constexpr uint32_t kNobodyWasThere = 0x2000;                          // in the report. It is only used here
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t party = Load32(Load32(state + 12) + 80), ownConsole = Load32(party + 19092), players = party + 32;
    // Only the leader of the party notes this
    if (Load32(party + 44) != ownConsole)
        return state;
    // Has any of the users of this console touched a controller in the last seconds?
    bool somebodyIsIdle = false, somebodyIsThere = false;
    for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, players); player != kNone;
         player = Call(ctx, base, bit_vector16_next_set_4524, players, player))
    {
        const uint32_t entry = players + player * kPlayerSize, user = Load32(entry + kUser);
        if (Load32(entry + kConsole) != ownConsole || user == kNone)
            continue;
        if (True(Call(ctx, base, user_is_idle, user)))
            somebodyIsIdle = true;
        else
            somebodyIsThere = true;
    }
    if (somebodyIsIdle && !somebodyIsThere)
        Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | kNobodyWasThere);
    return ctx.r3.u32;
})

// Says whether this console is the host of the group's session.
//   In:  nothing
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823ECD28, current_session_is_led_here, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    const uint32_t state = Load32(session + 424440);
    // The states 4 to 9 of a session: it is established
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (True(isHost))
        return 1;
    return 0;
})

// Gives a number from the settings; in the session state 3 it is another one.
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(823ECDD8, session_get_setting_82808b50, {
    if (Load8(kLifeCycle) != 0 && Load32(kLifeCycleState) == 3)
        return Load32(kSessionSetting54);
    return Load32(kSessionSetting50);
})

// Writes the beginning of a report for the server: its kind, the version of the program, and the session.
//   In:  r3 state: not used
//        r4 report: gets the facts
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(823ECE18, report_write_begin, {
    const uint32_t report = ctx.r4.u32;
    const uint32_t programNumber = Load32(kProgramNumber);
    Store16(report + 2, 0);
    // Kind 7 in version 5, and 0x2E4F = 11855, the number under which the game was built
    Store16(report, 7);
    Store32(report + 4, 5);
    Store32(report + 8, 0x2E4F);
    Store32(report + 12, programNumber);
    Store32(report + 16, 0);
    return Call(ctx, base, session_describe_to_others, report);
})

// Says whether this console is the host of a match for which players are gathered or teams are made.
//   In:  nothing
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823ECE50, match_session_is_gathering_here, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t areReady = Load8(kLifeCycle);
    uint32_t session = 0;
    uint32_t isFound = 0;
    if (areReady != 0)
    {
        const uint32_t current = Load32(kThirdSession);
        if (Load32(current + 424440) != 0)
        {
            session = current;
            isFound = 1;
        }
    }
    if (!True(isFound))
        return 0;
    const uint32_t state = Load32(session + 424440);
    // The states 4 to 9 of a session: it is established
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    if (areReady == 0)
        return 0;
    const uint32_t sessionState = Load32(kLifeCycleState);
    // The console's life cycle: 10 players are looked for and gathered, 11 the match is put together
    if (sessionState != 10 && sessionState != 11)
        return 0;
    return 1;
})

// Gives a number from the settings.
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(823ECF18, session_get_setting_82808b58, {
    return Load32(kSessionSetting58);
})

// Notes in the state of the lobby that its first step is done, while players are gathered or teams are made.
// (name unconfirmed)
H3_REPLACE_INT(823ECF28, matchmaking_note_first_step, {
    if (Load8(kLifeCycle) == 0)
        return ctx.r3.u32;
    const uint32_t sessionState = Load32(kLifeCycleState);
    if (sessionState == 10)
    {
        Store8(kGatheringBits, uint32_t(Load8(kGatheringBits)) | 1);
        return ctx.r3.u32;
    }
    if (sessionState != 11)
        return ctx.r3.u32;
    Store8(kChoosingBits, uint32_t(Load8(kChoosingBits)) | 1);
    return ctx.r3.u32;
})
