// How a group of players gets into a match on the internet ("matchmaking"). The network's life cycle goes from state to state for that:
// joining another group, preparing the search, looking for the matches of others or gathering players for one of its own, and putting the
// match together. Each state has a function that begins it, one for each round, one that says what comes next, and one that ends it.
// (types/network_names.h has the list of the states.)
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820FD270, object_sounds_forget_links);  // game_sound_dispose_from_old_map_helper
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(8233B630, object_damage_part);
H3_GAME_FUNCTION(8233CE18, object_break_off_parts);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2D58, session_open);
H3_GAME_FUNCTION(823A2EC8, session_setting_set);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823B0C68, session_choose_who_may_join);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823C96C8, session_set_places);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CBC88, session_all_consoles_have_flag);
H3_GAME_FUNCTION(823CBD38, session_any_console_has_flag);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823DD2E8, playlist_get_least_players);
H3_GAME_FUNCTION(823DD348, playlist_get_most_players);
H3_GAME_FUNCTION(823DD4A8, life_cycle_leave_match_session);
H3_GAME_FUNCTION(823DD538, matchmaking_note_result);
H3_GAME_FUNCTION(823DD748, matchmaking_tell_lobby_to_stop);
H3_GAME_FUNCTION(823DDC18, matchmaking_lobby_is_large_enough);
H3_GAME_FUNCTION(823DE0C0, matchmaking_tell_progress);
H3_GAME_FUNCTION(823DE1E0, matchmaking_all_have_moved);
H3_GAME_FUNCTION(823DE3F0, matchmaking_choose_players);
H3_GAME_FUNCTION(823DE560, lobby_choose_playlist);
H3_GAME_FUNCTION(823DE630, matchmaking_update_answer_counts);
H3_GAME_FUNCTION(823DE8A0, matchmaking_make_teams);
H3_GAME_FUNCTION(823E4378, matchmaking_party_may_start);
H3_GAME_FUNCTION(823E4440, matchmaking_choose_role);
H3_GAME_FUNCTION(823E4530, life_cycle_preparing_move_to_match);
H3_GAME_FUNCTION(823E46B0, life_cycle_preparing_begin_move);
H3_GAME_FUNCTION(823E4780, matchmaking_set_up_match);
H3_GAME_FUNCTION(823E4EA0, matchmaking_search_step);
H3_GAME_FUNCTION(823E52A8, life_cycle_searching_check_time);
H3_GAME_FUNCTION(823E53F8, session_count_ready_consoles);
H3_GAME_FUNCTION(823E5520, matchmaking_describe_match_while_gathering);
H3_GAME_FUNCTION(823E5A38, life_cycle_gathering_check_players);
H3_GAME_FUNCTION(823E5C10, life_cycle_gathering_join_others);
H3_GAME_FUNCTION(823E60A0, life_cycle_gathering_check_time);
H3_GAME_FUNCTION(823E6408, matchmaking_describe_match_while_choosing);
H3_GAME_FUNCTION(823E6D70, matchmaking_choosing_tell_progress);
H3_GAME_FUNCTION(823E6F68, matchmaking_may_go_on);
H3_GAME_FUNCTION(823E7150, matchmaking_has_enough_players);
H3_GAME_FUNCTION(823E7218, matchmaking_choosing_is_over);
H3_GAME_FUNCTION(823E7358, matchmaking_find_players_to_drop);
H3_GAME_FUNCTION(823E7620, match_plan_set);
H3_GAME_FUNCTION(823EBD18, matchmaking_give_match_up);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823F8B20, session_settings_have_arrived);
H3_GAME_FUNCTION(82403278, found_games_dispose);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(824151F0, shared_match_start_set_all);
H3_GAME_FUNCTION(82422D88, join_answer_fill);
H3_GAME_FUNCTION(82422E10, found_game_description_fill);
H3_GAME_FUNCTION(8243CDB8, gathering_state_fill);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(8243F008, game_search_add_to_history);
H3_GAME_FUNCTION(824790C8, lobby_open_of_kind);
H3_GAME_FUNCTION(8257B380, game_set_choose_four_games);
H3_GAME_FUNCTION(8257C940, match_get_reason_not_to_start);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNearlyZero = 0x82000AAC;  // 0.0002
    constexpr uint32_t kMostDamage = 0x82024078;  // 100000.0: 100,000
    constexpr uint32_t kNoFacts = 0x820266C0;  // facts for the next state: nothing
    constexpr uint32_t kAllPlaces = 0x82029720;  // the text or number for all places
    constexpr uint32_t kJoinOrder = 0x8280A740;  // the wish to join a session: which one, and where it is
    constexpr uint32_t kJoinMustGoBack = 0x8280A888;  // behind that wish: 1 when it is over
    constexpr uint32_t kJoinGoBackFromThird = 0x8280A88C;  // a number that belongs to that (not known what it means)
    // What time is it, in milliseconds? The clock may be held at one time
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // What a session does at the moment; its leader sets it, and all its consoles follow ("session-mode")
    namespace session_mode
    {
        constexpr uint32_t kLobby = 1;
        constexpr uint32_t kPreparesSearch = 6;  // also: begins the search again
        constexpr uint32_t kGoesOn = 7;          // the search is prepared, on to the next state
        constexpr uint32_t kAssembles = 8;       // the match is put together
        constexpr uint32_t kMatchIsFound = 9;
        constexpr uint32_t kMatchIsGivenUp = 10;
        constexpr uint32_t kMatchIsComplete = 11;
    }

    // Gives the mode of a session, or -1 if none is known yet
    uint32_t SessionMode(uint32_t session)
    {
        return (Load32(session + 20272) & 1) != 0 ? Load32(session + 20280) : kNone;
    }

    // The states of the life cycle that are used here, with the game's names ("pre-game", "matchmaking-start" ..)
    enum LifeCycleState : uint32_t
    {
        kPreGame = 1,
        kMatchmakingStart = 7,
        kFindMatchClient = 8,
        kFindMatch = 9,
        kFindAndAssembleMatch = 10,
        kAssembleMatch = 11,
        kArbitration = 12,
        kPostMatch = 17
    };

    // Notes that the life cycle shall go to another state, and what that state gets (16 bytes at most)
    //   Out: 2 = go to the state that was noted
    uint32_t GoTo(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t state, uint32_t facts, uint32_t size)
    {
        // {.., +96 (byte) another state is wanted, +100 which, +104 how many bytes it gets, +108 those}
        Store32(manager + 104, size);
        Store8(manager + 96, 1);
        Store32(manager + 100, state);
        SetToZero(manager + 108, 16);
        if (size != 0)
            Call(ctx, base, memory_copy, manager + 108, facts, size);
        return 2;
    }

    uint32_t SetSessionMode(PPCContext& ctx, uint8_t* base, uint32_t session, uint32_t mode)
    {
        constexpr uint32_t kSessionMode = 0x4F08;
        return Call(ctx, base, session_parameter_set_number, session + kSessionMode, mode);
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

    // Describes the match for others while it is put together: what the connections are like, how long it takes already, and how many
    // players there are.
    //   since: where the time is noted when that began
    //   Gives 1, or 0 when this console leads neither the lobby nor the match, or something is wrong with the match
    uint32_t DescribeMatch(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t since, uint32_t description)
    {
        constexpr uint32_t kNothingIsWrong = 18, kPlayerCounts = 0x66CA8, kHasPlayerCounts = 421028;
        GuestFrame frame(ctx, base, 1040);
        const uint32_t offer = frame.Address(0), manager = Load32(state + 12), match = Load32(manager + 88);
        const auto IsHost = [&](uint32_t session) { return True(Call(ctx, base, session_is_host, session)); };
        if (!IsHost(Load32(manager + 80)) || !IsHost(match) || Call(ctx, base, matchmaking_describe_group, match, offer) != kNothingIsWrong)
            return 0;
        const uint32_t began = Load32(since), seconds = uint32_t(int32_t(Now(ctx, base) - began) / 1000);
        const uint32_t playerCounts = (Load32(match + kHasPlayerCounts) & 1) != 0 ? Load32(match + kPlayerCounts) : 0;
        Call(ctx, base, join_answer_fill, offer, seconds, playerCounts, description);
        return 1;
    }

    // The search for matches ends: notes how long it took, keeps what was found for the report, and throws the list of found games away.
    // If the next state isn't the one in which the match is put together, nothing was found: that goes into the report, too
    uint32_t EndSearch(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t next)
    {
        constexpr uint32_t kChoosing = 11, kReport = 128, kSeconds = 264, kRuns = 1, kIsAsked = 4;
        // The search {(byte) bits, .., +36 when it began}
        const uint32_t manager = Load32(state + 12), report = manager + kReport, search = state + 48, began = Load32(search + 36);
        Store32(manager + kSeconds, uint32_t(int32_t(Now(ctx, base) - began) / 1000));
        Call(ctx, base, game_search_add_to_history, search, report);
        Store8(search, Load8(search) & ~kIsAsked);
        Call(ctx, base, found_games_dispose);
        Store8(search, Load8(search) & ~kRuns);
        if (Load32(next + 8) != kChoosing)
        {
            Store8(manager + 136, 1);
            Call(ctx, base, gathering_state_fill, report);
        }
        return ctx.r3.u32;  // whatever the last function left
    }

    // From now on messages are kept for the match's session. If they were already, but not to be sent yet, nothing has to go out first
    void KeepMessagesForMatch(PPCContext& ctx, uint8_t* base)
    {
        const uint32_t session = Load32(kMessagesAreKept);
        if (session != kForMatch && session != kForMatchLater)
            Call(ctx, base, session_send_kept_messages);
        Store32(kMessagesAreKept, kForMatch);
    }
}

// While another group is joined ("joining"): when this console has left the old session, the new one takes its place. If joining has failed, a
// lobby of its own is opened again.
//   In:  r3 state: {.., +12 the life cycle, .., +40 bit 0: it is done, +44 which lobby is opened then}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E3620, life_cycle_joining_update, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    // It is done already
    if ((uint32_t(Load8(state + 40)) & 1) != 0)
        return state;
    const uint32_t isLeaving = Call(ctx, base, session_is_leaving, lobby);
    // The old session isn't left yet
    if (True(isLeaving))
    {
        return isLeaving;
    }
    // The old session is gone
    if (Load32(lobby + 424440) == 0)
    {
        const uint32_t target = Load32(manager + 84);
        // The new one is gone, too: joining has failed. Open a lobby of its own
        if (Load32(target + 424440) == 0)
        {
            Call(ctx, base, session_open, Load32(lobby + 24));
            const uint32_t left = Call(ctx, base, lobby_open_of_kind, Load32(state + 44));
            Store8(state + 40, uint32_t(Load8(state + 40)) | 1);
            return left;
        }
        // The two change places: from now on the new session is the group's
        Store32(manager + 80, target);
        Store32(manager + 84, lobby);
    }
    Store8(state + 40, uint32_t(Load8(state + 40)) | 1);
    return isLeaving;
})

// While another group is joined ("joining"): says which state comes next, the lobby or the end of the match from which this console came.
//   In:  r3 state: {.., +12 the life cycle, .., +40 bit 0: it is done, .., +48 from which state it came}
//   Out: r3 = 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E36C8, life_cycle_joining_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kIsDone = 1;
    if ((Load8(state + 40) & kIsDone) == 0)
        return 1;
    // It came from the end of a match: back to that. Else to the lobby
    return GoTo(ctx, base, Load32(state + 12), Load32(state + 48) == kPostMatch ? kPostMatch : kPreGame, 0, 0);
})

// The state in which another lobby is joined begins: the own lobby is left.
//   In:  r3 state: the state of the lobby
//        r4 old: the state before
//   Out: r3 = a leftover
H3_REPLACE_INT(823E3768, life_cycle_joining_begin, {
    constexpr uint32_t kUsualPage = 2, kIsLeaving = 426768, kSessionState = 424440, kPageBits = 20476, kPage = 0x5000;
    const uint32_t state = ctx.r3.u32, old = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    Call(ctx, base, life_cycle_leave_match_session, state);
    // The state {.., +8 its number, .., +40 (byte) steps, +44 which page of the menu comes afterwards, +48 from which state it came}
    Store8(state + 40, 0);
    Store32(state + 44, kUsualPage);
    Store32(state + 48, Load32(old + 8));
    KeepMessagesFor(ctx, base, kForNobody);
    // A guest leaves the old lobby. A leader takes it along
    if (Load32(lobby + kSessionState) != 0 && !True(Call(ctx, base, session_is_leaving, lobby)))
    {
        Store32(lobby + kIsLeaving, 1);
        Call(ctx, base, session_leave, lobby, 0u);
    }
    const bool hasPage = Load32(lobby + kSessionState) != 0 && (Load32(lobby + kPageBits) & 1) != 0;
    Store32(state + 44, hasPage ? Load32(lobby + kPage) : kUsualPage);
    Store32(kPendingJoinReason, 0);
    return ctx.r3.u32;  // whatever the last function left
})

// Describes for the menu that the search for players is prepared.
//   In:  r3 the state of the lobby; r4 gets the description
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E3870, matchmaking_describe_preparing, {
    // Parts of the lobby that may be there or not: a word whose bit 0 says so, and behind it the part itself
    constexpr uint32_t kCatalog = 0x65A80, kChoice = 0x66BB0, kNumbers = 0x66CA4, kPlayerNumbers = 0x66D44, kProgress = 0x67790;
    // The catalog of lists of matches: +160 how many, +164 the lists {+0 (short) number, .., +16 name}
    constexpr uint32_t kListSize = 48, kLettersOfName = 32;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    const auto Part = [&](uint32_t part) { return (Load32(lobby + part) & 1) != 0 ? lobby + part + 4 : 0; };
    const uint32_t numbers = Part(kNumbers), players = Part(kPlayerNumbers), catalog = Part(kCatalog), choice = Part(kChoice);
    if (numbers == 0 || players == 0 || catalog == 0 || choice == 0)
        return ctx.r3.u32;
    // It goes on already: another function describes that
    if (const uint32_t progress = Part(kProgress); progress != 0 && Load8(progress) != 0)
        return ctx.r3.u32;

    // The description: +0 what is going on, +4 the name of the list, +68 .., +72 .., +76 and +77 (bytes) from the choice, +80 numbers, +120 zero
    constexpr uint32_t kIsPrepared = 1;
    Store32(description, kIsPrepared);
    Store32(description + 80, Load32(numbers));
    Copy(description + 84, players, 36);
    Copy(description + 92, players, 8);
    SetToZero(description + 120, 24);
    // Look up the list of matches that was chosen, for its name
    const int32_t count = int32_t(Load32(catalog + 160));
    const uint32_t wanted = Load16(choice);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t list = catalog + 164 + uint32_t(i) * kListSize;
        if (Load16(list) != wanted)
            continue;
        Call(ctx, base, utf8_string_to_wide, list + 16, description + 4, kLettersOfName);
        break;
    }
    Store8(description + 76, Load8(choice + 3));
    Store8(description + 77, Load8(choice + 6));
    Store32(description + 72, 0);
    Store32(description + 68, Load32(lobby + 4552));
    return ctx.r3.u32;
})

// Prepares the search for players ("matchmaking-start"): leaves the match of before, waits until all consoles of the group are ready, tests
// whether they may play the playlist, and chooses whether the group looks for the matches of others or opens one of its own.
//   In:  r3 state: {.., +12 the life cycle, .., +40 one bit for each step, .., +44 the role, +48 it has searched before, .., +60 since when
//          something speaks against the start}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E3A98, life_cycle_preparing_update, {
    enum Steps : uint32_t { kOldMatchIsLeft = 1, kAllHaveAnswered = 2, kMayStart = 4, kWaits = 8 };
    enum Role : uint32_t { kNotChosen = 0, kLooksForMatches = 1, kOpensMatch = 2 };
    constexpr uint32_t kNothingIsWrong = 18, kIsLeaving = 426768, kSessionState = 424440;
    const uint32_t state = ctx.r3.u32, steps = state + 40, role = state + 44, waitsSince = state + 60;
    GuestFrame frame(ctx, base, 1040);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), members = lobby + 32;
    const auto Has = [&](uint32_t step) { return (Load8(steps) & step) != 0; };
    const auto Note = [&](uint32_t step) { Store8(steps, Load8(steps) | step); };

    // The list of matches first
    Call(ctx, base, lobby_choose_playlist, state);
    if (!Has(kOldMatchIsLeft))
    {
        const uint32_t oldMatch = Load32(manager + 88);
        if (Load32(oldMatch + kSessionState) == 0)
        {
            Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 2);
            Note(kOldMatchIsLeft);
        }
        else if (!True(Call(ctx, base, session_is_leaving, oldMatch)))
        {
            Store32(oldMatch + kIsLeaving, 1);
            Call(ctx, base, session_leave, oldMatch, 0u);
        }
    }
    // All that follows is for the group's leader, and only when everybody is there
    if (!True(Call(ctx, base, session_is_host, lobby)) || !True(Call(ctx, base, session_peers_are_established, members)))
        return ctx.r3.u32;
    // Something speaks against playing, or a console has the bit 13 (not known what it means): back to the lobby
    if (Call(ctx, base, matchmaking_describe_group, lobby, frame.Address(0)) != kNothingIsWrong
        || True(Call(ctx, base, session_any_console_has_flag, members, 13u)))
        return SetSessionMode(ctx, base, lobby, session_mode::kLobby);

    if (!Has(kMayStart))
    {
        if (True(Call(ctx, base, matchmaking_party_may_start, state)))
        {
            Call(ctx, base, matchmaking_choose_players, state, 0u);
            Note(kMayStart);
        }
        else
        {
            // Not yet: wait a while, and then back to the lobby
            if (!Has(kWaits))
            {
                Note(kWaits);
                Store32(waitsSince, Now(ctx, base));
            }
            const uint32_t since = Load32(waitsSince);
            if (int32_t(Now(ctx, base) - since) >= int32_t(Load32(kPreparingLimit)))
            {
                Call(ctx, base, matchmaking_party_may_start, state);
                SetSessionMode(ctx, base, lobby, session_mode::kLobby);
            }
        }
    }
    if (!Has(kAllHaveAnswered)
        && True(Call(ctx, base, session_all_consoles_have_flag, Load32(Load32(state + 12) + 80) + 32, 0u, 1u)))
        Note(kAllHaveAnswered);
    if (!Has(kMayStart) || !Has(kAllHaveAnswered))
        return ctx.r3.u32;

    // Everything is known. A group that is large enough for a match of its own opens one; otherwise that is a matter of chance
    if (Load32(role) == kNotChosen)
    {
        if (True(Call(ctx, base, matchmaking_lobby_is_large_enough, lobby)))
            Store32(role, kOpensMatch);
        else
            Store32(role, Call(ctx, base, matchmaking_choose_role, state, Load32(state + 48) != 0 ? 1u : 0u));
    }
    switch (Load32(role))
    {
    case kNotChosen:
        return SetSessionMode(ctx, base, lobby, session_mode::kLobby);
    case kLooksForMatches:
        return SetSessionMode(ctx, base, lobby, session_mode::kGoesOn);
    default:
        // First bring the whole group into it
        return Call(ctx, base, life_cycle_preparing_move_to_match, state);
    }
})

// While the search for players is prepared ("matchmaking-start"): says which state comes next, back to the lobby, the search for a match of
// others, or a match of its own.
//   In:  r3 state: {.., +12 the life cycle, .., +44 the role: 0 none, 1 looks for matches, 2 opens one, +48 1: it has searched before, +52 how many
//        games it has tried, +56 which round of the search}
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
// (name unconfirmed)
H3_REPLACE_INT(823E3D78, life_cycle_preparing_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80);
    switch (SessionMode(lobby))
    {
    case session_mode::kPreparesSearch:
        return 1;
    case session_mode::kGoesOn:
        break;
    case session_mode::kMatchIsFound:
        // The leader has found one: the others follow. For the leader that isn't possible, so back to the lobby
        if (!True(Call(ctx, base, session_is_host, lobby)))
            return GoTo(ctx, base, manager, kFindMatchClient, 0, 0);
        SetSessionMode(ctx, base, lobby, session_mode::kLobby);
        return 0;
    default:
        return 0;
    }
    // Only the leader has a role; the others wait. The leader looks for the matches of others, or opens a match
    const uint32_t role = Load32(state + 44);
    if (role <= 1)
        return GoTo(ctx, base, manager, role == 0 ? kFindMatchClient : kFindMatch, 0, 0);
    // What the next state gets: {(byte) it has searched before, +4 how many games it has tried, +8 the round}
    const uint32_t facts = frame.Address(0);
    SetToZero(facts, 12);
    if (Load32(state + 48) == 1)
    {
        Store8(facts, 1);
        Store32(facts + 4, Load32(state + 52));
        Store32(facts + 8, Load32(state + 56));
    }
    return GoTo(ctx, base, manager, kFindAndAssembleMatch, facts, 12);
})

// The preparation of the search ends: notes for the report which kind of search follows.
//   In:  r3 state: {.., +12 the life cycle, .., +48 1: it has searched before}
//        r4 next: the next state {.., +8 its number}
H3_REPLACE_INT(823E4320, life_cycle_preparing_end, {
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    // Bit 1: the search is prepared
    Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) & 0xFFFFFFFD);
    const uint32_t nextState = Load32(next + 8);
    const uint32_t manager = Load32(state + 12);
    // It looks for the matches of others
    if (nextState == 9)
    {
        Store8(manager + 146, 1);
        return ctx.r3.u32;
    }
    // It opens a match of its own. After a search without success, or at once?
    if (nextState != 10)
        return ctx.r3.u32;
    if (Load32(state + 48) == 1)
    {
        Store8(manager + 148, 1);
        return ctx.r3.u32;
    }
    Store8(manager + 147, 1);
    return ctx.r3.u32;
})

// Says whether nothing speaks against starting the chosen playlist with this party.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823E4378, matchmaking_party_may_start, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    // The description of the playlists, and which one was chosen (0: not known)
    const uint32_t catalog = (Load32(lobby + 416384) & 1) != 0 ? lobby + 0x65A84 : 0;
    const uint32_t choice = (Load32(lobby + 420784) & 1) != 0 ? lobby + 0x66BB4 : 0;
    // 2: the description has arrived
    if (Load32(catalog) != 2)
        return 0;
    const uint32_t playlist = Load16(choice);
    Store16(frame.Address(0), 0);
    const uint32_t reason = Call(ctx, base, match_get_reason_not_to_start, playlist, 1u, 1u, lobby + 32, frame.Address(0));
    if (reason != 0)
        return 0;
    return 1;
})

// While the search is prepared: brings the whole group into the session of a match of its own, and goes one step on or back.
//   In:  r3 state: the state of the lobby {.., +12 the life cycle, .., +40 one bit for each step, ..}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E4530, life_cycle_preparing_move_to_match, {
    enum Steps : uint32_t { kHasBegun = 16, kIsInMatch = 32 };
    enum Task : uint32_t { kIsDone = 0, kRuns = 1 };  // all other numbers: it failed
    constexpr uint32_t kNothingIsWrong = 18, kSessionState = 424440;
    const uint32_t state = ctx.r3.u32, steps = state + 40;
    GuestFrame frame(ctx, base, 1040);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80);
    const auto Has = [&](uint32_t step) { return (Load8(steps) & step) != 0; };
    const auto Note = [&](uint32_t step) { Store8(steps, Load8(steps) | step); };

    if (!Has(kHasBegun))
    {
        Store32(kJoinProgress, kIsDone);
        Call(ctx, base, life_cycle_preparing_begin_move, state);
        Note(kHasBegun);
    }
    // Is this console in the match's session?
    if (!Has(kIsInMatch))
        if (const uint32_t task = Load32(kJoinProgress); task != kRuns)
        {
            if (task == kIsDone)
                Note(kIsInMatch);
            else
                SetSessionMode(ctx, base, lobby, session_mode::kLobby);
            Store32(kJoinProgress, kIsDone);
        }
    if (!Has(kIsInMatch))
        return ctx.r3.u32;

    // The match's session isn't there any more: back to the lobby
    const uint32_t match = Load32(manager + 88), matchState = Load32(match + kSessionState);
    if (matchState < 4 || matchState >= 10)
        return SetSessionMode(ctx, base, lobby, session_mode::kLobby);
    if (!True(Call(ctx, base, session_peers_are_established, match + 32)))
        return ctx.r3.u32;
    // Not everybody came along: back to the lobby, too
    if (!True(Call(ctx, base, matchmaking_all_have_moved, state)))
        return SetSessionMode(ctx, base, lobby, session_mode::kLobby);
    // This console prepares the match
    Call(ctx, base, matchmaking_set_up_match, state);
    const bool isGood = Call(ctx, base, matchmaking_describe_group, match, frame.Address(0)) == kNothingIsWrong;
    return SetSessionMode(ctx, base, lobby, isGood ? session_mode::kGoesOn : session_mode::kLobby);
})

// While the search is prepared: begins to bring the group into the session of a match of its own.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E46B0, life_cycle_preparing_begin_move, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    uint32_t isReady = 1;
    if ((Load32(lobby + 420784) & 1) == 0)
        isReady = 0;
    if ((Load32(lobby + 416384) & 1) == 0)
        isReady = 0;
    // Without the playlist and its description it can't go on: back to the lobby
    if (!True(isReady))
        return SetSessionMode(ctx, base, lobby, session_mode::kLobby);
    // Note the wish to join a session, without the address of another console. 1: it goes on
    Store32(kJoinProgress, 1);
    Call(ctx, base, memory_fill, kJoinOrder, 0u, 104u);
    Store8(kJoinMayBegin, 1);
    Store8(kJoinMustGoToThird, 0);
    Store32(kJoinOrderReason, 2);
    return kJoinOrder;
})

// Does nothing.
H3_REPLACE_INT(820EDDB8, unused_function_820eddb8, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820EDFF0, unused_function_820edff0, {
    return ctx.r3.u32;
})

// A character was thrown out of a vehicle, and that action is over: it moves by itself again.
//   In:  r3 unit: the character
//   Out: r3 = 1
H3_REPLACE_INT(820EE7E0, motor_task_biped_vehicle_ejection_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kWakesUp = 4, kWasWoken = 64, kCharacters = 1 << 0, kEjectionIsOver = 2;
    GuestFrame frame(ctx, base, 48);
    // The unit's data {.., +276 bits, .., +358 where its state is, .., +362 where the action's own data is, .., +1096 (2 bytes) bits of a character}
    const uint32_t data = Data(ctx, unit), taskBits = Load32(data + SignedShort(data + 362));
    // Back to the usual state, and to the usual movement
    Call(ctx, base, unit_state_change, data + SignedShort(data + 358), unit, 1u);
    Call(ctx, base, unit_start_and_keep_movement, unit, 0u, 1u, 1u, 0u, 0u);
    if ((taskBits & kWakesUp) != 0 && unit != kNone)
    {
        const uint32_t bitsAt = Data(ctx, unit) + 276;
        Store32(bitsAt, Load32(bitsAt) | kWasWoken);
        Call(ctx, base, object_wake, unit);
    }
    // Only characters (not vehicles) have the next mark
    if ((ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kCharacters) != 0)
    {
        const uint32_t bitsAt = Data(ctx, unit) + 1096;
        Store16(bitsAt, Load16(bitsAt) | kEjectionIsOver);
    }
    return 1;
})

// Says whether the health of an object is as low as it can become.
//   In:  r3 the object
//   Out: r3 = 1 or 0
H3_REPLACE_INT(820F4EE8, object_vitality_pinned, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if (object == kNone)
        return 0;
    const uint32_t data = Data(ctx, object);
    const uint32_t damageFacts = Call(ctx, base, object_get_damage_info, object);
    // Without this mark, only an object whose damage tag has bit 7 can be meant
    if ((uint32_t(Load16(data + 276)) & 1) == 0)
    {
        if (damageFacts == 0)
            return 0;
        if ((Load32(damageFacts) & 0x80) == 0)
            return 0;
    }
    // +248 is its health, from 0 to 1
    if (!(Real(data + 248) > Real(kNearlyZero)))
        return 1;
    return 0;
})

// Does nothing.
H3_REPLACE_INT(820F545C, unused_function_820f545c, {
    return ctx.r3.u32;
})

// Damages one named part of an object, for a script. If the part breaks, pieces fly away.
//   In:  r3 the object
//        r4 name: the number of the part's name
//   Out: r3 = a leftover
H3_REPLACE_INT(820F5930, object_damage_damage_section, {
    const double amount = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kPartBytes = 68, kIsDestroyed = 4;
    if (object == kNone)
        return object;
    const uint32_t damageInfo = Call(ctx, base, object_get_damage_info, object);
    if (damageInfo == 0 || name == 0 || name == kNone)
        return damageInfo;
    // Look for the part with this name
    const uint32_t count = Load32(damageInfo + 196), parts = Load32(damageInfo + 200);
    uint32_t part = 0;
    while (int32_t(part) < int32_t(count) && Load32(parts + part * kPartBytes) != name)
        ++part;
    if (part == count)
        return damageInfo;
    // Damage it. {.., +44 and +46 which pieces break off (one bit for each), +48 what else has happened, ..}
    const uint32_t results = frame.Address(0);
    const double most = Real(kMostDamage);
    SetToZero(results, 60);
    ctx.f1.f64 = amount > most ? most : amount;
    uint32_t last = Call(ctx, base, object_damage_part, damageInfo, object, kAllPlaces, 0u, part, 0u, 0u, results);
    const uint32_t pieces = Load16(results + 44), morePieces = Load16(results + 46);
    // What the damage has done to the object as a whole
    if (pieces != 0 || morePieces != 0)
        last = Call(ctx, base, object_break_off_parts, object, pieces, morePieces);
    if ((Load32(results + 48) & kIsDestroyed) != 0)
        last = Call(ctx, base, object_break_completely, object, 0u, 0u, 0u, 0u);
    return last;
})

// When a level is left: ends the sounds of the level.
//   Out: r3 = a leftover
H3_REPLACE_INT(820F8490, game_sound_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 32);
    // There is nothing to end
    if (TlsSlot(ctx, tls::kLoopingSounds) == 0)
        return ctx.r3.u32;
    if (Load8(TlsSlot(ctx, tls::kLoopingSounds) + 41) == 0)
        return ctx.r3.u32;
    // Forget which object each sound belongs to, and that sounds are there
    const uint32_t left = Call(ctx, base, object_sounds_forget_links);
    Store8(TlsSlot(ctx, tls::kLoopingSounds) + 41, 0);
    Store32(TlsSlot(ctx, tls::kGameSound) + 52, 0);
    return left;
})

// A console that isn't the leader's waits while the leader looks for a match ("matchmaking-find-match-client"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
// (name unconfirmed)
H3_REPLACE_INT(823E4900, life_cycle_waiting_for_party_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80);
    // This console leads the group now, because the old leader is gone: begin the search again
    if (True(Call(ctx, base, session_is_host, lobby)))
        SetSessionMode(ctx, base, lobby, session_mode::kPreparesSearch);
    // What the leader has decided for the group
    switch (SessionMode(lobby))
    {
    case session_mode::kPreparesSearch:
        return GoTo(ctx, base, manager, kMatchmakingStart, kNoFacts, 12);
    case session_mode::kGoesOn:
        return 1;
    case session_mode::kMatchIsFound:
        return GoTo(ctx, base, manager, kAssembleMatch, 0, 0);
    default:
        return 0;
    }
})

// A state in which this console only waits for the leader of the party begins.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E4A18, life_cycle_waiting_for_party_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Call(ctx, base, session_choose_who_may_join, 3u);
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return ctx.r3.u32;  // whatever the last function left
})

// The players want to stop the search for a match: tells it to the lobby.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E4A70, life_cycle_searching_stop, {
    const uint32_t state = ctx.r3.u32;
    return Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
})

// Describes this group for the console whose match it wants to join: who they are, and how long they are looking already.
//   In:  r3 state: {.., +12 the life cycle, .., +84 since when it searches}
//        r4 description: gets the facts, 216 bytes
//   Out: r3 = 1, or 0 when this console doesn't lead the group or something speaks against playing
H3_REPLACE_INT(823E4A78, matchmaking_describe_party_for_search, {
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1040);
    constexpr uint32_t kNothingIsWrong = 18;
    const uint32_t lobby = Load32(Load32(state + 12) + 80), group = frame.Address(0);
    if (!True(Call(ctx, base, session_is_host, lobby)) || Call(ctx, base, matchmaking_describe_group, lobby, group) != kNothingIsWrong)
        return 0;
    // The server is told for how many seconds they are looking
    const uint32_t since = Load32(state + 84), now = Now(ctx, base);
    Call(ctx, base, found_game_description_fill, group, uint32_t(int32_t(now - since) / 1000), Load32(state + 13476), description);
    return 1;
})

// While the matches of others are looked for ("matchmaking-find-match"): tells the group how it goes, and tries the games that were found.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E4B28, life_cycle_searching_update, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1024);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    // Only the leader searches
    if (!True(isHost))
        return isHost;
    const uint32_t problem = Call(ctx, base, matchmaking_describe_group, lobby, frame.Address(0));
    // 18: nothing is wrong. Else stop
    if (!(problem == 18))
        return Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
    // How good may the others be?
    Call(ctx, base, matchmaking_choose_players, state, 0u);
    Call(ctx, base, matchmaking_tell_progress, state, state + 48);
    Call(ctx, base, matchmaking_search_step, state);
    return Call(ctx, base, life_cycle_searching_check_time, state);
})

// While the matches of others are looked for ("matchmaking-find-match"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E4BD8, life_cycle_searching_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80);
    if (!True(Call(ctx, base, session_is_host, lobby)))
        return 0;
    switch (SessionMode(lobby))
    {
    case session_mode::kPreparesSearch:
    {
        // The search {(byte) bits: 1 it runs, .., +24 which round, +28 and +32 how many games were tried}. What the next state gets:
        // {1: it has searched before, +4 how many games it has tried, +8 the round, which begins again after 62}
        const uint32_t facts = frame.Address(0), search = state + 48;
        const bool isRunning = (Load8(search) & 1) != 0;
        Store32(facts, 1);
        Store32(facts + 4, isRunning ? Load32(search + 32) + Load32(search + 28) : 0);
        Store32(facts + 8, isRunning ? uint32_t(int32_t(Load32(search + 24)) % 63) : 0);
        return GoTo(ctx, base, manager, kMatchmakingStart, facts, 12);
    }
    case session_mode::kGoesOn:
        return 1;
    case session_mode::kMatchIsFound:
        return GoTo(ctx, base, manager, kAssembleMatch, 0, 0);
    default:
        return 0;
    }
})

// The state in which a match is looked for begins: nothing was found yet.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E4D50, life_cycle_searching_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 40, 0);
    Store32(state + 18680, 0);
    Call(ctx, base, memory_fill, state + 0x34B8, 0u, 5184u);
    Call(ctx, base, session_choose_who_may_join, 3u);
    KeepMessagesFor(ctx, base, kForNobodyNow);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which a match is looked for ends: notes how long it took, and throws the list of found games away.
//   In:  r3 state: the state of the lobby
//        r4 next: the next state
//   Out: r3 = a leftover
H3_REPLACE_INT(823E4DC8, life_cycle_searching_end, {
    constexpr uint32_t kSearches = 1;
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The search had begun
    if ((Load8(state + 40) & kSearches) == 0)
        return state;
    return EndSearch(ctx, base, state, next);
})

// While a match is looked for: after some time without success, tells the party to go on another way. With a closed network (kind 3) the
// search ends.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E52A8, life_cycle_searching_check_time, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSince = 18680, kNetworkIsClosed = 3;
    enum : uint32_t { kHasBegun = 1, kTimeIsKnown = 4 };  // (what 2 means isn't known: with it the time doesn't count)
    if ((Load8(state + 40) & kHasBegun) == 0)
        return state;
    uint32_t last = state;
    if (Load32(state + 56) == 3 && (Load8(state + 40) & kTimeIsKnown) == 0)
    {
        // The time counts from now on
        last = Now(ctx, base);
        Store32(state + kSince, last);
        Store8(state + 40, Load8(state + 40) | kTimeIsKnown);
    }
    if ((Load8(state + 40) & (kTimeIsKnown | 2)) != kTimeIsKnown)
        return last;
    // How long does it take already?
    const uint32_t since = Load32(state + kSince), now = Now(ctx, base), playlist = Load32(kOnlineSettings);
    const int32_t seconds = int32_t(now - since) / 1000;
    if (const uint32_t network = Call(ctx, base, network_get_nat_type); network == kNetworkIsClosed)
    {
        // The network doesn't let others in: search shorter, then stop
        if (seconds < int32_t(Load32(kSearchSeconds)))
            return network;
        Call(ctx, base, shared_match_start_set_all, Load32(Load32(state + 12) + 80) + 0x677C8, 1u);
        return Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
    }
    else if (seconds < int32_t(Load32(playlist + 196)))
        return network;
    // Open a match for others instead
    const uint32_t lobby = Load32(Load32(state + 12) + 80), opensMatch = frame.Address(0);
    SetSessionMode(ctx, base, lobby, session_mode::kPreparesSearch);
    Store8(opensMatch, 1);
    return Call(ctx, base, session_setting_set, lobby + 0x67768, opensMatch);
})

// Counts the consoles of a session that have come in completely.
//   In:  r3 members: the list of the session
//   Out: r3 = how many
H3_REPLACE_INT(823E53F8, session_count_ready_consoles, {
    const uint32_t members = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kConsoleBytes = 280, kAllDone = 8;  // {.., +76 how far it is, ..}
    uint32_t count = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
        if (Load32(members + i * kConsoleBytes + 76) == kAllDone)
            ++count;
    return count;
})

// Describes this group for others that look for players, while it has opened a match of its own.
//   In:  r3 state: {.., +12 the life cycle, .., +84 since when it searches}
//        r4 description: gets the facts, 216 bytes
//   Out: r3 = 1, or 0 when this console doesn't lead both sessions or something speaks against playing
H3_REPLACE_INT(823E5458, matchmaking_describe_party_for_gathering, {
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 1040);
    constexpr uint32_t kNothingIsWrong = 18;
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), group = frame.Address(0);
    // The leader of the group must also lead the match
    if (!True(Call(ctx, base, session_is_host, lobby)) || !True(Call(ctx, base, session_is_host, Load32(manager + 88))))
        return 0;
    if (Call(ctx, base, matchmaking_describe_group, lobby, group) != kNothingIsWrong)
        return 0;
    const uint32_t seconds = uint32_t(int32_t(Now(ctx, base) - Load32(state + 84)) / 1000);
    Call(ctx, base, found_game_description_fill, group, seconds, Load32(state + 13476), description);
    return 1;
})

// Describes the match that this console gathers, for others that want to join.
//   In:  r3 state: the state of the lobby
//        r4 description: gets the facts
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823E5520, matchmaking_describe_match_while_gathering, {
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    return DescribeMatch(ctx, base, state, state + 18680, description);
})

// While players for a match of its own are gathered ("matchmaking-find-and-assemble-match"): tells the group how it goes, and tests whether
// enough are there.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E5628, life_cycle_gathering_update, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1024);
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    // Only the leader does this work
    if (!True(isHost))
        return isHost;
    const uint32_t problem = Call(ctx, base, matchmaking_describe_group, lobby, frame.Address(0));
    // 18: nothing is wrong. Else stop
    if (!(problem == 18))
        return Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
    const uint32_t match = Load32(manager + 88);
    // How good may the others be? Then search, and look at the time
    Call(ctx, base, matchmaking_choose_players, state, 0u);
    Call(ctx, base, matchmaking_tell_progress, state, state + 48);
    Call(ctx, base, life_cycle_gathering_join_others, state);
    Call(ctx, base, life_cycle_gathering_check_time, state);
    const uint32_t isMatchHost = Call(ctx, base, session_is_host, match);
    // The match may have got another leader meanwhile
    if (!True(isMatchHost))
        return isMatchHost;
    Call(ctx, base, matchmaking_update_answer_counts, state, state + 0x49D4);
    return Call(ctx, base, life_cycle_gathering_check_players, state);
})

// While players for a match of its own are gathered ("matchmaking-find-and-assemble-match"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E56F0, life_cycle_gathering_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), match = Load32(manager + 88);
    // Without a mode, or when this console isn't the leader: back to the lobby
    if (!True(Call(ctx, base, session_is_host, lobby)))
        return 0;
    switch (SessionMode(lobby))
    {
    case session_mode::kPreparesSearch:
    {
        // It hasn't searched before
        const uint32_t facts = frame.Address(0);
        Store32(facts, 0);
        return GoTo(ctx, base, manager, kMatchmakingStart, facts, 4);
    }
    case session_mode::kGoesOn:
        // If the match was given up, begin again with the preparation
        if (!True(Call(ctx, base, session_is_host, match)) || SessionMode(match) != session_mode::kMatchIsGivenUp)
            return 1;
        SetSessionMode(ctx, base, lobby, session_mode::kPreparesSearch);
        return GoTo(ctx, base, manager, kMatchmakingStart, kNoFacts, 12);
    case session_mode::kMatchIsFound:
        // Enough players are there
        return GoTo(ctx, base, manager, kAssembleMatch, 0, 0);
    default:
        return 0;
    }
})

// The state in which players for an own match are gathered begins: notes the time, nobody is there yet.
//   In:  r3 state: the state of the lobby
//        r6 facts: how many games were tried before (three numbers)
//   Out: r3 = a leftover
H3_REPLACE_INT(823E5888, life_cycle_gathering_begin, {
    constexpr uint32_t kSince = 18680, kLastDescription = 0x4904, kTried = 18888, kCounts = 0x49D4, kSearches = 0x34B8;
    enum { kNobodyMayJoin = 3 };
    const uint32_t state = ctx.r3.u32, facts = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 40, 0);
    Store32(state + kSince, Now(ctx, base));
    Store32(state + kSince + 4, 0);
    Copy(state + kTried, facts, 12);
    // Nothing is known yet about the match, or about others
    Call(ctx, base, memory_fill, state + kLastDescription, 0u, 196u);
    Call(ctx, base, memory_fill, state + kSearches, 0u, 5184u);
    for (uint32_t i = 0; i < 9; ++i)
        Store32(state + kCounts + i * 4, 0);
    // The lobby is closed. Messages are for the match's session, but nobody is there yet who could get them
    Call(ctx, base, session_choose_who_may_join, uint32_t(kNobodyMayJoin));
    KeepMessagesFor(ctx, base, kForMatchLater);
    return ctx.r3.u32;  // whatever the last function left
})

// The state in which players are gathered ends: notes how long it took, and throws the list of found games away.
//   In:  r3 state: the state of the lobby
//        r4 next: the next state
//   Out: r3 = a leftover
H3_REPLACE_INT(823E5960, life_cycle_gathering_end, {
    constexpr uint32_t kSearches = 4;
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // There was a search for other matches besides
    if ((Load8(state + 40) & kSearches) == 0)
        return state;
    return EndSearch(ctx, base, state, next);
})

// While players are gathered: when others have come in, or some time has passed, goes on to the next step.
//   In:  r3 state: the state of the lobby: +40 one bit for each step that is done
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E5A38, life_cycle_gathering_check_players, {
    constexpr uint32_t kMayOpen = 1, kIsOpen = 2, kAsksOthers = 8, kIsJoining = 16;  // steps
    constexpr uint32_t kSince = 18680, kLastDescription = 0x4904, kDescriptionSize = 196, kStepOfSession = 0x4F08, kToChoose = 9;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), lobby = Load32(manager + 80), members = match + 32;
    // At first messages for the match are kept back; after a while they may go out
    if (Load32(kMessagesAreKept) == kForMatchLater)
    {
        const uint32_t since = Load32(state + kSince);
        if (int32_t(Now(ctx, base) - since) >= int32_t(Load32(kGatheringMessageTime)))
            KeepMessagesForMatch(ctx, base);
    }
    // Others have come in, or the match is full: the lobby goes on to the step in which the match is put together
    const bool hasOthers = int32_t(Call(ctx, base, session_count_ready_consoles, members)) > int32_t(Load32(lobby + 64));
    if (hasOthers || (True(Call(ctx, base, session_peers_are_established, members))
        && True(Call(ctx, base, matchmaking_lobby_is_large_enough, match))))
    {
        Store8(state + 40, Load8(state + 40) & ~(kAsksOthers | kIsJoining));
        // Forget the match that this console wanted to join
        Store8(kJoinMustGoBack, 1);
        Store32(kJoinGoBackFromThird, 0);
        Store8(kJoinMayBegin, 0);
        Store8(kJoinMustEnd, 0);
        Store8(kJoinMustGoToThird, 0);
        Call(ctx, base, session_parameter_set_number, lobby + kStepOfSession, kToChoose);
    }
    // What the match looks like now. Note it when anything has changed
    const uint32_t described = frame.Address(0), description = frame.Address(16), last = state + kLastDescription;
    if (True(Call(ctx, base, matchmaking_describe_match_while_gathering, state, described))
        && CompareBytes(description, last, kDescriptionSize) != 0)
    {
        Call(ctx, base, memory_copy, last, description, kDescriptionSize);
        Call(ctx, base, matchmaking_note_result, last);
    }
    // Open the match for as many players as the playlist allows
    if (const uint32_t steps = Load8(state + 40); (steps & kIsOpen) == 0 && (steps & kMayOpen) != 0)
    {
        Call(ctx, base, session_set_places, members, 0u, Call(ctx, base, playlist_get_most_players, Load32(kOnlineSettings)), 0u);
        Store8(state + 40, Load8(state + 40) | kIsOpen);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// While players are gathered: after some time without success the search ends.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E60A0, life_cycle_gathering_check_time, {
    // Bits of the lobby's state (I am not sure about the first two), and its fields
    constexpr uint32_t kIsReady = 1 << 2, kIsDone = 1 << 4, kIsWaiting = 1 << 6;
    constexpr uint32_t kBits = 40, kStep = 56, kWaitsSince = 18684, kGathers = 3;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Now = [&] { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
    if ((Load8(state + kBits) & kIsReady) == 0)
        return 0;
    // The wait begins
    if (Load32(state + kStep) == kGathers && (Load8(state + kBits) & kIsWaiting) == 0)
    {
        Store32(state + kWaitsSince, Now());
        Store8(state + kBits, Load8(state + kBits) | kIsWaiting);
    }
    if (const uint32_t bits = Load8(state + kBits); (bits & kIsWaiting) == 0 || (bits & kIsDone) != 0)
        return 0;
    // Too long: all others are told that it goes on in another way, and the search ends
    const uint32_t since = Load32(state + kWaitsSince);
    const int32_t seconds = int32_t(Now() - since) / 1000;
    if (seconds >= int32_t(Load32(kSearchSeconds)))
    {
        Call(ctx, base, shared_match_start_set_all, Load32(Load32(state + 12) + 80) + 0x677C8, 1u);
        Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
    }
    return 0;
})

// Describes for the menu how far the gathering of players for a match is: how good the match is, how many there are, and from which playlist.
//   In:  r3 state: the state of the lobby
//        r4 description: gets the facts
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E6198, matchmaking_describe_gathering, {
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kGathers = 2, kIsReady = 8, kListedBytes = 48;
    // Settings of the party and of the match: bit 0 says that one is known, and 4 bytes later comes its value
    const uint32_t task = Load32(state + 12), party = Load32(task + 80), match = Load32(task + 88);
    const uint32_t quality = party + 421028, numbers = party + 421188, progress = match + 421080, lists = match + 416384, playlist = match + 420784;
    const auto IsKnown = [&](uint32_t setting) { return (Load32(setting) & 1) != 0; };
    if (!IsKnown(quality) || !IsKnown(numbers) || !IsKnown(progress) || !IsKnown(lists) || !IsKnown(playlist)
        || Load32(progress + 4) != kGathers)
        return state;
    // {kind, +4 name of the playlist, +68 players of the group, +72 players who are ready, +76, +77, +80 how good the match is, +84 to +128 numbers}
    Store32(description, kGathers);
    Store32(description + 80, Load32(quality + 4));
    Copy(description + 84, numbers + 4, 36);
    Copy(description + 120, progress + 8, 12);
    // The name stands in the list of all playlists {.., +16 the name}
    const uint32_t number = Load16(playlist + 4), listed = lists + 168;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 164)); ++i)
    {
        if (Load16(listed + i * kListedBytes) != number)
            continue;
        Call(ctx, base, utf8_string_to_wide, listed + i * kListedBytes + 16, description + 4, 32u);
        break;
    }
    Store8(description + 76, Load8(playlist + 7));
    Store8(description + 77, Load8(playlist + 10));
    Store32(description + 68, Load32(party + 4552));
    // A player is ready when the player's console has come in completely
    const uint32_t members = match + 32;
    uint32_t ready = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524, members, i))
    {
        const uint32_t console = Load32(members + 4540 + i * 312);
        ready += Load32(members + 76 + console * 280) == kIsReady ? 1 : 0;
    }
    Store32(description + 72, ready);
    return kNone;
})

// Describes the match of this console while the teams are put together.
//   In:  r3 state: the state of the lobby
//        r4 description: gets the facts
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823E6408, matchmaking_describe_match_while_choosing, {
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    return DescribeMatch(ctx, base, state, state + 44, description);
})

// The state in which the match is put together: waits until the wanted players are there, chooses teams, map and rules, and starts.
//   In:  r3 state: the state of the lobby: +40 one bit for each step that is done
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E6510, life_cycle_choosing_update, {
    // The steps that are done, one bit each at +40 of the state (names unconfirmed)
    enum Step : uint32_t { kMayOpen = 1, kIsOpen = 2, kHasEnoughPlayers = 4, kHasGames = 8, kPartyLeaves = 32 };
    constexpr uint32_t kResultSize = 196, kConsoleSize = 280, kSettings = 0x4F08, kGames = 0x40000000, kToChange = 11, kBackToSearch = 6;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 736);
    const uint32_t described = frame.Address(0), result = frame.Address(16), games = frame.Address(224);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88);
    const auto Has = [&](uint32_t step) { return (Load8(state + 40) & step) != 0; };
    const auto Note = [&](uint32_t step, bool isDone) {
        const uint32_t steps = Load8(state + 40);
        Store8(state + 40, isDone ? steps | step : steps & ~step);
    };
    // Goes through the consoles of a session, until "action" says true
    const auto AnyConsole = [&](uint32_t session, const auto& action) {
        const uint32_t members = session + 32;
        for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone;)
        {
            if (action(console, members + console * kConsoleSize))
                return true;
            console = Call(ctx, base, bit_vector16_next_set, members, console);
        }
        return false;
    };
    // The consoles of a party that has to leave together, one bit each {bit 0 of +421304: there are some}
    const auto PartyConsoles = [&] { return Load32((Load32(match + 421304) & 1) != 0 ? match + 0x66DBC : 0); };
    // Chooses four games that all consoles have, for the vote. If there are none, the match is given up
    const auto ChooseGames = [&] {
        const uint32_t session = Load32(Load32(state + 12) + 88), playlist = Load32(session + 4552);
        uint32_t allHave = kNone;  // one bit for each set of maps
        AnyConsole(session, [&](uint32_t, uint32_t console) {
            allHave &= Load32(console + 184);
            return false;
        });
        if (!True(Call(ctx, base, game_set_choose_four_games, playlist, allHave, games)))
        {
            Call(ctx, base, matchmaking_give_match_up, state);
            return;
        }
        Call(ctx, base, match_plan_set, session + 0x667CC, games);
        Note(kHasGames, true);
    };

    // One step after the other. Each is looked at again in every tick, because players can leave
    const auto PutTogether = [&] {
        Call(ctx, base, matchmaking_update_answer_counts, state, state + 256);
        Call(ctx, base, matchmaking_choosing_tell_progress, state);
        // A party goes: wait until all of its consoles have left
        if (Has(kPartyLeaves))
        {
            const uint32_t party = PartyConsoles();
            bool isThere = false;
            AnyConsole(match, [&](uint32_t console, uint32_t) {
                isThere |= (ShiftBit(console) & party) != 0;
                return false;
            });
            if (!isThere)
                Note(kPartyLeaves, false);
        }
        if (Has(kPartyLeaves))
            return;
        // What the match looks like now. Note it when anything has changed
        if (True(Call(ctx, base, matchmaking_describe_match_while_choosing, state, described)))
        {
            const uint32_t last = state + 52;
            if (CompareBytes(result, last, kResultSize) != 0)
            {
                Call(ctx, base, memory_copy, last, result, kResultSize);
                Call(ctx, base, matchmaking_note_result, last);
            }
        }
        // Open the match for as many players as the playlist allows
        if (!Has(kIsOpen) && Has(kMayOpen))
        {
            Call(ctx, base, session_set_places, match + 32, 0u, Call(ctx, base, playlist_get_most_players, Load32(kOnlineSettings)), 0u);
            Note(kIsOpen, true);
        }
        // Are there enough players? Since when?
        if (!Has(kHasEnoughPlayers))
        {
            if (!True(Call(ctx, base, matchmaking_has_enough_players, state)))
                KeepMessagesForMatch(ctx, base);
            else
            {
                Store32(state + 48, Now(ctx, base));
                Note(kHasEnoughPlayers, true);
            }
        }
        if (!Has(kHasEnoughPlayers))
            return;
        // Are there still enough? Then, after some time, choose the games
        if (!True(Call(ctx, base, matchmaking_has_enough_players, state)))
        {
            Note(kHasEnoughPlayers, false);
            return;
        }
        if (!Has(kHasGames) && True(Call(ctx, base, matchmaking_choosing_is_over, state)))
        {
            KeepMessagesFor(ctx, base, kForNobodyNow);
            ChooseGames();
        }
        if (!Has(kHasGames))
            return;
        // When every console has got the games, the session goes on to the next state: the vote
        if (!True(Call(ctx, base, matchmaking_choosing_is_over, state)))
            Note(kHasGames, false);
        else if (True(Call(ctx, base, session_settings_have_arrived, Load32(Load32(state + 12) + 88) + kSettings, kGames)))
            Call(ctx, base, session_parameter_set_number, match + kSettings, kToChange);
    };

    if (True(Call(ctx, base, session_is_host, match)))
    {
        // Something is wrong: give the match up
        if (!True(Call(ctx, base, matchmaking_may_go_on, state)))
            Call(ctx, base, matchmaking_give_match_up, state);
        else
            PutTogether();
    }

    // The own group: choose who plays in which team
    const uint32_t group = Load32(manager + 80);
    if (!True(Call(ctx, base, session_is_host, group)))
        return 0;
    Call(ctx, base, matchmaking_choose_players, state, 1u);
    if (True(Call(ctx, base, session_is_host, match)) || (Load32(match + 421304) & 1) == 0)
        return 0;
    // Does a console of the group belong to the party that has to leave? Then the whole group goes back to the search
    const uint32_t party = PartyConsoles();
    const bool mustLeave = AnyConsole(match, [&](uint32_t console, uint32_t entry) {
        return (ShiftBit(console) & party) != 0 && AnyConsole(group, [&](uint32_t, uint32_t own) {
            return True(Call(ctx, base, network_addresses_are_same_console, entry + 40, own + 40));  // the same address?
        });
    });
    if (mustLeave)
        Call(ctx, base, session_parameter_set_number, group + kSettings, kBackToSearch);
    return 0;
})

// While the match is put together ("matchmaking-assemble-match"): says which state comes next.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E6A00, life_cycle_choosing_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    // First what has become of the match that was found, then what the leader of the group has decided
    switch (SessionMode(match))
    {
    case session_mode::kAssembles:
        break;
    case session_mode::kMatchIsGivenUp:
        // The leader brings the group back to the preparation
        if (True(Call(ctx, base, session_is_host, lobby)))
            SetSessionMode(ctx, base, lobby, session_mode::kPreparesSearch);
        break;
    case session_mode::kMatchIsComplete:
        return GoTo(ctx, base, manager, kArbitration, 0, 0);
    default:
        return 0;
    }
    // The match goes on, or was given up: follow the group
    switch (SessionMode(lobby))
    {
    case session_mode::kPreparesSearch:
        return GoTo(ctx, base, manager, kMatchmakingStart, kNoFacts, 12);
    case session_mode::kMatchIsFound:
        return 1;
    default:
        return 0;
    }
})

// The state in which the match is put together ends: notes how long it took and how it has gone.
//   In:  r3 state: the state of the lobby
//        r4 next: the next state
//   Out: r3 = a leftover
H3_REPLACE_INT(823E6C48, life_cycle_choosing_end, {
    enum State : uint32_t { kBeforeMatch = 7, kSameAgain = 12 };  // numbers of the lobby's states
    // In the lobby: how the search has gone (it is sent to a server later), and how many seconds it took
    constexpr uint32_t kReport = 128, kSeconds = 268;
    const uint32_t state = ctx.r3.u32, next = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t manager = Load32(state + 12), lobby = Load32(manager + 80), match = Load32(manager + 88);
    const auto IsHost = [&](uint32_t session) { return True(Call(ctx, base, session_is_host, session)); };
    KeepMessagesFor(ctx, base, kForNobodyNow);
    if (IsHost(lobby))
    {
        const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
        Store32(manager + kSeconds, uint32_t(int32_t(now - Load32(state + 44)) / 1000));
        if (const uint32_t nextState = Load32(next + 8); nextState != kSameAgain)
        {
            // {.., +8 it has failed, +9 this console leads the match and has set the teams, +10 it is over (1 byte each)}
            if (nextState != kBeforeMatch)
                Store8(manager + kReport + 8, 1);
            if (IsHost(match) && (Load8(state + 40) & 0x40) != 0)
                Store8(manager + kReport + 9, 1);
            Store8(manager + kReport + 10, 1);
            Call(ctx, base, gathering_state_fill, manager + kReport);
        }
    }
    Store8(match + 426752, 0);
    return 0;
})

// While the match is put together: 1 the players want to stop, 2 the match can't be made.
//   In:  r3 state: the state of the lobby
//        r4 event: what has happened
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E6D50, life_cycle_choosing_handle_event, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32;
    // The players of this group want to stop
    if (event == 1)
        return Call(ctx, base, matchmaking_tell_lobby_to_stop, state);
    if (event != 2)
        return state;
    return Call(ctx, base, matchmaking_give_match_up, state);
})

// Does nothing.
H3_REPLACE_INT(823E6D68, unused_function_823e6d68, {
    return ctx.r3.u32;
})

// Says whether the match that is put together is still possible. After too much time without enough players, it looks for some that can
// be thrown out.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823E6F68, matchmaking_may_go_on, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1056);
    constexpr uint32_t kIsRight = 18;
    enum : uint32_t { kHasEnoughPlayers = 4, kSendsPlayersAway = 16, kPartyLeaves = 32, kIsLate = 64 };
    const uint32_t playlist = Load32(kOnlineSettings), manager = Load32(state + 12), match = Load32(manager + 88);
    if (playlist == 0)
        return 0;
    const auto AllAreReady = [&] { return True(Call(ctx, base, session_peers_are_established, match + 32)); };
    const auto PlayersIn = [&](uint32_t session) { return int32_t(Load32(session + 64)); };
    // Is everybody there, and are there enough? At least more than the party has brought
    if (AllAreReady() && !True(Call(ctx, base, matchmaking_lobby_is_large_enough, match)) && PlayersIn(match) <= PlayersIn(Load32(manager + 80)))
        return 0;
    // Are the teams all right?
    if (AllAreReady() && Call(ctx, base, matchmaking_describe_group, match, frame.Address(16)) != kIsRight)
        return 0;
    // Does it take too long?
    if ((Load8(state + 40) & (kHasEnoughPlayers | kPartyLeaves)) != 0)
        return 1;
    const uint32_t since = Load32(state + 44), playlistNow = Load32(kOnlineSettings);
    const int32_t seconds = int32_t(Now(ctx, base) - since) / 1000;
    if (seconds <= int32_t(Load32(playlistNow + 204)))
        return 1;
    Store8(state + 40, Load8(state + 40) | kIsLate);
    if (!AllAreReady() || (Load8(state + 40) & kSendsPlayersAway) != 0)
        return 0;
    // Which players are too many? Send them away
    const uint32_t dropped = frame.Address(0);
    Store32(dropped, Call(ctx, base, matchmaking_find_players_to_drop, state));
    if (Load32(dropped) == 0)
        return 0;
    KeepMessagesFor(ctx, base, kForNobodyNow);
    Call(ctx, base, session_part_set_number, match + 0x66D90, dropped);
    Store8(state + 40, Load8(state + 40) | kSendsPlayersAway | kPartyLeaves);
    return 1;
})

// Says whether enough players are there for the match, and whether they can be split into teams.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823E7150, matchmaking_has_enough_players, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1040);
    const uint32_t match = Load32(Load32(state + 12) + 88);
    if (!True(Call(ctx, base, session_peers_are_established, match + 32)))
        return 0;
    // {.., +4 how many players}
    const uint32_t playlist = Load32(kOnlineSettings), group = frame.Address(0);
    Call(ctx, base, matchmaking_describe_group, match, group);
    const uint32_t most = Call(ctx, base, playlist_get_most_players, playlist), count = Load32(group + 4);
    // The match must be full, or have as many as the playlist wants at least
    if (count != most && int32_t(count) < int32_t(Call(ctx, base, playlist_get_least_players, playlist)))
        return 0;
    // Try to make teams, without keeping the result
    return True(Call(ctx, base, matchmaking_make_teams, state, 0u, 0u)) ? 1 : 0;
})
