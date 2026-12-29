// Functions for the states through which a lobby goes: waiting, starting a match, ending it, leaving; and for finding other players on
// the network.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82095E28, player_message_find);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821F6C58, random_seed_make);
H3_GAME_FUNCTION(8224A860, report_multiplayer_send);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2E38, session_setting_ask);
H3_GAME_FUNCTION(823A2EC8, session_setting_set);
H3_GAME_FUNCTION(823A2F98, session_ready_setting_set);
H3_GAME_FUNCTION(823B0C68, session_choose_who_may_join);
H3_GAME_FUNCTION(823B0CF0, session_set_peer_value);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823B5D90, two_numbers_choice_set);
H3_GAME_FUNCTION(823C4C78, statistics_send_results);
H3_GAME_FUNCTION(823C4F00, statistics_get_state);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA038, session_get_common_version);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CBC88, session_all_consoles_have_flag);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF560, session_host_drops_console);
H3_GAME_FUNCTION(823CF5E8, session_begin_handing_over);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D33C8, network_answer_measuring_get_counts);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823DD2E8, playlist_get_least_players);
H3_GAME_FUNCTION(823DD4A8, life_cycle_leave_match_session);
H3_GAME_FUNCTION(823DD7A0, match_start_can_be_made);
H3_GAME_FUNCTION(823DDAA0, match_start_note_player);
H3_GAME_FUNCTION(823DE720, session_all_are_in_main_menu);
H3_GAME_FUNCTION(823DEDD0, search_progress_set);
H3_GAME_FUNCTION(823E0F18, match_start_set_values);
H3_GAME_FUNCTION(823E1048, session_begin_change_of_host);
H3_GAME_FUNCTION(823E1140, random_number_choice_set);
H3_GAME_FUNCTION(823E3018, match_get_problem_with_results);
H3_GAME_FUNCTION(823E32B8, match_send_results);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823F7940, party_note_changed_settings);
H3_GAME_FUNCTION(823FDF00, system_session_begin_game);
H3_GAME_FUNCTION(823FDFB0, system_session_end_game);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(82400F70, console_network_note_changes);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(824113F0, session_start_status_set);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(82411C98, shared_first_players_set);
H3_GAME_FUNCTION(8243CE08, matchmaking_send_statistic);
H3_GAME_FUNCTION(8246FD00, user_find_with_own_account);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(8257AC90, matches_choose_list);
H3_GAME_FUNCTION(8257BD80, playlist_scale_by_quality);
H3_GAME_FUNCTION(8257BEA0, match_get_quality);
H3_GAME_FUNCTION(8257C588, matches_get_problem);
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
    constexpr uint32_t kMatchEndReason = 0x82808568;  // why the match has ended
    constexpr uint32_t kResultsUnwanted = 0x82A343AE;  // (byte) not 0: this match gives no results; who sets it isn't known
    constexpr uint32_t kIsInLobby = 0x83090D4C;  // 1 when a lobby was opened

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

    // What time is it, in milliseconds? The clock may be held at one time
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }
}

// Says whether an address of the network has something in it. There are short ones (4 bytes) and long ones (16 bytes).
//   In:  r3 the address: +18 its size
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823DD1C0, address_is_set, {
    const uint32_t address = ctx.r3.u32;
    if (address == 0)
        return 0;
    const uint32_t size = SignedShort(address + 18);
    // 4, and also -1: only the first four bytes count
    if (size != kNone && size != 4)
    {
        if (size != 16)
            return 0;
        for (uint32_t part = 0; part < 8; ++part)
        {
            // A long one: eight parts of two bytes. Is any of them set?
            const uint32_t partAt = address + part * 2;
            if (Load16(partAt) != 0)
                return 1;
        }
        return 0;
    }
    return (Load32(address) != 0 ? 1u : 0u);
})

// Compares two addresses of the network.
//   In:  r3 first: the first one: +18 its size
//        r4 second: the second one
//   Out: r3 = 1 if they are the same
H3_REPLACE_INT(823DD230, address_is_same, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    // Addresses of different kinds are never the same
    const uint32_t size = SignedShort(first + 18);
    if (int32_t(size) <= 0 || size != SignedShort(second + 18))
        return 0;
    // Compare byte by byte
    for (uint32_t i = 0; i < size; ++i)
        if (Load8(first + i) != Load8(second + i))
            return 0;
    return 1;
})

// Tells how much larger than the others a team may be in the matches of a playlist.
//   In:  r3 the playlist: +60 the kind of matches (0 and 1 each player alone, 2 and 3 teams; 1 and 3 ranked), +588 the difference
//   Out: r3 = how many players more
// (name unconfirmed)
H3_REPLACE_INT(823DD2B0, playlist_get_team_difference, {
    const uint32_t playlist = ctx.r3.u32;
    const uint32_t kind = Load32(playlist + 60);
    if (kind != 2)
    {
        if (kind != 3)
            return 0;
        return Load32(playlist + 588);
    }
    // Not ranked: no difference at all, or any (15 is all but one of the 16 players)
    if (Load8(playlist + 588) == 0)
        return 0;
    return 15;
})

// Tells how many players at least a match of a playlist needs.
//   In:  r3 the playlist
//   Out: r3 = 0 to 16
// (name unconfirmed)
H3_REPLACE_INT(823DD2E8, playlist_get_least_players, {
    const uint32_t playlist = ctx.r3.u32;
    const uint32_t kind = Load32(playlist + 60);
    uint32_t leastPlayers = 0;
    if (kind <= 3)
    {
        // With teams: how many teams (+576) times how many players each needs at least (+580)
        if (kind != 0 && kind != 1)
            leastPlayers = Load32(playlist + 580) * Load32(playlist + 576);
        else
            leastPlayers = Load32(playlist + 576);
        // There is no place for more than 16
        if (int32_t(leastPlayers) >= 16)
            return 16;
    }
    return leastPlayers;
})

// Tells how many players at most a match of a playlist has.
//   In:  r3 the playlist
//   Out: r3 = 0 to 16
// (name unconfirmed)
H3_REPLACE_INT(823DD348, playlist_get_most_players, {
    const uint32_t playlist = ctx.r3.u32;
    const uint32_t kind = Load32(playlist + 60);
    uint32_t mostPlayers = 0;
    if (kind <= 3)
    {
        // With teams: how many teams (+576) times how many players in each (+584)
        if (kind != 0 && kind != 1)
            mostPlayers = Load32(playlist + 584) * Load32(playlist + 576);
        else
            mostPlayers = Load32(playlist + 580);
        // There is no place for more than 16
        if (int32_t(mostPlayers) >= 16)
            return 16;
    }
    return mostPlayers;
})

// Gives how many teams a match of a playlist has. Without teams, every player counts as one.
//   In:  r3 the playlist
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(823DD3A8, playlist_get_team_count, {
    const uint32_t playlist = ctx.r3.u32;
    const uint32_t kind = Load32(playlist + 60);
    if (kind > 3)
        return 0;
    if (kind == 0 || kind == 1)
        return Load32(playlist + 580);
    return Load32(playlist + 576);
})

// Gives how many players a team of a playlist has. Without teams, that is one.
//   In:  r3 the playlist
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(823DD3F8, playlist_get_team_size, {
    const uint32_t playlist = ctx.r3.u32;
    const uint32_t kind = Load32(playlist + 60);
    if (kind != 2 && kind != 3)
        return 1;
    return Load32(playlist + 584);
})

// Changes the state of the lobby: tells the old state that it ends, and the new one that it begins.
//   In:  r3 cycle: the state now, then the objects of all states
//        r4 state: the new state
//        r5 size: how many bytes of facts belong to the change
//        r6 the facts
//   Out: r3 = a leftover
H3_REPLACE_INT(823DD420, life_cycle_change_state, {
    const uint32_t cycle = ctx.r3.u32, state = ctx.r4.u32, size = ctx.r5.u32, facts = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t oldState = Load32(cycle);
    if (oldState == state)
        return cycle;
    // The objects of the states follow behind the number of the state now
    const uint32_t oldObject = Load32(((oldState + 1) << 2) + cycle);
    const uint32_t newOffset = Load32(((state + 1) << 2) + cycle);
    // Function 3 (+12) ends a state, function 2 (+8) begins one
    CallMethod(ctx, base, oldObject, 12, newOffset);
    Store32(cycle, state);
    return CallMethod(ctx, base, newOffset, 8, oldObject, size, facts);
})

// Leaves the session of the match, if this state of the lobby doesn't need it.
//   In:  r3 state: the state of the lobby: +16 its settings
//   Out: r3 = a leftover
H3_REPLACE_INT(823DD4A8, life_cycle_leave_match_session, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t bits = Load8(state + 16);
    // 2 and 4: states that go on with this session
    if ((bits & 2) != 0)
        return state;
    if ((bits & 4) != 0)
        return state;
    const uint32_t session = Load32(Load32(state + 12) + 88);
    // No session at all
    if (Load32(session + 424440) == 0)
        return state;
    const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
    if (True(isLeaving))
        return isLeaving;
    Store32(session + 426768, 1);
    return Call(ctx, base, session_leave, session, 0u);
})

// Tells the network service what a group is like that looks for a match: 21 numbers, one after the other.
//   In:  r3 result: the description of the group (matchmaking_describe_group)
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823DD538, matchmaking_note_result, {
    const uint32_t result = ctx.r3.u32;
    constexpr uint32_t kFirstNumber = 28, kKinds = 0x8273A720;  // what kind of value each number is, 4 bytes for each
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = Call(ctx, base, user_find_with_own_account), user = found == kNone ? 0 : found;
    // {(byte) the kind of value, .., +8 the value}
    const uint32_t report = frame.Address(0);
    const auto Send = [&](uint32_t number, uint32_t value) {
        Store32(report + 8, value);
        Store8(report, Load32(kKinds + (number - kFirstNumber) * 4));
        Call(ctx, base, matchmaking_send_statistic, user, number, report);
    };
    Send(28, Load16(result));
    // The lowest and the highest skill (+148, +144), and the averages (+140, +156) of what matches count
    Send(29, Load32(result + 148));
    Send(30, Load32(result + 144));
    Send(31, Load32(result + 140));
    Send(32, Load32(result + 156));
    // 1: somebody has left too many matches before their end
    Send(34, Load8(result + 192) & 1);
    // (+184 is the language. What the numbers at +176 and +180, and bit 4 at +192 are isn't known yet)
    Send(35, Load32(result + 184));
    Send(36, Load32(result + 176));
    Send(37, Load32(result + 180));
    Send(38, (Load8(result + 192) >> 2) & 1);
    // How big may the next party be? One bit for each size from 1 to 9 in +164
    for (uint32_t i = 0; i < 9; ++i)
        Send(39 + i, (Load32(result + 164) >> i) & 1);
    Send(48, Load32(result + 188));
    // The last one is an average, too, as a fraction
    StoreFloat(report + 8, Real(result + 152));
    Store8(report, Load32(kKinds + (49 - kFirstNumber) * 4));
    return Call(ctx, base, matchmaking_send_statistic, user, 49u, report);
})

// The leader tells the lobby that the search for players shall stop.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DD748, matchmaking_tell_lobby_to_stop, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    if (!True(isHost))
        return isHost;
    // The shared value "matchmaking-abort-requested"
    Store8(frame.Address(0), 1);
    return Call(ctx, base, session_setting_ask, lobby + 0x66C4C, frame.Address(0));
})

// At the start of a match: collects the players with their consoles and teams into the shared value "initial-participants", from which all
// consoles begin the match.
//   In:  r4 the session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823DD7A0, match_start_can_be_made, {
    const uint32_t session = ctx.r4.u32;
    constexpr uint32_t kPlayerCount = 16, kPlayerBytes = 296;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4944);
    if (Load32(session + 424440) != 6)
        return 0;
    // 1 the session of the lobby, 2 a match that the server has put together
    const uint32_t kind = Load32(session + 20);
    if (kind == 1)
    {
        // When it shows a film (4), nobody has to be collected
        if ((Load32(session + 20476) & 1) != 0 && Load32(session + 0x5000) == 4)
            return 1;
        // The list is there already
        if ((Load32(session + 21088) & 1) != 0 && Load8(session + 21096) != 0)
            return 1;
    }
    // Empty places for the players {.., +24 what is known about one, 200 bytes, .., +224 72 bytes, +256, +260 nobody}
    const uint32_t consoles = frame.Address(16), players = frame.Address(128);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = players + i * kPlayerBytes;
        Call(ctx, base, memory_fill, player + 24, 0u, 200u);
        Call(ctx, base, memory_fill, player + 224, 0u, 72u);
        Store32(player + 260, kNone);
        Store32(player + 256, kNone);
    }
    SetToZero(consoles, 108);
    Call(ctx, base, memory_fill, players, 0u, kPlayerCount * kPlayerBytes);
    const uint32_t rules = kind == 1 && (Load32(session + 31504) & 1) != 0 && Load8(session + 31508) != 0 ? session + 0x7B18 : 0;
    Store32(consoles, Load32(session + 68));
    // For each console: the number of its network card
    const uint32_t members = session + 32;
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, members); peer != kNone;
        peer = Call(ctx, base, bit_vector16_next_set, members, peer))
        CopyBytes(consoles + 4 + peer * 6, members + 50 + peer * 280, 6);
    // A match that the server has put together: how even is it?
    const uint32_t isMatchmade = kind == 2 ? 1 : 0, quality = kind == 2 ? Call(ctx, base, match_get_quality, members) : 0;
    // For each player: copy what is needed. (+28 of a player: the console)
    for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members); player != kNone;
        player = Call(ctx, base, bit_vector16_next_set_4524, members, player))
    {
        const uint32_t entry = members + 4528 + player * 312;
        if (Load32(entry + 28) == kNone)
            continue;
        // (The ninth value goes over the stack)
        Store32(frame.Address(4), players + player * kPlayerBytes);
        Call(ctx, base, match_start_note_player, entry, 0u, consoles + 4, rules, 0u, player, isMatchmade, quality);
    }
    // All of it goes into the session
    Call(ctx, base, shared_first_players_set, session + 0x5238, consoles, players);
    return 1;
})

// At the start of a match: copies the facts about one player from the lobby into the description of the match.
//   In:  r3 member: the player's place in the lobby
//        r5 machines: the hardware numbers of all consoles
//        r6 the rules, or 0
//        r8 player: which player
//        r9 isMatchmade: 1 if the server has put the match together
//        r10 quality: how even the match is, in percent (match_get_quality)
//        r1 + 84 stackArgument84: gets the facts, 296 bytes
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DDAA0, match_start_note_player, {
    const uint32_t member = ctx.r3.u32, machines = ctx.r5.u32, rules = ctx.r6.u32, player = ctx.r8.u32, isMatchmade = ctx.r9.u32,
                   quality = ctx.r10.u32;
    const uint32_t entry = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 64);
    Store8(entry, 1);
    Store8(entry + 1, 0);
    // Which console the player sits at
    CopyBytes(entry + 8, Load32(member + 12) * 6 + machines, 6);
    Store16(entry + 2, Load32(member + 16));
    Store32(entry + 4, Load32(member + 28));
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(entry + 14 + i, Load16(member + 4 + i));
    // The facts about the player
    uint32_t leftover = Call(ctx, base, memory_copy, entry + 24, member + 32, 272u);
    if (True(isMatchmade))
    {
        // +292: how much the match counts for the player's skill, in percent, at least 1. It is less for an uneven match, and there is a factor
        // for the player (+136)
        leftover = Call(ctx, base, playlist_scale_by_quality, Load32(entry + 292), quality);
        Store32(entry + 292, uint32_t(std::clamp(int32_t(Load32(member + 136) * leftover) / 100, 1, 100)));
    }
    if (rules == 0)
        return leftover;
    // With teams: one that exists (0 to 7). Without teams each player is a team of their own
    const bool hasTeams = (Load8(rules + 260) & 1) != 0;
    Store32(entry + 256, hasTeams ? uint32_t(std::clamp(int32_t(Load32(entry + 256)), 0, 7)) : player);
    return leftover;
})

// Tells whether a lobby has enough players for a match of the chosen playlist without others from outside.
//   In:  r3 session: the lobby
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823DDC18, matchmaking_lobby_is_large_enough, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t playlist = Load32(kOnlineSettings);
    const uint32_t kind = Load32(playlist + 60);
    // 1 and 3 are the ranked matches: for them the answer is always no
    if (kind == 1 || kind == 3)
        return 0;
    const uint32_t least = Call(ctx, base, playlist_get_least_players, playlist);
    if (int32_t(Load32(session + 4552)) >= int32_t(least))
        return 1;
    return 0;
})

// Describes for the menu how the search for other players goes.
//   In:  r3 state: the state of the lobby
//        r4 description: gets the facts {(1) it searches, +4 the name of the list of matches (32 letters), +68 a number of the lobby, +72 0,
//          +76 and +77 (bytes) from the choice, +80 what matters most in the search, +84 what is searched for (9 numbers; the third and the
//          fourth are how far it has come), +120 how far it has come (6 numbers)}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DDC90, matchmaking_describe_search, {
    // Where the lobby has values that all its consoles share: {bits (1: it is set), the value}
    constexpr uint32_t kPreference = 421028, kProgress = 421080, kNumbers = 421188, kCatalog = 416384, kChoice = 420784;
    constexpr uint32_t kSearches = 1;  // the first number of "progress"; 3 would be: a match was found
    // The catalog of the lists of matches {.., +160 how many, +164 the lists, 48 bytes each {(2 bytes) its number, .., +16 its name}}
    constexpr uint32_t kListCount = 160, kLists = 164, kListSize = 48, kNameLength = 32;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    const auto IsSet = [&](uint32_t shared) { return (Load32(lobby + shared) & 1) != 0; };
    if (!IsSet(kPreference) || !IsSet(kProgress) || !IsSet(kNumbers) || !IsSet(kCatalog) || !IsSet(kChoice))
        return state;
    const uint32_t preference = lobby + kPreference + 4, progress = lobby + kProgress + 4, numbers = lobby + kNumbers + 4,
        catalog = lobby + kCatalog + 4, choice = lobby + kChoice + 4;
    if (Load32(progress) != kSearches)
        return state;

    Store32(description, 1);
    Store32(description + 80, Load32(preference));
    Copy(description + 120, progress + 4, 24);
    Copy(description + 84, numbers, 36);
    Store32(description + 92, Load32(progress + 8));
    Store32(description + 96, Load32(progress + 12));
    // What is the chosen list of matches called?
    const uint32_t count = Load32(catalog + kListCount), wanted = Load16(choice);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t list = catalog + kLists + i * kListSize;
        if (Load16(list) != wanted)
            continue;
        Call(ctx, base, utf8_string_to_wide, list + 16, description + 4, kNameLength);
        break;
    }
    Store8(description + 76, Load8(choice + 3));
    Store32(description + 72, 0);
    Store8(description + 77, Load8(choice + 6));
    Store32(description + 68, Load32(lobby + 4552));
    return ctx.r3.u32;
})

// Describes for the menu which match was found, and how many players are there.
//   In:  r3 state: the state of the lobby
//        r4 description: gets the facts
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DDEC0, matchmaking_describe_found_match, {
    constexpr uint32_t kMatchFound = 3, kListSize = 48, kLettersOfName = 32;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12), match = Load32(manager + 88), lobby = Load32(manager + 80);
    // Values that all consoles share {the value, .., then a bit: it is set}: how far the search has come, the list of the kinds of matches,
    // the chosen one, what matters most in the search, and what is searched for
    const auto IsSet = [](uint32_t bitAt) { return (Load32(bitAt) & 1) != 0; };
    const uint32_t progressSet = match + 421080, catalogSet = lobby + 416384, choiceSet = lobby + 420784;
    const uint32_t preferenceSet = lobby + 421028, numbersSet = lobby + 421188;
    if (!IsSet(progressSet) || !IsSet(catalogSet) || !IsSet(choiceSet) || !IsSet(preferenceSet) || !IsSet(numbersSet))
        return state;
    const auto Value = [&](uint32_t bitAt, uint32_t value) { return IsSet(bitAt) ? value : 0; };
    if (Load32(Value(progressSet, match + 0x66CDC)) != kMatchFound)
        return state;

    // The description: +0 what is going on, +4 the name of the list, +68 .., +72 .., +76 and +77 (bytes) from the choice, +80 numbers
    const uint32_t preference = Value(preferenceSet, lobby + 0x66CA8), numbers = Value(numbersSet, lobby + 0x66D48);
    Store32(description, kMatchFound);
    Copy(description + 84, numbers, 36);
    Store32(description + 80, Load32(preference));
    // Look for the name of the list of matches
    const uint32_t catalog = Value(catalogSet, lobby + 0x65A84), choice = Value(choiceSet, lobby + 0x66BB4);
    const int32_t count = int32_t(Load32(catalog + 160));
    const uint32_t wanted = uint32_t(Load16(choice));
    uint32_t answer = state;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t list = catalog + 164 + uint32_t(i) * kListSize;
        if (Load16(list) != wanted)
            continue;
        answer = list + 16;
        Call(ctx, base, utf8_string_to_wide, answer, description + 4, kLettersOfName);
        break;
    }
    Store8(description + 76, Load8(choice + 3));
    Store8(description + 77, Load8(choice + 6));
    Store32(description + 68, Load32(lobby + 4552));
    Store32(description + 72, Load32(match + 4552));
    return answer;
})

// Tells the whole lobby how the search for players goes: how many games were found, and which one is tried.
//   In:  r3 state: the state of the lobby
//        r4 search: the state of the search {(byte) 1 it runs, +4 which of the games that were found it tries, +8 the round, .., +24 how many it
//          has tried, +28 and +32 how many it has found, .., +84 the games, 824 bytes each}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DE0C0, matchmaking_tell_progress, {
    constexpr uint32_t kProgress = 0x66CB0, kSuppressProgress = 0x67768;  // two values that the lobby's consoles share
    constexpr uint32_t kGames = 84, kGameSize = 824;
    const uint32_t state = ctx.r3.u32, search = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    // The search hasn't begun
    if ((Load8(search) & 1) == 0)
        return state;
    const uint32_t lobby = Load32(Load32(state + 12) + 80), tried = Load32(search + 4);
    // {what is told, the round, +8 and +12 two numbers of the game that is tried, or 1, +16 how many were found, +20 the first number of the
    // game, or 0, +24 how many were tried, but again from 0 after 63, +28 nothing}
    const uint32_t progress = frame.Address(16);
    SetToZero(progress, 32);
    Store32(progress, 1);
    Store32(progress + 4, Load32(search + 8));
    Store32(progress + 8, 1);
    Store32(progress + 12, 1);
    Store32(progress + 16, Load32(search + 32) + Load32(search + 28));
    Store32(progress + 24, uint32_t(int32_t(Load32(search + 24)) % 63));
    if (int32_t(tried) >= 0)
    {
        const uint32_t game = search + kGames + tried * kGameSize;
        Store32(progress + 20, Load32(game));
        Store32(progress + 8, Load32(game + 160));
        Store32(progress + 12, Load32(game + 164));
    }
    Call(ctx, base, search_progress_set, lobby + kProgress, progress);
    // The shared value "matchmaking-suppress-progress" is off: show it to the players
    Store8(frame.Address(0), 0);
    return Call(ctx, base, session_setting_set, lobby + kSuppressProgress, frame.Address(0));
})

// Says whether all consoles of the lobby are also in the session of the match.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823DE1E0, matchmaking_all_have_moved, {
    constexpr uint32_t kMembers = 32, kPeers = 40, kPeerSize = 280;  // in a session, in its members, one console
    const uint32_t manager = Load32(ctx.r3.u32 + 12), lobby = Load32(manager + 80), match = Load32(manager + 88);
    GuestFrame frame(ctx, base, 64);
    // In the states 4 to 9 this console takes part in a session. And all others must be connected too
    const auto IsReady = [&](uint32_t session) {
        const uint32_t state = Load32(session + 424440);
        return state >= 4 && state < 10 && True(Call(ctx, base, session_peers_are_established, session + kMembers));
    };
    if (!IsReady(lobby) || !IsReady(match))
        return 0;
    const auto First = [&](uint32_t members) { return Call(ctx, base, bit_vector16_first_set, members); };
    const auto Next = [&](uint32_t members, uint32_t peer) { return Call(ctx, base, bit_vector16_next_set, members, peer); };
    const auto AddressOf = [](uint32_t members, uint32_t peer) { return members + kPeers + peer * kPeerSize; };
    // Look for each console of the lobby in the session of the match
    const uint32_t inLobby = lobby + kMembers, inMatch = match + kMembers;
    for (uint32_t wanted = First(inLobby); wanted != kNone; wanted = Next(inLobby, wanted))
    {
        uint32_t peer = First(inMatch);
        while (peer != kNone && !True(Call(ctx, base, network_addresses_are_same_console, AddressOf(inLobby, wanted),
            AddressOf(inMatch, peer)))) peer = Next(inMatch, peer);
        if (peer == kNone)
            return 0;
    }
    return 1;
})

// Chooses which parties are looked for: the smallest and the largest size that still fits to the group.
//   In:  r3 result: the description of the group: +164 one bit for each size of a party that fits
//        r4 the playlist: +116 the smallest, +120 the largest party that it allows
//        r5 smallestAt: gets the smallest size
//        r6 largestAt: gets the largest size
//        r7 markAt: gets a mark of the group (4 at +192)
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823DE348, matchmaking_choose_party_sizes, {
    const uint32_t result = ctx.r3.u32, playlist = ctx.r4.u32, smallestAt = ctx.r5.u32, largestAt = ctx.r6.u32, markAt = ctx.r7.u32;
    // Go through all sizes that the playlist allows: does this one fit? The lowest bit is a single player
    const uint32_t fittingSizes = Load32(result + 164), mostAllowed = Load32(playlist + 120);
    uint32_t smallest = kNone, largest = kNone;
    for (uint32_t size = Load32(playlist + 116); int32_t(size) <= int32_t(mostAllowed); ++size)
    {
        if ((ShiftBit(size - 1) & fittingSizes) == 0)
            continue;
        if (smallest == kNone)
            smallest = size;
        largest = size;
    }
    // Nothing fits: then single players
    Store32(smallestAt, smallest != kNone ? smallest : 1);
    Store32(largestAt, largest != kNone ? largest : 1);
    // (It says that only certain big parties can come; see matchmaking_describe_group)
    Store8(markAt, (Load8(result + 192) >> 2) & 1);
    return result;
})

// Takes over the playlist that the lobby has chosen, and notes whether something speaks against it.
//   In:  r3 state: the state of the lobby
//   Out: r3 = the number of the problem
H3_REPLACE_INT(823DE560, lobby_choose_playlist, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    // Which list is loaded now, and which one does the lobby want?
    const uint32_t current = Load32(kOnlineSettings);
    const uint32_t currentNumber = current != 0 ? uint32_t(Load16(current + 52)) : 0xFFFF;
    uint32_t wantedNumber = 0xFFFF;
    if ((Load32(lobby + 420784) & 1) != 0)
    {
        const uint32_t choice = (Load32(lobby + 420784) & 1) != 0 ? lobby + 0x66BB4 : 0;
        wantedNumber = uint32_t(Load16(choice));
    }
    // It is another one: get it from the server
    if (uint32_t(uint16_t(wantedNumber)) != 0xFFFF && uint32_t(uint16_t(wantedNumber)) != uint32_t(uint16_t(currentNumber)))
        Call(ctx, base, matches_choose_list, wantedNumber, 0u, 0u);
    const uint32_t problem = Call(ctx, base, matches_get_problem, 1u, ((0xFFFF - uint32_t(uint16_t(wantedNumber))) != 0 ? 1u : 0u));
    Store16(kReportPlaylist, wantedNumber);
    Store32(kReportProblem, problem);
    return problem;
})

// Once each second: looks how often others have measured the connection to this session.
//   In:  r3 state: the state of the lobby
//        r4 counts: the numbers: +4 the time of the last look
//   Out: r3 = a leftover
H3_REPLACE_INT(823DE630, matchmaking_update_answer_counts, {
    constexpr int32_t kMilliseconds = 1000;
    constexpr uint32_t kSystemSession = 426736;  // in a session: the number of the console's own session
    constexpr uint32_t kCountsSize = 28;
    const uint32_t state = ctx.r3.u32, counts = ctx.r4.u32;  // counts {(byte) is known, +4 when, +8 the numbers}
    GuestFrame frame(ctx, base, 144);
    // The network has a clock of its own that stands still during a piece of work
    const auto Now = [&] { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); };
    if (int32_t(Now() - Load32(counts + 4)) < kMilliseconds)
        return 0;
    const uint32_t numbers = frame.Address(0), description = frame.Address(32);
    const uint32_t session = Load32(Load32(state + 12) + 88);
    if (True(Call(ctx, base, system_session_get_description, Load32(session + kSystemSession), 0u, description, 0u))
        && True(Call(ctx, base, network_answer_measuring_get_counts, description, numbers)))
    {
        if (Load8(counts) == 0)
            Store8(counts, 1);
        Copy(counts + 8, numbers, kCountsSize);
    }
    Store32(counts + 4, Now());
    return 0;
})

// Tells whether all consoles of a session are back in the main menu: each one reports which map it has loaded, and how far it is.
//   In:  r4 the session
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823DE720, session_all_are_in_main_menu, {
    const uint32_t session = ctx.r4.u32;
    constexpr uint32_t kMainMenuMap = 0x10231971;
    GuestFrame frame(ctx, base, 16);
    const uint32_t members = session + 32;
    uint32_t haveAll = 1;
    // 280 bytes for each console {.., +188 which map it has, +192 how far it is: 0 it hasn't said anything yet, 2 it still loads}
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, members); peer != kNone;
        peer = Call(ctx, base, bit_vector16_next_set, members, peer))
    {
        const uint32_t console = members + peer * 280, progress = Load32(console + 192);
        if (Load32(console + 188) != kMainMenuMap)
            return 0;
        // Go on even so: another console may be in a level, and then the answer is 0, too
        if (progress == 0 || progress == 2)
            haveAll = 0;
    }
    return haveAll;
})

// The host sets the numbers (32 bytes) that say how the search goes. If they are new, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +44 the numbers
//        r4 progress: the new numbers
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823DEDD0, search_progress_set, {
    const uint32_t setting = ctx.r3.u32, progress = ctx.r4.u32;
    constexpr uint32_t kBytes = 32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Is it what everybody knows already? Bit 0 of +40 says that there is something at all
    const uint32_t kept = setting + 44;
    bool isSame = (Load32(setting + 40) & 1) != 0;
    for (uint32_t i = 0; isSame && i < kBytes; ++i)
        isSame = Load8(kept + i) == Load8(progress + i);
    if (isSame)
        return 1;
    // They are new: copy them, and note that no console has them yet
    Copy(kept, progress, kBytes);
    Store32(setting + 40, Load32(setting + 40) | 1);
    SetToZero(setting + 24, 16);
    // Function 0 tells that there is something new
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// The host sets the numbers (36 bytes) that say what is looked for. If they are new, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +44 the numbers
//        r4 wish: the new numbers
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823DEEB8, search_wish_set, {
    const uint32_t setting = ctx.r3.u32, wish = ctx.r4.u32;
    constexpr uint32_t kBytes = 36;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Is it what everybody knows already? Bit 0 of +40 says that there is something at all
    const uint32_t kept = setting + 44;
    bool isSame = (Load32(setting + 40) & 1) != 0;
    for (uint32_t i = 0; isSame && i < kBytes; ++i)
        isSame = Load8(kept + i) == Load8(wish + i);
    if (isSame)
        return 1;
    // They are new: copy them, and note that no console has them yet
    Copy(kept, wish, kBytes);
    Store32(setting + 40, Load32(setting + 40) | 1);
    SetToZero(setting + 24, 16);
    // Function 0 tells that there is something new
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// The first state, without a lobby, begins: all sessions are left.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823DEFA0, life_cycle_none_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, life_cycle_leave_match_session, state);
    const uint32_t session = Load32(Load32(state + 12) + 84);
    if (Load32(session + 424440) != 0)
    {
        Store32(session + 426768, 1);
        Call(ctx, base, session_close, session);
    }
    Call(ctx, base, session_choose_who_may_join, 0u);
    KeepMessagesFor(ctx, base, kForNobody);
    return ctx.r3.u32;  // whatever the last function left
})

// The state of waiting in the lobby begins: the session of the match is left, and the results of the last match are cleared.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823DF3E8, life_cycle_lobby_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store32(state + 44, kNone);
    Store32(state + 40, 0);
    Store32(state + 48, 0);
    const uint32_t match = Load32(manager + 84);
    // A session of a group of players is still open: close it
    if (Load32(match + 424440) != 0 && Load32(match + 20) == 2)
    {
        Store32(match + 426768, 1);
        Call(ctx, base, session_close, match);
    }
    Store8(kIsInLobby, 1);
    Call(ctx, base, memory_fill, kLevelsNotCopied, 0u, 2112u);
    Store32(kReportMatchmakingBits, 0);
    Store8(lobby + 426753, 1);
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    // Nobody is ready for the next match yet
    if (True(isHost))
    {
        Store16(frame.Address(0), 0);
        Call(ctx, base, session_ready_setting_set, lobby + 0x67798, frame.Address(0));
    }
    Call(ctx, base, session_choose_who_may_join, 0u);
    KeepMessagesFor(ctx, base, kForLobby);
    return ctx.r3.u32;  // whatever the last function left
})

// The state of waiting in the lobby ends: the messages of this state are taken away.
//   In:  r3 state: the state of the lobby
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823DF4F8, life_cycle_lobby_end, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    Store8(lobby + 426753, 0);
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    if (True(isHost))
    {
        Store32(frame.Address(0), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(8), 0);
        // The shared value "game-start-status": the lobby isn't held up by anything any more (no reason, no players)
        Store32(frame.Address(0), 1);
        Call(ctx, base, session_start_status_set, lobby + 0x65740, frame.Address(0));
    }
    Call(ctx, base, session_set_peer_value, 0u, kNone);
    // These two messages belong to the lobby only
    Call(ctx, base, player_message_remove, kPlayerMessages, alerts::kPlayerQuitFromCampaignError, 255u, 0u);
    return Call(ctx, base, player_message_remove, kPlayerMessages, alerts::kPlayerDroppedFromCampaignError, 255u, 0u);
})

// The state in which a match begins: when all is ready, the host sets the last settings and gives the start.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E0C90, life_cycle_start_update, {
    constexpr uint32_t kMatchBegins = 3;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    // Only the host, and only when the list of the players can be made. If another console would be the better host, hand the session over first
    uint32_t answer = Call(ctx, base, session_is_host, lobby);
    if (True(answer))
        answer = Call(ctx, base, match_start_can_be_made, state, lobby);
    if (True(answer))
        answer = Call(ctx, base, session_begin_change_of_host, lobby, uint32_t(Load8(state + 40)), state + 42, state + 41);
    if (!True(answer))
        return answer;
    // Now set all values, stop the countdown, and tell all consoles that the match begins (their value "session-mode")
    Call(ctx, base, match_start_set_values, state);
    Call(ctx, base, countdown_note, lobby + 0x65784, 0u, 0u, 0u, 0u);
    return Call(ctx, base, session_parameter_set_number, lobby + 0x4F08, kMatchBegins);
})

// The state in which a match begins: says whether to go on to the next state.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 0 back to the lobby, 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E0D80, life_cycle_start_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    if ((Load32(lobby + 20272) & 1) == 0)
        return 0;
    // The shared value "session-mode": 2 the start is prepared, 3 the match begins
    const uint32_t step = Load32(lobby + 20280);
    if (step == 2)
        return 1;
    if (step != 3)
        return 0;
    // Another state is wanted (+96): number 3 (+100), without any facts (+104 how many bytes, +108 the facts)
    Store32(manager + 104, 0);
    Store8(manager + 96, 1);
    Store32(manager + 100, 3);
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

// The state in which a match begins is entered.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E0E28, life_cycle_start_begin, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 41, 0);
    Store8(state + 40, 1);
    Store8(state + 42, 0);
    Store8(lobby + 426753, 0);
    if ((Load32(lobby + 31452) & 1) != 0)
    {
        const uint32_t choice = (Load32(lobby + 31452) & 1) != 0 ? lobby + 0x7AE0 : 0;
        // The shared value "start-mode" is 3: then the host isn't changed
        if (Load32(choice) == 3)
            Store8(state + 40, 0);
    }
    const uint32_t isHost = Call(ctx, base, session_is_host, lobby);
    if (True(isHost) && (Load32(lobby + 20272) & 1) != 0 && Load32(lobby + 20280) == 2)
        Call(ctx, base, party_note_changed_settings, lobby + 0x4F08, 256u);
    Call(ctx, base, session_choose_who_may_join, 0u);
    KeepMessagesFor(ctx, base, kForLobby);
    return ctx.r3.u32;  // whatever the last function left
})

// The host sets the settings that all consoles need at the start of a match: a random number, the language, the difficulty, the version.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E0F18, match_start_set_values, {
    const uint32_t state = ctx.r3.u32;
    // Settings that all consoles of the session share. Of the kind of the lobby: is it set (bit 0), and the kind
    constexpr uint32_t kRandomNumbers = 0x7848, kRandomSeed = 0x7888, kLanguage = 0x78BC, kVersion = 0x78F0, kSwitch = 0x7A84, kTwoNumbers = 424000;
    constexpr uint32_t kLobbyIsSet = 20476, kLobbyKind = 20480, kFilms = 4, kLanguageOfGame = 172, kLanguages = 12;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isOn = frame.Address(0), value = frame.Address(8);
    const uint32_t lobby = Load32(Load32(state + 12) + 80), isHost = Call(ctx, base, session_is_host, lobby);
    if (!True(isHost))
        return isHost;
    // A film has all of this in it already
    if ((Load32(lobby + kLobbyIsSet) & 1) == 0 || Load32(lobby + kLobbyKind) != kFilms)
    {
        // Two random numbers: everything that happens by chance follows from them, the same on all consoles
        SetToZero(value, 8);
        Call(ctx, base, random_bytes_make, 8u, value);
        Call(ctx, base, random_number_choice_set, lobby + kRandomNumbers, value);
        Store32(value, Call(ctx, base, random_seed_make));
        Call(ctx, base, session_part_set_number, lobby + kRandomSeed, value);
        // The language of the game
        const uint32_t language = Load32(kScenario) != 0 ? Load32(Load32(kGameGlobalsTag) + kLanguageOfGame) : 0;
        Store32(value, language < kLanguages ? language : 0);
        Call(ctx, base, session_part_set_number, lobby + kLanguage, value);
        // The version that all consoles have
        Store32(value, Call(ctx, base, session_get_common_version, lobby + 32));
        Call(ctx, base, session_part_set_number, lobby + kVersion, value);
    }
    Store8(isOn, 0);
    Call(ctx, base, session_setting_set, lobby + kSwitch, isOn);
    SetToZero(value, 8);
    return Call(ctx, base, two_numbers_choice_set, lobby + kTwoNumbers, value);
})

// Lets the session look for the best host before a match begins, once.
//   In:  r3 the session
//        r4 isWanted: 1 to do it
//        r5 isForcedAt: 1 if it must be done; is cleared
//        r6 hasBegunAt: notes that it was begun
//   Out: r3 = 1 if the session is ready
H3_REPLACE_INT(823E1048, session_begin_change_of_host, {
    const uint32_t session = ctx.r3.u32, isWanted = ctx.r4.u32, isForcedAt = ctx.r5.u32, hasBegunAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Only the host looks for a better one
    if (!True(Call(ctx, base, session_is_host, session)))
    {
        Store8(hasBegunAt, 0);
        return 0;
    }
    // It makes no sense while it isn't known how fast the connections are
    if (Load8(kNetworkSpeedIsKnown) == 0 || !True(isWanted))
        return 1;
    // 6: this console leads the session, and nothing else goes on
    if (Load32(session + 424440) != 6)
        return 0;
    if (Load8(hasBegunAt) != 0)
        return 1;
    const uint32_t isForced = Load8(isForcedAt);
    Store8(isForcedAt, 0);
    Store8(hasBegunAt, 1);
    return True(Call(ctx, base, session_begin_handing_over, session, kNone, 1u, isForced)) ? 0 : 1;
})

// The host sets the random number for a match (8 bytes). If it is another one than before, all consoles must be told again.
//   In:  r3 the setting: +24 one byte for each console that has it already, +48 the number
//        r4 choice: the new number
//   Out: r3 = 1, or 0 if this console isn't the host
H3_REPLACE_INT(823E1140, random_number_choice_set, {
    const uint32_t setting = ctx.r3.u32, choice = ctx.r4.u32;
    constexpr uint32_t kBytes = 8;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, setting)))
        return 0;
    // Is it what everybody knows already? Bit 0 of +40 says that there is something at all
    const uint32_t kept = setting + 48;
    bool isSame = (Load32(setting + 40) & 1) != 0;
    for (uint32_t i = 0; isSame && i < kBytes; ++i)
        isSame = Load8(kept + i) == Load8(choice + i);
    if (isSame)
        return 1;
    // It is new: copy it, and note that no console has it yet
    Store64(kept, Load64(choice));
    Store32(setting + 40, Load32(setting + 40) | 1);
    SetToZero(setting + 24, 16);
    // Function 0 tells that there is something new
    CallMethod(ctx, base, setting, 0);
    return 1;
})

// A match on the network has ended, perhaps because the connection was lost: shows a message why, and waits until the time is over.
//   In:  r3 the session
//        r4 wasShownAt: notes that the message was shown (byte)
//        r5 sinceAt: the time at which the waiting has begun, or NONE
//   Out: r3 = 1 to go on waiting
// (name unconfirmed)
H3_REPLACE_INT(823E1918, match_wait_after_end, {
    enum Reason : uint32_t { kHostHasGone = 6, kHasLostTouch = 7, kHasFailed = 9 };  // why it has ended
    constexpr uint32_t kNoMessage = 0, kForAllUsers = 255;
    constexpr uint32_t kSessionState = 424440, kTakesPart = 4, kIsOver = 10;  // the states between: it leaves, leads, ends or hands over
    const uint32_t session = ctx.r3.u32, wasShownAt = ctx.r4.u32, sinceAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(wasShownAt) == 0)
    {
        // For a film that several players watch together there are messages of its own
        const auto IsFilm = [&] { return True(Call(ctx, base, game_in_progress)) && True(Call(ctx, base, game_is_playback)); };
        const uint32_t reason = Load32(kMatchEndReason);
        uint32_t message = kNoMessage;
        if (reason == kHostHasGone && IsFilm() && !True(Call(ctx, base, game_is_playback_not_3)))
            message = alerts::kSavedFilmLostConnection;
        else if (reason == kHasLostTouch)
            message = IsFilm() ? alerts::kSavedFilmOosAlert : alerts::kNetworkCoopOosAlert;
        else if (reason == kHasFailed && IsFilm())
            message = alerts::kSavedFilmPlaybackError;
        if (message != kNoMessage)
            Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, kForAllUsers, 0u, 1u);
        Store8(wasShownAt, 1);
    }
    // Is one of these messages still shown? (The original asks, but does nothing with the answer)
    for (const uint32_t message : { alerts::kSavedFilmLostConnection, alerts::kSavedFilmOosAlert, alerts::kSavedFilmPlaybackError,
             alerts::kNetworkCoopOosAlert })
        if (Call(ctx, base, player_message_find, kPlayerMessages, kForAllUsers, message, 0u) != 0)
            break;

    // How long ago was it? The first time, the clock starts
    const uint32_t since = Load32(sinceAt), now = Now(ctx, base);
    if (since == kNone)
        Store32(sinceAt, now);
    const int32_t age = since == kNone ? 0 : int32_t(now - since);
    if (True(Call(ctx, base, session_is_host, session)))
        return age <= int32_t(Load32(kAfterMatchLimit));
    // The others only go on when the session still works
    const uint32_t state = Load32(session + kSessionState);
    return state < kTakesPart || state >= kIsOver || age <= int32_t(Load32(kAfterMatchLimitGuest));
})

// Tests whether the level that runs now is the one that the lobby has chosen. If not, the session is left.
//   In:  r3 the session
//   Out: r3 = the lower half of the number of the match, or kNone
// (name unconfirmed)
H3_REPLACE_INT64(823E2898, match_test_loaded_level, {
    constexpr uint64_t kNoMatch = ~uint64_t(0);
    constexpr uint32_t kMapBits = 20528, kMapChoice = 0x5034, kStepOfSession = 0x4F08, kToLeave = 4, kOthersMayCome = 426753;
    constexpr uint32_t kHostDecidesGuest = 4, kHostDecidesHost = 5;  // how the consoles work together
    const uint32_t session = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (Load8(kStaysInMatch) != 0)
        return kNoMatch;
    // The options with which the level was begun {mode, +4 (byte) how the consoles work together, .., +8 number of the match (8 bytes),
    // .., +28 campaign and +32 map, .., +304 (2 bytes) not 0: nobody may come in any more}, or 0 if none is loaded
    const uint32_t game = TlsSlot(ctx, kGame), choice = (Load32(session + kMapBits) & 1) != 0 ? session + kMapChoice : 0;
    const uint32_t options = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0) ? game + 16 : 0;
    if (choice != 0 && options != 0 && Load32(options + 28) == Load32(choice) && Load32(options + 32) == Load32(choice + 4))
    {
        const uint32_t kind = Load8(options + 4);
        const bool hostDecides = kind == kHostDecidesGuest || kind == kHostDecidesHost;
        const uint64_t matchNumber = Load64(options + 8);
        Store8(session + kOthersMayCome, hostDecides && Load16(options + 304) == 0 ? 1 : 0);
        return matchNumber;
    }
    // Another level, or none: this console can't take part
    Call(ctx, base, session_become_only_host, session, Load32(session + 20) == 2 ? 1u : 0u);
    Call(ctx, base, session_parameter_set_number, session + kStepOfSession, kToLeave);
    return kNoMatch;
})

// The state after a match: ends the match in the console's own code, sends the results to the server, and waits for all.
//   In:  r3 state: the state of the lobby: +44 one bit for each step that is done
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E29F0, life_cycle_end_match_update, {
    // The steps (I am not sure about 7 and 8)
    constexpr uint32_t kBeginWasAsked = 1 << 0, kHasBegun = 1 << 1, kResultsAreSent = 1 << 3, kEndWasAsked = 1 << 5, kHasEnded = 1 << 6;
    constexpr uint32_t kBit7 = 1 << 7, kBit8 = 1 << 8, kReportIsSent = 1 << 9, kResultsAreChecked = 1 << 10, kNoResults = 1 << 11;
    constexpr uint32_t kNeverResults = 1 << 12, kIsDone = 1 << 13;
    constexpr uint32_t kSteps = 44, kSince = 40;                                                        // in the lobby's state
    constexpr uint32_t kMembers = 32, kPeerSize = 280, kPeerBits = 276, kHasAnswered = 1 << 10;         // in the session
    constexpr uint32_t kAllIsGood = 11, kPeerCount = 16, kNoAnswer = 3;
    const uint32_t state = ctx.r3.u32, lobby = Load32(Load32(state + 12) + 80);
    GuestFrame frame(ctx, base, 64);
    const auto Steps = [&] { return uint32_t(Load16(state + kSteps)); };
    const auto Set = [&](uint32_t bits) { Store16(state + kSteps, Steps() | bits); };
    const auto SetDone = [&] {
        Store32(kReportMatchmakingBits, Load32(kReportMatchmakingBits) | 1);
        Set(kIsDone);
    };
    const auto SystemSession = [&] { return Load32(Load32(Load32(state + 12) + 80) + 426736); };
    // Is something over that the system does for its session? There are three bits for each such thing: it goes on, it worked, it failed
    const auto IsOver = [&](uint32_t session, uint32_t firstBit) {
        const uint32_t bitsAt = frame.Address(0);
        Call(ctx, base, system_session_get_flags, bitsAt, session);
        const uint32_t bits = Load16(bitsAt) >> firstBit;
        return (bits & 1) == 0 && (bits & 6) != 0;
    };

    // Once: are there results for the server?
    if ((Steps() & kResultsAreChecked) == 0)
    {
        const bool isBad = (Steps() & kNeverResults) != 0 || Call(ctx, base, match_get_problem_with_results, state) != kAllIsGood;
        Store16(state + kSteps, isBad ? Steps() | kNoResults : Steps() & ~kNoResults);
        Set(kResultsAreChecked);
    }

    const uint32_t steps = Steps();
    if ((steps & kIsDone) != 0)
        ;  // nothing more to do here
    else if ((steps & kHasBegun) == 0)
    {
        // First: the system's session begins its game
        const uint32_t session = SystemSession();
        if ((steps & kBeginWasAsked) == 0)
        {
            Call(ctx, base, system_session_begin_game, session);
            Set(kBeginWasAsked);
        }
        if ((Steps() & kHasBegun) == 0 && IsOver(session, 8))
            Set(kHasBegun);
    }
    else if ((steps & (kNoResults | kResultsAreSent)) == 0)
        Call(ctx, base, match_send_results, state);  // second: send the results
    else if ((steps & kHasEnded) == 0)
    {
        // Third: the system's session ends
        const uint32_t session = SystemSession();
        if ((steps & kEndWasAsked) == 0)
        {
            Call(ctx, base, system_session_end_game, session);
            Set(kEndWasAsked);
        }
        if ((Steps() & kHasEnded) == 0 && IsOver(session, 11))
            Set(kHasEnded);
    }
    else if ((steps & kReportIsSent) == 0 && True(Call(ctx, base, session_is_host, lobby)))
    {
        // Fourth: the host sends the report about the match. If that fails it tries again the next time
        const bool hasReport = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0;
        const bool isSent = !hasReport || Load8(kMatchStatistics + 1) == 0
            || True(Call(ctx, base, report_multiplayer_send, kMatchStatistics));
        Store16(state + kSteps, isSent ? Steps() | kReportIsSent : Steps() & ~kReportIsSent);
    }
    else if ((steps & kBit8) == 0)
    {
        Set(kBit7);
        Set(kBit8);
    }
    else
        SetDone();

    // The host lets it go on as soon as all consoles have answered and are done
    const auto Finish = [&] { Call(ctx, base, session_parameter_set_number, lobby + 0x4F08, 1u); };
    const auto HaveAllAnswered = [&] { return True(Call(ctx, base, session_is_host, lobby))
        && True(Call(ctx, base, session_all_are_in_main_menu, state, lobby)); };
    if (HaveAllAnswered() && (Steps() & kIsDone) != 0 && True(Call(ctx, base, session_all_consoles_have_flag, lobby + kMembers, 0u, 0u)))
        Finish();

    // It takes too long: stop waiting
    const uint32_t since = Load32(state + kSince), now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime)
        : Call(ctx, base, system_milliseconds);
    if (int32_t(now - since) <= int32_t(Load32(kEndOfMatchSeconds) * 1000))
        return 0;
    if ((Steps() & kIsDone) == 0)
        SetDone();
    if (!HaveAllAnswered())
        return 0;
    const uint32_t members = lobby + kMembers, own = Load32(lobby + 19092);
    const auto IsMissing = [&](uint32_t peer) { return (Load32(members + peer * kPeerSize + kPeerBits) & kHasAnswered) == 0; };
    if (IsMissing(own))
    {
        // This console itself isn't done: it leaves
        Call(ctx, base, session_host_drops_console, lobby, own, kNoAnswer);
        Finish();
        return 0;
    }
    // Drop those who don't answer
    uint32_t missing = 0;
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, members); peer != kNone; peer = Call(ctx, base, bit_vector16_next_set,
        members, peer)) if (IsMissing(peer)) missing |= ShiftBit(peer);
    for (uint32_t peer = 0; peer < kPeerCount; ++peer)
        if ((ShiftBit(peer) & missing) != 0)
            Call(ctx, base, session_host_drops_console, lobby, peer, kNoAnswer);
    return 0;
})

// The state after a match: says whether to go on to the lobby.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E2E98, life_cycle_end_match_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 13: all steps are done. "session-mode" 4 is the end of a match, so wait until the host has changed that
    if (((uint32_t(Load16(state + 44)) >> 13) & 1) == 0)
        return 1;
    const uint32_t manager = Load32(state + 12);
    const uint32_t lobby = Load32(manager + 80);
    if ((Load32(lobby + 20272) & 1) != 0 && Load32(lobby + 20280) == 4)
        return 1;
    // Another state is wanted (+96): number 1, the lobby (+100), without any facts (+104 how many bytes, +108 the facts)
    Store32(manager + 104, 0);
    Store8(manager + 96, 1);
    Store32(manager + 100, 1);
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

// The state after a match begins: notes the time, and that no step is done yet.
//   In:  r3 state: the state of the lobby
//        r4 old: the state before
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823E2F40, life_cycle_end_match_begin, {
    constexpr uint32_t kInMatch = 3, kNoMatchBefore = 4096;
    enum { kAllMayJoin = 0 };
    const uint32_t state = ctx.r3.u32, old = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_leave_match_session, state);
    // No step is done yet. 4096: this console wasn't in a match before
    Store16(state + 44, 0);
    if (Load32(old + 8) != kInMatch)
        Store16(state + 44, Load16(state + 44) | kNoMatchBefore);
    Store32(state + 40, Now(ctx, base));
    // Everybody may join again
    Call(ctx, base, session_choose_who_may_join, uint32_t(kAllMayJoin));
    KeepMessagesFor(ctx, base, kForLobby);
    return Call(ctx, base, console_network_note_changes);
})

// The state in which a match runs ends: back to the menu.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823E2FF8, life_cycle_match_end, {
    const uint32_t argument = ctx.r3.u32;
    if (Load8(kStaysInMatch) != 0)
        return argument;
    return Call(ctx, base, main_request_menu);
})

// Does nothing.
H3_REPLACE_INT(823E3010, unused_function_823e3010, {
    return ctx.r3.u32;
})

// Says why the results of a match aren't sent to the server.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 11 if all is good, else a number from 1 to 10 for the reason
H3_REPLACE_INT(823E3018, match_get_problem_with_results, {
    const uint32_t state = ctx.r3.u32;
    constexpr uint32_t kCampaign = 1, kMostConsoles = 16, kConsoleBytes = 22;
    GuestFrame frame(ctx, base, 16);
    // Nobody wants the results
    if (Load32(Load32(Load32(state + 12) + 80) + 24) != 2)
        return 1;
    // There is no match
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || (Load8(game) == 0 && Load8(game + 1) == 0))
        return 2;
    if (Load32(game + 16) == kCampaign)
        return 3;
    // A film gives no results
    if (True(Call(ctx, base, game_is_playback)))
        return 4;
    // The match didn't end as it should. (The original asks the same again for the reasons 6 and 7, so those never happen)
    if (Load8(kMatchStatistics) == 0 || Load8(kStatisticsAreDone) == 0)
        return 5;
    if (Load8(kStatisticsAreBroken) != 0)
        return 8;
    if (Load8(kResultsUnwanted) != 0)
        return 9;
    // At least two consoles must have taken part {the address, +6 (byte) the place is used, +7 (byte) must be 1 and +10 (byte) 0: what the two mean
    // isn't known}
    uint32_t consoles = 0;
    for (uint32_t i = 0; i < kMostConsoles; ++i)
    {
        const uint32_t console = kStatisticsConsoles + i * kConsoleBytes;
        if (Load8(console + 6) != 0 && Load8(console + 7) != 0 && Load8(console + 10) == 0)
            ++consoles;
    }
    return consoles > 1 ? 11 : 10;
})

// After a match: waits until the server has time, sends the results, and waits for the end of that.
//   In:  r3 state: the state of the lobby
//   Out: r3 = a leftover
H3_REPLACE_INT(823E32B8, match_send_results, {
    enum Step : uint32_t { kIsSent = 4, kIsOver = 8, kWaits = 16 };
    constexpr uint32_t kIsBusy = 1, kSteps = 44;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t steps = Load16(state + kSteps), session = Load32(Load32(state + 12) + 80);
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

// The state in which the lobby is left: leaves the session, or stays alone in it as the host.
//   In:  r3 state: the state of the lobby: +40 bit 1 when it is done, +41 1 to leave all
//   Out: r3 = a leftover
H3_REPLACE_INT(823E33D0, life_cycle_leaving_update, {
    constexpr uint32_t kIsDone = 1 << 0;  // a bit of the lobby's state
    constexpr uint32_t kBits = 40, kLeavesAll = 41;
    const uint32_t state = ctx.r3.u32, lobby = Load32(Load32(state + 12) + 80);
    GuestFrame frame(ctx, base, 32);
    const bool isInSession = Load32(lobby + 424440) != 0;
    const auto SetDone = [&] { Store8(state + kBits, Load8(state + kBits) | kIsDone); };
    if (Load8(state + kLeavesAll) == 0)
    {
        if (!isInSession)
            Store8(state + kLeavesAll, 1);
        else if (True(Call(ctx, base, session_is_leaving, lobby)))
            return 0;  // it leads the session: nothing to do yet
        else if (True(Call(ctx, base, session_is_host, lobby)) && int32_t(Load32(lobby + 64)) <= 1)
        {
            // Nobody else is in it: stay there alone
            Call(ctx, base, session_parameter_set_number, lobby + 0x4F08, 1u);
            SetDone();
        }
        else
            Call(ctx, base, session_leave, lobby, 0u);
    }
    else if (!isInSession)
        SetDone();
    else if (!True(Call(ctx, base, session_is_leaving, lobby)))
    {
        Store32(lobby + 426768, 1);
        Call(ctx, base, session_leave, lobby, 0u);
    }
    return 0;
})

// The state in which the lobby is left: says whether to go on, back to the lobby or to the first state.
//   In:  r3 state: the state of the lobby
//   Out: r3 = 1 stay, 2 go to the state that was noted
H3_REPLACE_INT(823E34C0, life_cycle_leaving_get_next, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Not all sessions are left yet
    if ((uint32_t(Load8(state + 40)) & 1) == 0)
        return 1;
    const uint32_t leavesAll = Load8(state + 41);
    const uint32_t manager = Load32(state + 12);
    Store8(manager + 96, 1);
    Store32(manager + 104, 0);
    // Another state is wanted (+96): 0, the first one (+100), without any facts (+104 how many bytes, +108 the facts)
    if (leavesAll != 0)
    {
        Store32(manager + 100, 0);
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
    }
    // Or 1, the lobby
    Store32(manager + 100, 1);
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

// The state in which the lobby is left begins.
//   In:  r3 state: the state of the lobby
//        r6 leavesAllAt: where it says (1 byte) whether all sessions are left
//   Out: r3 = a leftover
H3_REPLACE_INT(823E3560, life_cycle_leaving_begin, {
    constexpr uint32_t kUnknown = 2;
    constexpr uint32_t kMenuKind = 0x5000, kMenuKindIsSet = 20476;  // a value that all consoles share ("ui-game-mode")
    const uint32_t state = ctx.r3.u32, leavesAllAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lobby = Load32(Load32(state + 12) + 80);
    Call(ctx, base, life_cycle_leave_match_session, state);
    const uint32_t leavesAll = Load8(leavesAllAt);
    Store8(state + 41, leavesAll);
    Store8(state + 40, 0);
    if (leavesAll == 0)
    {
        // Which kind of game do the menus show? It is needed when the lobby comes back
        const bool isKnown = Load32(lobby + 424440) != 0 && (Load32(lobby + kMenuKindIsSet) & 1) != 0;
        Store32(state + 44, isKnown ? Load32(lobby + kMenuKind) : kUnknown);
    }
    Call(ctx, base, session_choose_who_may_join, 0u);
    KeepMessagesFor(ctx, base, kForNobody);
    return ctx.r3.u32;  // whatever the last function left
})
