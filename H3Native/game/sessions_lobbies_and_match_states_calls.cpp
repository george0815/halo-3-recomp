// Functions for the network: opening and joining sessions, the states of a lobby and of the search for a match, and the messages about a
// session's members and settings.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "cseries/bit_streams.h"
#include "game/open_sessions.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace simulation = h3::native::simulation;  // the kinds of games: alone, over a network, ..

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A348, controller_get_player_number);
H3_GAME_FUNCTION(82090988, session_is_hosted_here);
H3_GAME_FUNCTION(82090A28, session_describe_to_others);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821B76A8, game_options_new);
H3_GAME_FUNCTION(821B7828, game_options_make_map_valid);
H3_GAME_FUNCTION(821B7880, game_options_are_valid);
H3_GAME_FUNCTION(821B8600, game_options_match);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821E0EF0, film_file_open);
H3_GAME_FUNCTION(821E10C0, game_options_allow_scoring);
H3_GAME_FUNCTION(821E3508, main_request_next_game);
H3_GAME_FUNCTION(821E5330, level_picture_get);
H3_GAME_FUNCTION(822209D0, bits_read_text_16);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(822459E8, match_changes_read);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A1250, random_number_make_not_zero);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823B0C68, session_choose_who_may_join);
H3_GAME_FUNCTION(823B2DB8, network_get_connection);
H3_GAME_FUNCTION(823B37E0, user_note_join_failure);
H3_GAME_FUNCTION(823B5B20, short_choice_set);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823C8638, bitstream_write_player_properties);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823C8C80, bitstream_write_player_choices);
H3_GAME_FUNCTION(823C8DA8, bitstream_read_player_choices);
H3_GAME_FUNCTION(823C95C8, session_members_take_from_other);
H3_GAME_FUNCTION(823C9730, session_members_clear);
H3_GAME_FUNCTION(823C9928, session_add_console);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA6C8, session_place_add_player);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CD4F8, session_join_begin);
H3_GAME_FUNCTION(823CD870, session_values_begin);
H3_GAME_FUNCTION(823CD980, session_set_who_may_join);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CE908, session_has_id);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D1748, session_test_player_request);
H3_GAME_FUNCTION(823D1D68, session_send_join_refuse);
H3_GAME_FUNCTION(823D8AA8, match_statistics_send);
H3_GAME_FUNCTION(823D9CD0, connection_is_too_full);
H3_GAME_FUNCTION(823DB698, connection_receive_request);
H3_GAME_FUNCTION(823DD4A8, life_cycle_leave_match_session);
H3_GAME_FUNCTION(823DE7C0, online_presence_update_map);
H3_GAME_FUNCTION(823E1918, match_wait_after_end);
H3_GAME_FUNCTION(823E1ED8, match_start_from_session);
H3_GAME_FUNCTION(823E2898, match_test_loaded_level);
H3_GAME_FUNCTION(823E4A78, matchmaking_describe_party_for_search);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823EE030, channel_find_by_address);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823F5280, network_message_handle_search);
H3_GAME_FUNCTION(823F5440, network_message_handle_leave_request);
H3_GAME_FUNCTION(823F5518, session_handle_join_refuse);
H3_GAME_FUNCTION(823F55F8, session_handle_leave);
H3_GAME_FUNCTION(823F5680, network_message_handle_election);
H3_GAME_FUNCTION(823F5848, channel_handle_connect_establish);
H3_GAME_FUNCTION(823F78C0, shared_values_clear_all);
H3_GAME_FUNCTION(823F7940, party_note_changed_settings);
H3_GAME_FUNCTION(823F8AC0, session_parameters_ready);
H3_GAME_FUNCTION(823F8F78, session_settings_take_values);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(823FD5B8, system_session_create);
H3_GAME_FUNCTION(823FD888, system_session_dispose);
H3_GAME_FUNCTION(823FDA08, system_session_set_places);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(82402988, local_games_note);
H3_GAME_FUNCTION(82402F68, found_games_mark_bad);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(82407670, join_queue_add);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(824139E0, shared_playlists_set_all);
H3_GAME_FUNCTION(82414010, shared_playlist_set_all);
H3_GAME_FUNCTION(824151F0, shared_match_start_set_all);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(82424708, session_begin_leading);
H3_GAME_FUNCTION(8243C960, traffic_count_add);
H3_GAME_FUNCTION(8243CC78, time_window_add);
H3_GAME_FUNCTION(8243CD30, gathering_state_clear);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(8243ED60, game_search_update);
H3_GAME_FUNCTION(8243EE28, game_search_begin);
H3_GAME_FUNCTION(8243EF80, game_search_get_found_game);
H3_GAME_FUNCTION(8243F090, game_search_get_start_time);
H3_GAME_FUNCTION(8243F0F0, game_search_go_on);
H3_GAME_FUNCTION(82441C00, teams_make);
H3_GAME_FUNCTION(82442760, session_message_peer_connect);
H3_GAME_FUNCTION(82442888, session_message_time_synchronize);
H3_GAME_FUNCTION(82442A18, session_message_is_over);
H3_GAME_FUNCTION(82442AF0, session_message_thrown_out);
H3_GAME_FUNCTION(82442E58, session_message_new_leader);
H3_GAME_FUNCTION(82443C88, session_message_election_refused);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8257AC90, matches_choose_list);
H3_GAME_FUNCTION(8257AE00, match_lists_get_state);
H3_GAME_FUNCTION(8257AF18, hopper_find_by_number);
H3_GAME_FUNCTION(8257C3D8, playlist_is_shown);
H3_GAME_FUNCTION(8257C940, match_get_reason_not_to_start);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::game::open_sessions::OpenSession;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
}

// Makes a session that this console leads: with random numbers as its name and its key, and with the players who are signed in here, or
// with everybody from another session. If something fails, all of it is taken away again.
//   In:  r3 session: {.., +20 which of the console's sessions, +24 its kind, +32 its members, .., +424440 its state}
//        r4 bits: how it may be found and joined, 4 bits
//        r5 kind: its kind
//        r7 source: the members of another session that are taken over, or 0
//        r8 searchFacts: two facts by which others can search for it {which, its value, which, its value}
//   Out: r3 = 1 if there is a session now
// (name unconfirmed)
H3_REPLACE_INT(823CCA70, session_create, {
    const uint32_t session = ctx.r3.u32, bits = ctx.r4.u32, kind = ctx.r5.u32, source = ctx.r7.u32, searchFacts = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kOwnUserMarks = 0x82F284D0, kUserBytes = 392, kVersion = 0x2E4F, kForMatch = 2;
    enum : uint32_t { kMustConnect = 2, kStands = 4 };
    const uint32_t whichSession = Load32(session + 20), members = session + 32;
    // This is the question of test_version_has_few_levels, turned around. (It isn't known why it is asked here)
    bool isFine = Load8(kIsTestVersion) == 0 || (Load32(kTestVersionAllows) != 0 && Load8(kTestNoticeWasRead) != 0);
    // Nobody is in it yet, and nothing is known
    Call(ctx, base, session_members_clear, members);
    Store32(session + 426740, 0);
    Store8(session + 426753, 0);
    FillWords(session + 426756, 0, 4);
    FillWords(session + 426776, 0, 8);
    SetToZero(session + 426808, 64);
    Store32(session + 24, kind);
    // Where this console can be reached. If it isn't known: an address of nothing but 0
    const uint32_t ownAddress = frame.Address(32), playerNumber = frame.Address(16);
    if (!True(Call(ctx, base, network_get_local_address, ownAddress)))
        FillWords(ownAddress, 0, 9);
    // Two random numbers: the key, and the number of the session
    Call(ctx, base, random_number_make_not_zero);
    const uint64_t secretKey = ctx.r3.u64;
    Call(ctx, base, random_number_make_not_zero);
    Store64(session + 426744, ctx.r3.u64);
    if (isFine)
    {
        // The online service makes a session of its own for it
        const uint32_t systemSession = Call(ctx, base, system_session_create, kind, bits & 0xF, 0u, 0u, 0u, searchFacts);
        Store32(session + 426736, systemSession);
        isFine = systemSession != kNone;
    }
    // The others see by these counts that something has changed
    const auto NoteChange = [&]
    {
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, Load32(session + 19096) + 1);
    };
    // A new session: this console is the first in it, and leads. Then come its players, one for each controller where somebody is signed in
    const auto BeginAlone = [&]() -> uint32_t
    {
        if (!True(Call(ctx, base, session_add_console, members, 0u, uint32_t(kStands), kVersion, ownAddress, h3::native::Whole{secretKey},
            h3::native::Whole{Load64(session + 426744)})))
            return 0;
        Store32(session + 48, 0);
        Store32(session + 19092, 0);
        Store32(session + 44, 0);
        NoteChange();
        for (uint32_t i = 0; i < 4; ++i)
        {
            if (!True(Call(ctx, base, controller_get_player_number, i, playerNumber, 0u)))
                continue;
            // About this user: may play over the internet, may see what other players have made, is only a guest
            const uint32_t user = kOwnUserMarks + i * kUserBytes;
            const uint64_t account = Load64(user - 8);
            const uint32_t mark = Load8(user), mayPlayOnline = Load8(user + 1), mayUseChangedMaps = Load8(user + 8), isGuest = Load8(user + 9);
            Store8(frame.Address(7), 0);
            const uint32_t reason = Call(ctx, base, session_test_player_request, session, playerNumber, 0u, i, 0u, mayPlayOnline, mayUseChangedMaps);
            if (reason != 0)
            {
                Call(ctx, base, user_note_join_failure, i, reason);
                continue;
            }
            Store8(frame.Address(15), whichSession == kForMatch ? 1 : 0);
            Store8(frame.Address(7), isGuest);
            if (Call(ctx, base, session_place_add_player, members, 0u, i, playerNumber, h3::native::Whole{account}, mark, mayPlayOnline,
                mayUseChangedMaps)
                == kNone)
                return 0;
        }
        return 1;
    };
    // Everybody from the other session comes along
    const auto TakeOver = [&]() -> uint32_t
    {
        const uint32_t isTaken = Call(ctx, base, session_members_take_from_other, members, source, session);
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
        {
            // This console stands, the others must still connect. All get the new key and number
            const uint32_t console = members + i * 280;
            Store32(console + 76, i == Load32(session + 48) ? kStands : kMustConnect);
            NoteChange();
            Store64(console + 280, secretKey);
            Store64(console + 288, Load64(session + 426744));
        }
        // In a match session every place is open to all (1), in another one they are kept for friends (0)
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524, members,
            i))
            Store8(members + i * 312 + 4552, whichSession == kForMatch ? 1 : 0);
        const uint32_t ownSession = Load32(session + 32);
        Store32(session + 52, 0);
        Store32(session + 56, 0);
        Store8(session + 60, 0);
        // The online service must offer no free places for it yet
        if (ownSession != 0)
            Call(ctx, base, system_session_set_places, Load32(ownSession + 426736), 0u, 0u, 0u, uint32_t(Load8(session + 61)));
        NoteChange();
        return isTaken;
    };
    const uint32_t answer = !isFine ? 0 : source == 0 ? BeginAlone() : TakeOver();
    if (True(answer))
    {
        // It worked: note when, and begin to lead
        Store32(Load32(session + 8) + (Load32(session + 16) + 3) * 8, Load32(session + 426736));
        Store32(session + 426728, 0 - Now(ctx, base));
        Store8(session + 426724, 1);
        Call(ctx, base, session_begin_leading, session);
        Call(ctx, base, session_values_begin, session);
        return answer;
    }
    // It failed: clean up
    if (const uint32_t systemSession = Load32(session + 426736); systemSession != kNone)
    {
        Call(ctx, base, system_session_dispose, systemSession);
        Store32(session + 426736, kNone);
    }
    Call(ctx, base, session_members_clear, members);
    return answer;
})

// Joins a session that another console leads. First it puts together who comes along: the consoles and players of a party, or the
// players who are signed in on this console.
//   In:  r3 session: the session to use here
//        r4 kindOfPlaces: one bit for each kind
//        r5 kind: its kind
//        r6 mostPlayers: how many players it can have
//        r7 sessionId: the number of the session
//        r8 sessionKey: its key
//        r9 address: the address of the console that leads it
//        r1 + 84 party: the members who come along, or 0
//        r1 + 92 facts: 220 bytes about the group, or 0
//        r1 + 100 lastWord: handed on
//   Out: r3 = 1 if it begins
// (name unconfirmed)
H3_REPLACE_INT(823CCF80, session_join, {
    constexpr uint32_t kOwnProperties = 0x82F28488, kOwnPropertiesBytes = 392, kSignedIn = 1;
    constexpr uint32_t kConsoleBytes = 56, kPlayerBytes = 64;
    const uint32_t lastWord = Load32(ctx.r1.u32 + 100), facts = Load32(ctx.r1.u32 + 92), party = Load32(ctx.r1.u32 + 84);
    const uint32_t isBySearch = Load8(ctx.r1.u32 + 119);
    const uint64_t attemptNumber = ctx.r10.u64;
    const uint32_t session = ctx.r3.u32, kindOfPlaces = ctx.r4.u32, kind = ctx.r5.u32, mostPlayers = ctx.r6.u32, sessionId = ctx.r7.u32;
    const uint32_t sessionKey = ctx.r8.u32, address = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2672);
    // This is the question of test_version_has_few_levels, turned around. (It isn't known why it is asked here)
    const bool isFine = Load8(kIsTestVersion) == 0 || (Load32(kTestVersionAllows) != 0 && Load8(kTestNoticeWasRead) != 0);
    // The facts about the group, 2168 bytes, all 0 at first: {number of the attempt, +8 number of the group, +16 how many consoles, +20 those
    // (56 bytes each), .., +916 how many players, +920 those (64 bytes each), .., +1944 (byte) by a search, +1948 what is known about the group}
    const uint32_t group = frame.Address(368), consoles = group + 20, players = group + 920;
    Call(ctx, base, memory_fill, group, 0u, 2168u);
    Store64(group, attemptNumber);
    Store8(group + 1944, isBySearch);
    if (facts != 0)
        Call(ctx, base, memory_copy, group + 1948, facts, 220u);
    // What the others hear about a player besides the number: the account, four marks, the rank, and what was chosen
    const auto NotePlayer = [&](uint32_t player, uint32_t properties)
    {
        Store64(player + 8, Load64(properties + 64));
        Store8(player + 16, Load8(properties + 72));
        Store8(player + 17, Load8(properties + 73));  // may play online
        Store8(player + 18, Load8(properties + 80));  // may use changed maps
        Store8(player + 19, Load8(properties + 81));  // is a guest
        Copy(player + 20, properties + 112, 16);
        Copy(player + 36, properties + 172, 28);
    };
    uint32_t playerCount = 0;
    if (party == 0)
    {
        // Only this console: with a random number for the group, and the version of the game
        Store32(group + 16, 1);
        Call(ctx, base, random_number_make_not_zero);
        Store64(group + 8, ctx.r3.u64);
        Store32(consoles + 36, 0x2E4F);
        const uint32_t hasAddress = Call(ctx, base, network_get_local_address, consoles);
        // Without an address nobody can answer
        if (!True(hasAddress))
            return hasAddress;
        // A player for each controller where somebody is signed in
        const uint32_t properties = frame.Address(96), choices = frame.Address(296);
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t player = players + playerCount * kPlayerBytes, own = kOwnProperties + i * kOwnPropertiesBytes;
            if (!True(Call(ctx, base, controller_get_player_number, i, player, 0u)))
            {
                Store32(consoles + 40 + i * 4, kNone);
                continue;
            }
            // What the user is like (200 bytes) and what was chosen (72 bytes)
            Call(ctx, base, memory_fill, properties, 0u, 200u);
            Call(ctx, base, memory_fill, choices, 0u, 72u);
            if (Load32(own - 16) == kSignedIn)
                Call(ctx, base, memory_copy, properties, own, 272u);
            NotePlayer(player, properties);
            Store32(consoles + 40 + i * 4, playerCount++);
        }
        Store32(group + 916, playerCount);
    }
    else
    {
        // A whole party comes along. Here each of its places gets the player's number in the group
        const uint32_t numbers = frame.Address(32);
        Store32(numbers, 0);
        Call(ctx, base, memory_fill, numbers + 4, 0u, 60u);
        Store32(group + 16, Load32(party + 32));
        Store64(group + 8, Load64(party + (Load32(party + 16) + 1) * 280));
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, party); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524, party, i))
        {
            const uint32_t player = players + playerCount * kPlayerBytes, from = party + i * 312 + 4532;
            CopyBytes(player, from, 8);
            NotePlayer(player, from + 28);
            Store32(numbers + i * 4, playerCount++);
        }
        Store32(group + 916, playerCount);
        // And each of its consoles: the address, the version of the game, and which of the players sit at it
        uint32_t console = consoles;
        for (uint32_t i = Call(ctx, base, bit_vector16_first_set, party); i != kNone; i = Call(ctx, base, bit_vector16_next_set, party, i))
        {
            const uint32_t from = party + i * 280 + 40;
            Call(ctx, base, memory_copy, console, from, 36u);
            Store32(console + 36, Load32(from + 40));
            for (uint32_t j = 0; j < 4; ++j)
            {
                const uint32_t place = Load32(from + 260 + j * 4);
                Store32(console + 40 + j * 4, place != kNone ? Load32(numbers + place * 4) : kNone);
            }
            console += kConsoleBytes;
        }
        if (!isFine)
            return 0;
    }
    // The last values are handed on on the stack
    Store64(frame.Address(0), attemptNumber);
    Store32(frame.Address(20), lastWord);
    Store32(frame.Address(12), group);
    Store32(frame.Address(28), 2);
    return Call(ctx, base, session_join_begin, session, kindOfPlaces, kind, mostPlayers, sessionId, sessionKey, address, 0u);
})

// Tells whether nothing holds the match up: every console that takes part has room in its connection for what must be sent. A connection
// that is too full is asked to tell when there is room again.
//   In:  r3 watcher: the state {.., +8 which kind of match this console takes part in, .., +24 how far it is}
//   Out: r3 = 1 if the game can go on
// (name unconfirmed)
H3_REPLACE_INT(823D4A78, match_views_are_ready, {
    const uint32_t watcher = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kInStep = 4, kIsOpen = 5, kConnectionBytes = 4328;
    constexpr uint32_t kSynchronousUpdate = 38;  // the message that brings the players' input to all
    // Kinds: 3 and 4 a match, 5 and 6 a film that is watched together, 7 and 8 a match over the internet; the even ones are clients, which don't
    // wait for others
    if (const uint32_t kind = Load32(watcher + 8); kind != 3 && kind != 5)
        return 1;
    if (Load32(watcher + 24) != kInStep)
        return 0;
    // All views in this state, one after the other
    const uint32_t found = frame.Address(0), walk = frame.Address(8);
    Store32(walk, kInStep);
    Store32(walk + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, watcher, walk, found)))
    {
        // Is the connection to this console too full?
        const uint32_t view = Load32(found), number = Load32(view + 40);
        if (number == kNone)
            return 0;
        if (!True(Call(ctx, base, connection_is_too_full, Load32(view + 36), 0u, number, kSynchronousUpdate)))
            continue;
        // Yes: note that this message waits for room
        const uint32_t connection = Load32(view + 36) + number * kConnectionBytes;
        if (Load32(connection + 2628) == kIsOpen)
            Store64(connection + 4376, Load64(connection + 4376) | uint64_t(1) << kSynchronousUpdate);
        return 0;
    }
    return 1;
})

// Sends the results of the match to another console when there is something new. It isn't done too often, except at the end of the
// match, and not while the connection is too full.
//   In:  r3 sender: {the view, .., +5 1 if it may send, .., +16 what the other console knows already; its first byte: the results are the last ones,
//        .., +24736 when it was sent last}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823D88F8, simulation_view_send_statistics, {
    const uint32_t sender = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kKindOfMessage = 43, kConnectionBytes = 4328, kIsOpen = 5;
    // The other console has a connection, and has said that it is ready
    const uint32_t view = Load32(sender), viewKind = Load32(view + 4);
    if ((viewKind != 3 && viewKind != 4) || Load32(view + 64) == 0 || Load8(view + 121) == 0)
        return sender;
    if (Load8(sender + 5) == 0 || Load8(kKeepsStatistics) == 0)
        return sender;
    // At once if it was never sent, or if the match is over and the other console doesn't have the last results yet. Otherwise only when
    // enough time has gone by
    const uint32_t lastTime = Load32(sender + 24736);
    const bool isOver = Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0, hasLastResults = Load8(sender + 16) != 0;
    if (lastTime != kNone && (hasLastResults || !isOver))
    {
        const uint32_t now = Now(ctx, base);
        if (int32_t(now - lastTime) <= int32_t(Load32(kStatisticsPause)))
            return now;
    }
    const uint32_t viewNow = Load32(sender), connection = Load32(viewNow + 40);
    const uint32_t isTooFull = connection != kNone ? Call(ctx, base, connection_is_too_full, Load32(viewNow + 36), 0u, connection, kKindOfMessage)
        : 1;
    if (!True(isTooFull))
        return Call(ctx, base, match_statistics_send, sender);
    // Too full: note that this kind of message waits for room (+4376, one bit for each kind)
    if (const uint32_t waiting = Load32(viewNow + 40); waiting != kNone)
    {
        const uint32_t channel = Load32(viewNow + 36) + waiting * kConnectionBytes;
        if (Load32(channel + 2628) == kIsOpen)
            Store64(channel + 4376, Load64(channel + 4376) | uint64_t(1) << kKindOfMessage);
    }
    return isTooFull;
})

// Learns from what became of a packet. If it has arrived, the time that it took goes into the estimate of how slow the connection is,
// and from that follows how long to wait before something is sent again. Arrived and lost packets are counted, too.
//   In:  r3 packets: {.., +16 the settings of the connection}
//        r4 channel: the connection {.., +2756 the usual time to the other console and back, +2760 how much it varies, .., +4132 how
//          many arrived, +4136 how many were lost}
//        r5 fate: what became of it: 1, 4, 5 arrived, 2 .., 3 lost
//        r7 size: how large it was
//        r8 roundTrip: how long it took, or -1
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DB9B0, channel_note_packet_result, {
    const uint32_t packets = ctx.r3.u32, channel = ctx.r4.u32, fate = ctx.r5.u32, size = ctx.r7.u32, roundTrip = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t answer = packets;
    if (roundTrip != kNone && (fate == 4 || fate == 1 || fate == 5))
    {
        Call(ctx, base, traffic_count_add, channel + 3272, size);
        const bool isMeasured = Load8(channel + 4076) != 0;
        if (isMeasured)
            Store32(channel + 4100, Load32(channel + 4100) + size);
        // There was an answer before, so there is something to compare with
        if (const uint32_t lastAnswer = Load32(channel + 2752); lastAnswer != kNone)
        {
            const uint32_t now = Now(ctx, base);
            // A new time counts only a little (a part of 2 to the power of the shift), so that one slow packet doesn't change much
            const auto Learn = [](uint32_t usual, uint32_t latest, uint32_t shift) -> uint32_t
            {
                return usual + uint32_t(int32_t(latest - usual) >> std::min(shift & 63, 31u));
            };
            const uint32_t shift = Load32(Load32(packets + 16) + 464), meanBefore = Load32(channel + 2756);
            const uint32_t mean = Learn(meanBefore, roundTrip, shift);
            Store32(channel + 2756, mean);
            const uint32_t difference = int32_t(roundTrip - meanBefore) < 0 ? meanBefore - roundTrip : roundTrip - meanBefore;
            const uint32_t spread = Learn(Load32(channel + 2760), difference, Load32(kChannelSpreadShift));
            Store32(channel + 2760, spread);
            // The usual time between two answers, learned in the same way
            const uint32_t between = Learn(Load32(channel + 2768), now - lastAnswer, shift);
            Store32(channel + 2768, between);
            // How long to wait: the usual time, and some times its spread, but not less than a limit
            const auto AtLeast = [](uint32_t number, uint32_t least) { return int32_t(number) <= int32_t(least) ? least : number; };
            const uint32_t times = Load32(isMeasured ? kChannelSpreadTimes : kChannelSpreadTimesOther);
            const uint32_t spreadLeast = Load32(isMeasured ? kChannelSpreadLeast : kChannelSpreadLeastOther);
            const uint32_t waitLeast = Load32(isMeasured ? kChannelWaitLeast : kChannelWaitLeastOther);
            const uint32_t patience = AtLeast(mean + AtLeast(spread * times, spreadLeast), waitLeast);
            // From then on a packet without an answer counts as lost
            Store32(channel + 2772, between + patience);
            Store32(channel + 2416, between + patience);
            if (isMeasured)
            {
                // For the statistics: the highest and the lowest values
                const auto KeepHigher = [&](uint32_t at, uint32_t number)
                {
                    if (int32_t(number) > int32_t(Load32(channel + at)))
                        Store32(channel + at, number);
                };
                KeepHigher(4140, mean);
                KeepHigher(4144, spread);
                if (int32_t(mean) < int32_t(Load32(channel + 4104)))
                    Store32(channel + 4104, mean);
                KeepHigher(4108, mean);
            }
            else
                Store32(channel + 2764, spread);
        }
        answer = Now(ctx, base);
        Store32(channel + 2752, answer);
    }
    // Lost
    if (fate == 3)
    {
        Store32(channel + 4136, Load32(channel + 4136) + 1);
        return Call(ctx, base, time_window_add, channel + 3488, 1u);
    }
    if (fate == 1 || fate == 2)
    {
        Store32(channel + 4132, Load32(channel + 4132) + 1);
        return Call(ctx, base, time_window_add, channel + 3488, 0u);
    }
    return answer;
})

// Tries to divide the players who were found into teams, as the kind of match wants it. Groups of friends stay together. Some groups can
// be left out, to see whether it works without them.
//   In:  r3 state: the state of the lobby {.., +12 its task {.., +88 the session}}
//        r4 mayStore: 1 if the players get their teams, 0 to test only
//        r5 leftOut: the groups to leave out, one bit each
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(823DE8A0, matchmaking_make_teams, {
    const uint32_t state = ctx.r3.u32, mayStore = ctx.r4.u32, leftOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1360);
    enum TeamKind : uint32_t { kSocial = 0, kRanked = 1, kSocialTeams = 2, kRankedTeams = 3 };
    constexpr uint32_t kMostPlayers = 16;
    const uint32_t session = Load32(Load32(state + 12) + 88), members = session + 32;
    // The playlist, and the description of all who are there: {.., +8 one bit for each player, +12 how large the party of each is and which one, ..,
    // +200
    // their skill, .., +460 how many parties}
    const uint32_t playlist = (Load32(session + 420784) & 1) != 0 ? session + 420788 : 0;
    const uint32_t teams = frame.Address(32), list = frame.Address(96), group = frame.Address(288);
    const uint32_t match = Call(ctx, base, hopper_find_by_number, uint32_t(Load16(playlist)));
    Call(ctx, base, matchmaking_describe_group, session, group);
    const auto IsThere = [&](uint32_t player) { return (ShiftBit(player) & Load32(group + 8)) != 0; };
    // Nobody has a team yet
    FillWords(teams, kNone, kMostPlayers);
    const uint32_t teamKind = Load32(match + 60);
    uint32_t answer = 1, playerCount = 0;
    if (teamKind == kSocialTeams || teamKind == kRankedTeams)
    {
        // With teams: a list of 12 bytes for each player {party, how large it is, skill}, without those who are left out
        Call(ctx, base, memory_fill, list, 0u, 192u);
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            const uint32_t party = Load32(group + 16 + i * 8), entry = list + playerCount * 12;
            if (!IsThere(i) || (ShiftBit(party) & leftOut) != 0)
                continue;
            Store32(entry, party);
            Store32(entry + 4, Load32(group + 12 + i * 8));
            Store32(entry + 8, Load32(group + 200 + i * 16));
            ++playerCount;
        }
        if (playerCount == 0)
            return 0;
        // What the kind of match wants: how many teams, how large, how different they may be (in social matches only yes, 15 players, or no)
        const bool isRanked = teamKind == kRankedTeams;
        const uint32_t mostApart = isRanked ? Load32(match + 588) : Load8(match + 588) != 0 ? 15 : 0;
        // Social matches don't keep the parties together. If only one party is there, it is split by chance
        const bool isOneParty = !isRanked && Load32(group + 460) == 1;
        Store32(frame.Address(4), playerCount);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(28), teams);
        Store32(frame.Address(12), list);
        answer = Call(ctx, base, teams_make, Load32(match + 576), Load32(match + 580), Load32(match + 584), mostApart, isRanked ? 1u : 0u,
            isOneParty ? 1u : 0u, 1u, 1u);
    }
    else
    {
        // Without teams everybody plays alone: each player is a team
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            if (!IsThere(i))
                continue;
            Store32(teams + playerCount * 4, playerCount);
            ++playerCount;
        }
    }
    if (!True(answer) || !True(mayStore))
        return answer;
    // It works: write the team to each player, and count the change so that the others hear of it
    uint32_t team = teams;
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        if ((ShiftBit(i) & Load32(members + 4524)) == 0)
            continue;
        Store32(members + 4792 + i * 312, Load32(team));
        team += 4;
    }
    Store32(session + 40, Load32(session + 40) + 1);
    Store32(session + 19096, Load32(session + 19096) + 1);
    return answer;
})

// The console that leads a lobby tells the others which kind of match is chosen, with all that their screens show of it, and which kinds
// there are to choose from. It is only sent when something has changed.
//   In:  r3 lobby: the lobby {.., +12 its task {.., +80 the session}}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DFA48, lobby_share_match_lists, {
    const uint32_t lobby = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1936);
    constexpr uint32_t kScale = 0x82058624, kListCount = 0x8318D940, kGroupCount = 0x8318D944, kGroups = 0x8318D948, kFirstNumber = 0x8318DA0C;
    constexpr uint32_t kNoMatch = 0xFFFF, kGroupBytes = 36, kMostGroups = 4, kMatchBytes = 608, kMostMatches = 32, kNameBytes = 32;
    enum : uint32_t { kListsWait = 1, kListsAreThere = 2 };
    enum TeamKind : uint32_t { kSocial = 0, kRanked = 1, kSocialTeams = 2, kRankedTeams = 3 };
    const uint32_t session = Load32(Load32(lobby + 12) + 80), members = session + 32;
    // What the others were told, and what the players wish. The lowest bit in front of a value says whether there is one
    const auto HasValue = [&](uint32_t setting) { return (Load32(session + setting) & 1) != 0; };
    const auto NumberOf = [](uint32_t match) { return match != 0 ? uint32_t(Load16(match + 52)) : kNoMatch; };
    const uint32_t toldMatch = HasValue(420784) ? session + 420788 : 0, toldList = HasValue(416384) ? session + 416388 : 0;
    uint32_t wanted = HasValue(420736) ? uint32_t(Load16(session + 420740)) : kNoMatch, match = Load32(kOnlineSettings);
    const uint32_t chosen = NumberOf(match), listState = Call(ctx, base, match_lists_get_state);
    uint32_t answer = listState;
    // A new wish is followed when the lists are there, and then taken away
    if (listState == kListsAreThere && (chosen == kNoMatch || (wanted != kNoMatch && wanted != chosen)))
    {
        Store16(frame.Address(0), kNone);
        Call(ctx, base, short_choice_set, session + 420696, frame.Address(0));
        answer = Call(ctx, base, matches_choose_list, wanted, 1u, members);
        match = Load32(kOnlineSettings);
        wanted = NumberOf(match);
    }
    // The others don't know the choice yet: put together what they show of it
    if (toldMatch == 0 || Load16(toldMatch) != wanted)
    {
        // {number of the playlist, +2, +3 ranked, +4, +5, +6 has teams, .., +32 when it was chosen, ..}. If nothing is chosen, it stays empty
        const uint32_t told = frame.Address(16);
        SetToZero(told, 76);
        Store32(told + 32, Call(ctx, base, time_get_seconds, 0u));
        if (match == 0)
        {
            Store16(told, kNoMatch);
            Store32(told + 36, 1);
        }
        else
        {
            // How many players, ranked or not, with teams or not, how long to wait, how it is weighed
            const uint32_t teamKind = Load32(match + 60);
            const double scale = Real(kScale);
            Store16(told, Load16(match + 52));
            Store8(told + 2, Load32(match + 68));
            Store8(told + 3, teamKind == kRanked || teamKind == kRankedTeams ? 1 : 0);
            Store8(told + 4, Load8(match + 142));
            Store8(told + 5, Load32(match + 176) != 0 ? 1 : 0);
            Store8(told + 6, teamKind == kSocialTeams || teamKind == kRankedTeams ? 1 : 0);
            Store32(told + 8, Load32(match + 496));
            StoreFloat(told + 12, Single(Real(match + 484) * scale));
            StoreFloat(told + 16, Single(Real(match + 488) * scale));
            Store32(told + 20, Load32(match + 224));
            Store32(told + 24, Load32(match + 228));
            Store8(told + 28, Load8(match + 144));
            Store32(told + 36, Load32(match + 120));
            Store32(told + 40, Load32(match + 172) + 1);
            Copy(told + 44, match + 180, 16);
            Copy(told + 60, match + 560, 12);
            Store8(told + 72, Load8(match + 572));
        }
        answer = Call(ctx, base, shared_playlist_set_all, session + 420744, told);
    }
    // The lists only count when every player has got what they need
    uint32_t stateToTell = listState;
    if (listState == kListsAreThere)
    {
        answer = Call(ctx, base, bit_vector16_first_set_4524, members);
        while (answer != kNone && Load8(members + answer * 312 + 4800) != 0)
            answer = Call(ctx, base, bit_vector16_next_set_4524, members, answer);
        if (answer != kNone)
            stateToTell = kListsWait;
    }
    // Do the others know the lists, and has nobody come or left?
    if (toldList != 0 && Load32(toldList) == stateToTell && Load32(toldList + 4) == Load32(session + 40))
        return answer;

    // {the state, +4 the count of changes, +8 which groups are possible, +12 how many groups, +16 the groups, +160 how many matches, +164 those}
    const uint32_t lists = frame.Address(96);
    Call(ctx, base, memory_fill, lists, 0u, 1700u);
    Store32(lists, stateToTell);
    Store32(lists + 4, Load32(session + 40));
    if (stateToTell == kListsAreThere)
    {
        // The length of a name, with its end
        const auto SizeOf = [](uint32_t name)
        {
            uint32_t size = 1;
            while (Load8(name + size - 1) != 0)
                ++size;
            return size;
        };
        for (uint32_t i = 0; i < kMostGroups && int32_t(i) < int32_t(Load32(kGroupCount)); ++i)
        {
            const uint32_t group = kGroups + i * kGroupBytes, to = lists + 16 + i * kGroupBytes, size = SizeOf(group + 4);
            Store16(to, Load16(group));
            Store32(frame.Address(92), kNameBytes);
            Store32(frame.Address(0), size);
            Call(ctx, base, memory_copy, to + 4, group + 4, size < kNameBytes ? size : kNameBytes);
            Store16(to + 2, Load16(group + 2));
            Store32(lists + 12, Load32(lists + 12) + 1);
        }
        for (uint32_t i = 0; i < kMostMatches && int32_t(i) < int32_t(Load32(kListCount)); ++i)
        {
            const uint32_t number = Load16(kFirstNumber + i * kMatchBytes), to = lists + 164 + i * 48;
            if (number == kNoMatch)
                break;
            const uint32_t listed = Call(ctx, base, hopper_find_by_number, number), group = Load32(listed + 56);
            Store16(to, number);
            Store16(to + 2, group);
            Store8(to + 4, Load8(listed + 72));
            Store32(to + 8, Load32(listed + 64));
            // Can this lobby choose it, and can it begin?
            Store8(to + 12, Call(ctx, base, playlist_is_shown, number, members));
            Store8(to + 13, Call(ctx, base, match_get_reason_not_to_start, number, 1u, 1u, members, 0u) == 0 ? 1 : 0);
            const uint32_t teamKind = Load32(listed + 60);
            Store8(to + 14, teamKind == kRanked || teamKind == kRankedTeams ? 1 : 0);
            Store8(to + 15, int32_t(Load32(listed + 228)) > 0 ? 1 : 0);  // has it levels?
            const uint32_t size = SizeOf(listed);
            Call(ctx, base, memory_copy, to + 16, listed, size < kNameBytes ? size : kNameBytes);
            // A group counts as possible when one of its matches is
            if (Load8(to + 12) != 0)
                Store32(lists + 8, ShiftBit(group) | Load32(lists + 8));
            Store32(lists + 160, Load32(lists + 160) + 1);
        }
    }
    return Call(ctx, base, shared_playlists_set_all, session + 416344, lists);
})

// Begins the state in which a match of the party runs: leaves the session that was used for a match with strangers, sets who may join,
// and lets the waiting messages go.
//   In:  r3 the state
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E1C30, life_cycle_in_match_enter, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kThisScreen = 1, kEditor = 3;
    Call(ctx, base, life_cycle_leave_match_session, state);
    // Nothing is loaded and nothing has ended yet
    Store64(state + 56, ~uint64_t(0));
    Store8(state + 40, 1);
    Store8(state + 41, 0);
    Store32(state + 44, 0);
    Store32(state + 48, kNone);
    // The party's session, if there is one
    if (const uint32_t party = Load32(kPartySession); Load8(kLifeCycle) != 0 && Load32(party + 424440) != 0)
    {
        Store8(party + 426753, 0);
        // In the level editor there may be fewer players than in a match
        if ((Load32(party + 20476) & 1) != 0 && Load32(party + 20480) == kEditor)
            Call(ctx, base, session_set_who_may_join, party, kNone, kNone, kNone, Load32(kMostPlayersForEditor));
    }
    uint32_t last = Call(ctx, base, session_choose_who_may_join, 0u);
    // The messages for this screen can go now
    if (Load32(kMessagesAreKept) != kThisScreen)
        last = Call(ctx, base, session_send_kept_messages);
    Store32(kMessagesAreKept, kThisScreen);
    return last;
})

// Starts the match that the session has agreed on: puts the options of the game together from what all consoles were told (the map, the
// rules, how the map was changed, the film, the players), tests them, and asks for the game.
//   In:  r3 the session
//        r4 playlist: what is known about the kind of match, 92 bytes, or 0
//   Out: r3 = 1 if the options are good and the game is asked for
// (name unconfirmed)
H3_REPLACE_INT(823E1ED8, match_start_from_session, {
    constexpr uint32_t kFilmMatchNumber = 0x8294E69C, kFilmRandomSeed = 0x8294E6A4;
    enum Mode : uint32_t { kCampaign = 0, kFilm = 4 };
    const uint32_t session = ctx.r3.u32, playlist = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 65520);
    Store32(home + 28, playlist);
    const uint32_t openness = Load32(session + 24);  // (read first: what follows can change the session)
    // The options of the game are put together here
    const uint32_t options = frame.Address(1856), hardwareNumber = frame.Address(28), picture = frame.Address(48);
    Call(ctx, base, game_description_clear, options);
    // The settings of a session: a word whose lowest bit says whether there is a value, and then the value
    const auto ValueOf = [&](uint32_t setting, uint32_t value) { return (Load32(session + setting) & 1) != 0 ? session + value : 0; };
    const uint32_t mode = ValueOf(20476, 20480), map = ValueOf(20528, 20532);
    if (mode == 0 || map == 0)
        return 0;
    // (read again behind calls that could change it)
    uint32_t kind = Load32(mode);

    // A game (no film): its number, the random numbers, who keeps the consoles in step, and the players
    const uint32_t gameId = ValueOf(30832, 30840), randomSeed = ValueOf(30896, 30900), syncKind = ValueOf(31052, 31056);
    const uint32_t playerFacts = ValueOf(21088, 21100), players = playerFacts + 108;
    if (kind != kFilm)
    {
        if (gameId == 0 || randomSeed == 0 || syncKind == 0 || Load32(syncKind) >= 3)
            return 0;
        if (playerFacts == 0 || Load8(session + 21096) == 0 || Load32(playerFacts) == 0)
            return 0;
        // At least one place must be taken
        bool hasPlayers = false;
        for (uint32_t i = 0; i < 16; ++i)
            hasPlayers = hasPlayers || Load8(players + i * 296) != 0;
        if (!hasPlayers)
            return 0;
    }
    // The campaign needs more: which part, the difficulty, the skulls, where to begin
    const uint32_t campaignPart = ValueOf(30948, 30952), campaignStart = ValueOf(31000, 31004), difficulty = ValueOf(31104, 31108);
    const uint32_t skulls = ValueOf(31260, 31264), insertion = ValueOf(31308, 31312), campaignA = ValueOf(31156, 31160), campaignB = ValueOf(31208,
        31212);
    if (kind == kCampaign)
    {
        if (campaignPart == 0 || campaignStart == 0 || Load32(campaignStart) == kNone || difficulty == 0 || campaignA == 0 || campaignB == 0
            || skulls == 0 || insertion == 0)
            return 0;
    }
    // The rules and the changed map, if there are any
    const uint32_t rules = Load8(session + 31508) != 0 ? ValueOf(31504, 31512) : 0, mapVariant = Load8(session + 45184) != 0
        ? ValueOf(45176, 45192) : 0;
    // The map must be there and loadable
    if (Load32(map + 4) == kNone || Load8(map + 8) == 0)
        return 0;

    // Is this console the one that leads?
    const uint32_t ownPlace = Load32(session + 19092), leaderPlace = Load32(session + 48);
    const bool isLeader = Load32(session + 40) != kNone && leaderPlace != kNone && leaderPlace == ownPlace;
    CopyBytes(hardwareNumber, session + 32 + ownPlace * 280 + 50, 6);
    // Four players at most in a campaign, and no match without rules
    if (kind == kCampaign ? int32_t(Load32(session + 4552)) > 4 : kind != kFilm && rules == 0)
        return 0;
    const uint32_t consoleBits = Load32(session + 64);
    // A match from a list: its numbers must make sense
    if (const uint32_t list = Load32(home + 28); list != 0)
    {
        if (int32_t(Load32(list + 84)) < 0 || int32_t(Load32(list + 88)) < 0 || Load8(list + 2) >= 32)
            return 0;
    }
    // Who may join while it runs
    if (kind == kCampaign)
        Call(ctx, base, session_choose_who_may_join, 1u);

    kind = Load32(mode);
    if (kind == kFilm)
    {
        const uint32_t film = ValueOf(217664, 217668);
        if (film == 0)
            return 0;
        // The leader opens the file
        if (isLeader)
        {
            if (!True(Call(ctx, base, film_file_open, Load32(film + 528), film + 16)))
                return 0;
            Call(ctx, base, session_choose_who_may_join, 2u);
        }
        // Its options are those with which the match was played. For the leader they must fit the file that was opened
        enum : uint32_t { kAlone = 1, kLeads = 2, kFollows = 3 };
        const uint32_t filmFacts = ValueOf(218784, 218792);
        if (filmFacts == 0)
            return 0;
        Call(ctx, base, memory_copy, options, filmFacts + 8, 0xF810u);
        Store16(options + 304, !isLeader ? kFollows : consoleBits != 1 ? kLeads : kAlone);
        Store8(options + 306, 0);
        Store32(options + 312, Load32(filmFacts));
        Store32(options + 308, Load32(filmFacts + 4));
        if (isLeader)
        {
            if (Load32(kFilmFile) != 0 || !True(Call(ctx, base, game_options_match, options, kFilmOptions)))
                return 0;
            if (Load64(options + 8) != Load64(kFilmMatchNumber) || Load32(options + 16) != Load32(kFilmRandomSeed))
                return 0;
        }
    }
    else
    {
        // Which console computes the game, and whether this is the one
        const uint32_t sync = Load32(syncKind), leads = isLeader ? 1 : 0;
        const uint32_t simulationKind = sync == 0 ? simulation::kLocal : (sync == 1 ? simulation::kSynchronousClient : simulation::kClient) + leads;
        // New options: the map first
        Call(ctx, base, game_options_new, options);
        Store32(options + 28, Load32(map));
        Store32(options + 32, Load32(map + 4));
        Call(ctx, base, csstrncpy, options + 36, map + 8, 260u);
        Store8(options + 295, 0);
        Store8(options + 4, simulationKind);
        // How the consoles find each other: 1 on this one, 2 in the local network, 3 online
        if (openness <= 2)
            Store8(options + 5, openness + 1);
        Store64(options + 8, Load64(gameId));
        Store32(options + 16, Load32(randomSeed));
        if (Load32(mode) == kCampaign)
        {
            const uint32_t skullsNow = Load16(skulls);
            Store8(options + 323, 0);
            Store16(options + 316, Load32(difficulty));
            Store16(options + 320, skullsNow);
            Store32(options + 20, Load32(campaignPart));
            Store32(options + 24, Load32(campaignStart));
            Store32(options + 324, Load32(campaignA));
            Store32(options + 328, Load32(campaignB));
            Store32(options, 1);
            Store16(options + 318, Load16(insertion));
            Call(ctx, base, memory_copy, options + 332, map + 136, 120u);
            Store8(options + 322, skullsNow != 0 ? 1 : 0);
            // The place to begin decides which part of the map is loaded
            const uint32_t hasPicture = Call(ctx, base, level_picture_get, Load32(options + 32), picture);
            const int32_t place = Short(options + 318);
            if (True(hasPicture) && place >= 0 && place < Short(picture + 2))
                Store16(options + 296, Load8(picture + 1288 + uint32_t(place)));
        }
        else
        {
            // A match: the rules, and the changed map if it is good
            Store32(options, 2);
            if (rules != 0)
                Call(ctx, base, game_rules_copy, options + 552, rules);
            if (mapVariant != 0)
            {
                Call(ctx, base, memory_copy, options + 1168, mapVariant, 0xE090u);
                if (!True(Call(ctx, base, map_variant_is_valid, options + 1168)))
                    Call(ctx, base, map_variant_begin, options + 1168, Load32(options + 1424));
            }
            const uint32_t list = Load32(home + 28);
            Store8(options + 452, list != 0 ? 1 : 0);
            if (list != 0)
                Call(ctx, base, memory_copy, options + 460, list, 92u);
            else
                Store16(options + 460, kNone);
        }
        Store8(options + 306, Call(ctx, base, game_options_allow_scoring, options));
        // The players, and by which console they are known
        Call(ctx, base, memory_copy, options + 58656, playerFacts, 108u);
        Call(ctx, base, memory_copy, options + 58768, players, 4736u);
        Store8(options + 58756, 1);
        CopyBytes(options + 58757, hardwareNumber, 6);
    }
    // One last test, and off it goes
    if (!True(Call(ctx, base, game_options_are_valid, options)))
        return 0;
    Call(ctx, base, game_options_make_map_valid, options);
    Call(ctx, base, main_request_next_game, options);
    return 1;
})

// Begins the state in which the group prepares its search for a match ("matchmaking-start"). The old match session is left, the settings of the
// group are cleared for it, and the players are warned if the network can't be reached well.
//   In:  r3 state: the state {.., +40 one bit for each step, +44 the role, +48 it has searched before, +52 how many games it has tried, +56 which
//        round, +60 since when something speaks against it, +64 when the warning was shown last}
//        r4 before: the state from which it comes
//        r6 reason: {it has searched before, how many games it has tried, which round}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E3F58, life_cycle_preparing_begin, {
    const uint32_t state = ctx.r3.u32, before = ctx.r4.u32, reason = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kOwnAddress = 0x83093274, kAddressBytes = 32;
    const uint32_t task = Load32(state + 12), party = Load32(task + 80);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 40, 0);
    Store32(state + 60, 0);
    Copy(state + 48, reason, 12);
    Store32(state + 44, 0);
    // The party stays: forget how the last match was started
    if (True(Call(ctx, base, session_is_host, party)))
    {
        // It comes from another state of the search (8 to 14)
        if (Load32(state + 48) == 0 && Load32(before + 8) - 8 <= 6)
            Call(ctx, base, shared_match_start_set_all, party + 0x677C8, 2u);
        if ((Load32(party + 421028) & 1) == 0)
        {
            Store32(frame.Address(0), 0);
            Call(ctx, base, session_part_set_number, party + 0x66C7C, frame.Address(0));
        }
        // These settings must be told again
        Call(ctx, base, party_note_changed_settings, party + 0x4F08, h3::native::Whole{0x1800000000ull});
    }
    // Leave the sessions of the match before
    const uint32_t matchSession = Load32(task + 88);
    Store32(matchSession + 426768, 1);
    Call(ctx, base, session_leave, matchSession, 0u);
    const uint32_t otherSession = Load32(task + 84);
    if (Load32(otherSession + 424440) != 0)
    {
        Store32(otherSession + 426768, 1);
        Call(ctx, base, session_close, otherSession);
    }
    Call(ctx, base, gathering_state_clear, task + 128);
    // The address by which the service knows this console, if it is there
    const uint32_t address = frame.Address(16);
    if ((Load8(kMeasuringBits) & 2) != 0)
    {
        Copy(address, kOwnAddress, kAddressBytes);
        Store8(task + 39112, 1);
        Copy(task + 39116, address, kAddressBytes);
    }
    // How well other consoles can reach this one
    const uint32_t natType = Call(ctx, base, network_get_nat_type);
    Store8(task + 39148, 1);
    Store32(task + 39152, natType);
    Store32(kReportMatchmakingBits, 0);
    // The looks of the players are sent again, without what only counted in the lobby
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        for (const uint32_t wish : {kUserVote + user * 28, kUserWantsParty + user * 28})
        {
            const uint32_t wasSet = Load8(wish);
            Store8(wish, 0);
            if (wasSet != 0)
                Call(ctx, base, user_send_looks, user);
        }
        Call(ctx, base, user_send_looks, user);
    }
    // The same for the notes about each user
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        const uint32_t notes = kUserFilesUsers + user * 4056;
        if ((Load8(notes) & 1) != 0)
        {
            Store32(kUserFilesUserRisk + user * 4056, kNone);
            Call(ctx, base, user_send_looks, user);
        }
        const uint32_t bits = Load8(notes);
        if ((bits & 1) != 0)
        {
            Store8(notes, bits & 0xFD);
            Call(ctx, base, user_send_looks, user);
        }
    }
    // If the connection isn't open to all it is hard to find others: warn the players, once, and again after some time
    const uint32_t lastWarning = Load32(state + 64);
    if (lastWarning == kNone || int32_t(Now(ctx, base) - lastWarning) >= int32_t(Load32(kConnectionWarningSeconds) * 1000))
    {
        const uint32_t connection = Call(ctx, base, network_get_connection, address, frame.Address(0), frame.Address(8), frame.Address(4));
        if (True(connection) && Load32(frame.Address(0)) != 1)
        {
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kToastMatchmakingBadNat, 0u, 0u, 255u, 0u, 0u);
            Store32(state + 64, Now(ctx, base));
        }
    }
    uint32_t answer = Call(ctx, base, session_choose_who_may_join, 3u);
    if (Load32(kMessagesAreKept) != 4)
        answer = Call(ctx, base, session_send_kept_messages);
    Store32(kMessagesAreKept, 4);
    return answer;
})

// One step of the search for a match: begins the search, goes on with it when the party has changed, and when a game was found tries to
// join it. A game that can't be joined is noted as bad, and the search goes on.
//   In:  r3 state: the state {.., +12 its task, .., +40 bits: 1 it searches, 2 it joins, .., +48 the search}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E4EA0, matchmaking_search_step, {
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1312);
    constexpr uint32_t kWishNumber = 0x8280A750, kWishWord = 0x8280A758, kWishSession = 0x8280A75C, kWishKey = 0x8280A764, kWishAddress = 0x8280A774,
        kWishMark = 0x8280A7A0, kWishKind = 0x8280A7AC, kWishGroup = 0x8280A7B0;
    constexpr uint32_t kRoundBytes = 824;
    enum StateBit : uint32_t { kSearches = 1, kJoins = 2 };
    enum JoinResult : uint32_t { kHasJoined = 0, kGoesOn = 1 };  // others: why it failed
    enum SearchBit : uint32_t { kAwaitsResults = 4, kTestsConnections = 16 };
    const uint32_t task = Load32(state + 12), party = Load32(task + 80), search = state + 48;
    const uint32_t wish = frame.Address(0), partyFacts = frame.Address(240);
    const auto Round = [&] { return search + Load32(search + 4) * kRoundBytes; };
    if ((Load8(state + 40) & kSearches) == 0)
    {
        // Not begun yet: with the wish of the party
        Call(ctx, base, matchmaking_describe_group, party, partyFacts);
        FillWords(wish, 0, 4);
        Store32(wish, Load32((Load32(party + 421028) & 1) != 0 ? party + 421032 : 0));
        Call(ctx, base, game_search_begin, search, wish, partyFacts, task + 128);
        Store8(state + 40, Load8(state + 40) | kSearches);
    }
    // If somebody came or left, it goes on with the new party
    Call(ctx, base, matchmaking_describe_group, party, partyFacts);
    if (CompareBytes(state + 13280, partyFacts, 196) != 0)
        Call(ctx, base, game_search_go_on, search, partyFacts);
    Call(ctx, base, game_search_update, search);

    // How long does it take already?
    const uint32_t begunAt = Call(ctx, base, game_search_get_start_time, search);
    uint32_t last = Now(ctx, base);
    const uint32_t searchedFor = last - begunAt;
    const bool isTimeOver = int32_t(searchedFor) >= int32_t(Load32(kSearchLeastTime));
    // Only a few games were found up to now: wait a little for more
    bool mayChoose = true;
    if (int32_t(Load32(search + 4)) >= 0 && (int32_t(Load32(Round() + 76)) > 0 || int32_t(Load32(Round() + 80)) > 0)
        && int32_t(Load32(Round() + 84)) < int32_t(Load32(kSearchEnoughGames)))
    {
        last = Now(ctx, base);
        mayChoose = int32_t(last - searchedFor) >= int32_t(Load32(kSearchQuietTime));
    }
    // The time is over: no new questions
    if (isTimeOver && (Load8(state + 40) & kJoins) == 0)
    {
        Store8(search, Load8(search) & ~uint32_t(kAwaitsResults | kTestsConnections));
        last = Call(ctx, base, found_games_stop_queries);
    }

    if ((Load8(state + 40) & kJoins) == 0)
    {
        // There is time, and there may be a choice: take the best game
        const uint32_t game = state + 13496, group = frame.Address(16);
        if (isTimeOver || !mayChoose)
            return last;
        const uint32_t isHosted = Call(ctx, base, session_is_hosted_here);
        if (True(isHosted))
            return isHosted;
        const uint32_t isFound = Call(ctx, base, game_search_get_found_game, search, game);
        if (!True(isFound))
            return isFound;
        // The party must be described to the console that leads the game
        Call(ctx, base, memory_fill, group, 0u, 216u);
        if (!True(Call(ctx, base, matchmaking_describe_party_for_search, state, group)))
        {
            Store32(Round() + 160, Load32(Round() + 160) + 1);
            return Call(ctx, base, found_games_mark_bad, game + 16, 10u);
        }
        // Note the wish to join: which session, where, and who comes; the sessions' own update does the rest
        Store32(group + 4, Load32(game + 88));
        Store32(kJoinProgress, kGoesOn);
        Store32(kJoinOrderReason, 2);
        Store64(kWishSession, Load64(game + 16));
        Call(ctx, base, memory_copy, kWishKey, game + 60, 16u);
        Call(ctx, base, memory_copy, kWishAddress, game + 24, 36u);
        Call(ctx, base, random_number_make_not_zero);
        Store64(kWishNumber, ctx.r3.u64);
        Store32(kWishWord, 0);
        Store8(kWishMark, 1);
        Store32(kWishKind, 2);
        last = Call(ctx, base, memory_copy, kWishGroup, group, 216u);
        Store8(kJoinMayBegin, 1);
        Store8(kJoinMustEnd, 0);
        Store8(kJoinMustGoToThird, 0);
        Store8(state + 40, Load8(state + 40) | kJoins);
        return last;
    }
    // It was joining a game: how did it end?
    const uint32_t joinResult = Load32(kJoinProgress);
    if (joinResult == kGoesOn)
        return last;
    if (joinResult == kHasJoined)
    {
        // Tell the party which session it is
        Store32(task + 260, Load32(state + 13584));
        last = Call(ctx, base, session_parameter_set_number, party + 20232, 9u);
    }
    else
    {
        // Count it under its reason, and don't try this game again
        const uint32_t counter = Round() + 152 + joinResult * 4;
        Store32(counter, Load32(counter) + 1);
        last = Call(ctx, base, found_games_mark_bad, state + 13512, 10u);
    }
    Store8(state + 40, Load8(state + 40) & ~uint32_t(kJoins));
    Store32(kJoinProgress, 0);
    return last;
})

// Begins the state in which the match session gathers its players: takes the time, clears what was counted, and lets only the consoles
// of the match in.
//   In:  r3 state: the state {.., +44 since when, +48 .., +52 to +247 the party as it was described, +248 since when it waits, ..}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(823E6B38, life_cycle_choosing_enter, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kThisScreen = 3;
    const uint32_t session = Load32(Load32(state + 12) + 88);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store8(state + 40, 0);
    // From now on it waits
    Store32(state + 44, Now(ctx, base));
    Store32(state + 248, Now(ctx, base));
    Store32(state + 252, 0);
    Store32(state + 48, 0);
    // Nothing is known yet about the group that is put together
    Call(ctx, base, memory_fill, state + 52, 0u, 196u);
    SetToZero(state + 256, 36);
    // Setting 37 must be told again
    if (True(Call(ctx, base, session_is_host, session)))
        Call(ctx, base, party_note_changed_settings, session + 0x4F08, h3::native::Whole{uint64_t(1) << 37});
    Store8(session + 426752, 1);
    // The messages for this screen can go now
    if (const uint32_t screen = Load32(kMessagesAreKept); screen != kThisScreen && screen != 2)
        Call(ctx, base, session_send_kept_messages);
    Store32(kMessagesAreKept, kThisScreen);
    return Call(ctx, base, session_choose_who_may_join, 3u);
})

// One tick of the state in which a match with strangers runs. First the match is started from what the session has agreed on; later it
// is watched, until it is over. If it can't start, or is over, this console goes its own way and the next state is asked for.
//   In:  r3 state: the state {.., +12 its task, .., +40 1 = it must still start, .., +48 what was loaded}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823EA680, life_cycle_in_online_match_update, {
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kMustStart = 1, kMatchIsOver = 4, kAfterMatch = 16;
    constexpr uint64_t kNotLoadedYet = ~uint64_t(0), kNeededSettings = 0x570182740;  // one bit for each of the settings that must be there
    const uint32_t task = Load32(state + 12), session = Load32(task + 88), sessionMode = session + 20232;
    uint32_t answer = state;
    bool mustEnd = false;
    if ((Load8(state + 40) & kMustStart) != 0)
    {
        if (Load8(kStaysInMatch) != 0)
            return state;
        answer = Call(ctx, base, session_parameters_ready, sessionMode, h3::native::Whole{kNeededSettings});
        if (True(answer))
        {
            // Put together which kind of match it is: {its number, +2, +3, +4, +6 its name, .., +72 how it is weighed for the ranks}
            const uint32_t match = frame.Address(0);
            const uint32_t playlist = (Load32(session + 420784) & 1) != 0 ? session + 420788 : 0;
            const uint32_t lists = (Load32(session + 416384) & 1) != 0 ? session + 416388 : 0;
            SetToZero(match, 92);
            Store16(match, Load16(playlist));
            Store8(match + 2, Load8(playlist + 2));
            Store8(match + 3, Load8(playlist + 3));
            Store8(match + 4, Load8(playlist + 6));
            // Its name stands in the list of all kinds
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 160)); ++i)
            {
                const uint32_t listed = lists + 164 + i * 48;
                if (Load16(listed) != Load16(playlist))
                    continue;
                Call(ctx, base, utf8_string_to_wide, listed + 16, match + 6, 32u);
                break;
            }
            Store32(match + 72, Load32(playlist + 8));
            StoreFloat(match + 76, Real(playlist + 12));
            StoreFloat(match + 80, Real(playlist + 16));
            Store32(match + 84, Load32(playlist + 20));
            Store32(match + 88, Load32(playlist + 24));
            answer = Call(ctx, base, match_start_from_session, session, match);
            if (True(answer))
                Store8(state + 40, Load8(state + 40) & ~kMustStart);
            else
                mustEnd = true;
        }
        else
        {
            answer = Call(ctx, base, session_is_host, session);
            mustEnd = True(answer);
        }
    }
    else if (Load64(state + 48) == kNotLoadedYet)
    {
        // It has started: note what is loaded
        Call(ctx, base, match_test_loaded_level, session);
        const uint64_t loaded = ctx.r3.u64;
        Store64(state + 48, loaded);
        return uint32_t(loaded);
    }
    else
    {
        Call(ctx, base, online_presence_update_map);
        if (Load8(kSimulation) != 0 && Load8(kSimulationIsConnected) != 0)
        {
            // After the end the consoles wait for each other for a while
            answer = Call(ctx, base, match_wait_after_end, session, state + 56, state + 60);
            mustEnd = !True(answer);
        }
        else
        {
            // While it runs: has the game itself ended?
            answer = Call(ctx, base, game_in_progress);
            if (True(answer) && Load8(TlsSlot(ctx, kGame) + 63528) != 0 && Load32(TlsSlot(ctx, kGame) + 63532) == 0)
            {
                answer = Call(ctx, base, session_is_host, session);
                if (True(answer))
                    answer = Call(ctx, base, session_parameter_set_number, sessionMode, kMatchIsOver);
            }
        }
    }
    if (!mustEnd)
        return answer;
    // It is over, or it couldn't start: leave the others, and ask for the state after a match
    Call(ctx, base, session_become_only_host, session, 1u);
    Call(ctx, base, session_parameter_set_number, sessionMode, kMatchIsOver);
    Store32(task + 104, 0);
    Store32(task + 100, kAfterMatch);
    Store8(task + 96, 1);
    FillWords(task + 108, 0, 4);
    return task + 108;
})

// Tells whether the state of an online match can stay. If another match than the noted one runs in the session, the state after a match
// comes next.
//   In:  r3 the state
//   Out: r3 = 1 to stay, 2 for another state, which stands in the task
// (name unconfirmed)
H3_REPLACE_INT(823EA990, life_cycle_in_online_match_get_next, {
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t task = Load32(state + 12);
    const uint32_t session = Load32(task + 88);
    // Something was loaded, and the session doesn't say that a match runs (3)
    if ((Load64(state + 48)) == ~uint64_t(0) || ((Load32(session + 20272) & 1) != 0 && Load32(session + 20280) == 3))
        return 1;
    Store32(task + 104, 0);
    Store8(task + 96, 1);
    Store32(task + 100, 16);
    Store32(task + 108, 0);
    Store32(task + 112, 0);
    Store32(task + 116, 0);
    Store32(task + 120, 0);
    const uint32_t factsSize = Load32(task + 104);
    // No facts go along
    if (int32_t(factsSize) > 0)
    {
        const uint32_t facts = task + 108;
        Call(ctx, base, memory_copy, facts, 0u, factsSize);
    }
    return 2;
})

// Begins the state in which a match with strangers runs: takes the time, and notes that the match must still start.
//   In:  r3 the state
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823EAA38, life_cycle_in_online_match_enter, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, life_cycle_leave_match_session, state);
    Store64(state + 48, ~uint64_t(0));
    // Since when
    const uint32_t now = Now(ctx, base);
    Store32(state + 44, now);
    Store8(state + 40, Load8(state + 40) | 1);
    Store32(state + 60, kNone);
    Store8(state + 56, 0);
    // The session of the match, if there is one
    const uint32_t session = OpenSession(kThirdSession);
    if (session != 0)
        Store8(session + 426753, 1);
    // Only the consoles of the match may join
    const uint32_t last = Call(ctx, base, session_choose_who_may_join, 3u);
    // The messages for this screen (4) can go now
    const uint32_t sent = Load32(kMessagesAreKept) != 4 ? Call(ctx, base, session_send_kept_messages) : last;
    Store32(kMessagesAreKept, 4);
    return sent;
})

// Writes the news about who is in a session into a message: which consoles and players came, left, or have changed, and what is new
// about each of them. Everything stands behind a bit that says whether it is there, so little is sent.
//   In:  r3 stream: the message
//        r5 update: {the session's number (8 bytes), its count of changes, +12 the count before, or -1 for everything, .., +20 how many
//          consoles, +22 how many players, +24 the consoles (312 bytes each), .., +5016 the players (320 bytes each)}
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(823F0EA8, network_message_membership_update_write, {
    const uint32_t stream = ctx.r3.u32, update = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kConsoleBytes = 312, kPlayerBytes = 320;
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteWord = [&](uint32_t at, uint32_t bits) { Write(Load32(at), bits); };
    const auto WriteRaw = [&](uint32_t at, uint32_t bits) { Call(ctx, base, bitstream_write_memory, stream, at, bits); };
    const auto WriteFlag = [&](uint32_t at)
    {
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(at)));
        return Load8(at) != 0;
    };
    const auto WriteText = [&](uint32_t text, uint32_t most)
    {
        // +48 of the stream counts how many bits this would take without shortening
        Store32(stream + 48, Load32(stream + 48) + (Load16(text) != 0 ? most : 1) * 16);
        for (uint32_t i = 0; i < most; ++i)
        {
            const uint32_t letter = Load16(text + i * 2);
            Write(letter, 16);
            if (letter == 0)
                break;
        }
    };

    WriteRaw(update, 64);
    WriteWord(update + 8, 32);
    // Without a count before, it is the whole list
    const bool isWholeList = Load32(update + 12) == kNone;
    Call(ctx, base, bitstream_write_bool, stream, isWholeList ? 1u : 0u);
    if (!isWholeList)
    {
        WriteWord(update + 12, 32);
        WriteWord(update + 16, 32);
    }
    Write(SignedShort(update + 20), 5);
    Write(SignedShort(update + 22), 5);
    for (uint32_t i = 0; int32_t(i) < Short(update + 20); ++i)
    {
        // A console: the place, and 1 if there is something to tell (0 = it left)
        const uint32_t console = update + 24 + i * kConsoleBytes;
        WriteWord(console, 4);
        WriteWord(console + 4, 1);
        if (Load32(console + 4) != 1)
            continue;
        WriteWord(console + 8, 4);
        if (WriteFlag(console + 12))
        {
            // New here: its address and two numbers
            WriteRaw(console + 13, 288);
            WriteRaw(console + 56, 64);
            WriteRaw(console + 64, 64);
            WriteWord(console + 72, 32);
            WriteWord(console + 76, 32);
        }
        if (!WriteFlag(console + 80))
            continue;
        if (WriteFlag(console + 88))
        {
            // Its name, and the name of its session
            WriteText(console + 90, 16);
            WriteText(console + 122, 32);
        }
        // Which maps it has
        WriteFlag(console + 186);
        Write(Load16(console + 188), 16);
        WriteWord(console + 192, 6);
        if (WriteFlag(console + 196))
            WriteWord(console + 200, 32);
        // How far it has loaded the map
        if (WriteFlag(console + 204))
        {
            WriteWord(console + 208, 3);
            WriteWord(console + 212, 7);
        }
        // A number of 8 bytes, or none
        if (WriteFlag(console + 216))
        {
            const bool hasNumber = Load64(console + 224) != ~uint64_t(0);
            Call(ctx, base, bitstream_write_bool, stream, hasNumber ? 1u : 0u);
            if (hasNumber)
                WriteRaw(console + 224, 64);
        }
        if (WriteFlag(console + 232))
            WriteWord(console + 236, 32);
        // What it can do as a host, and how its connection is: three parts of 100, and three speeds
        if (WriteFlag(console + 240))
        {
            WriteRaw(console + 244, 32);
            WriteRaw(console + 248, 32);
            WriteFlag(console + 252);
            WriteWord(console + 256, 2);
            for (uint32_t at = 260; at <= 268; at += 4)
                WriteWord(console + at, 7);
            WriteWord(console + 272, 4);
            Write(Load16(console + 276), 16);
            Write(Load16(console + 278), 16);
            for (uint32_t at = 280; at <= 288; at += 4)
                WriteWord(console + at, 11);
        }
        // Two small numbers whose meaning isn't known
        if (WriteFlag(console + 292))
        {
            WriteWord(console + 296, 8);
            WriteWord(console + 300, 8);
        }
        if (WriteFlag(console + 304))
            WriteWord(console + 308, 17);
    }
    // The players, in the same way
    for (uint32_t i = 0; int32_t(i) < Short(update + 22); ++i)
    {
        const uint32_t player = update + 5016 + i * kPlayerBytes;
        WriteWord(player, 4);
        WriteWord(player + 4, 1);
        if (Load32(player + 4) != 1)
            continue;
        if (WriteFlag(player + 8))
        {
            // New here: the player's number, and at which console and controller they sit
            WriteRaw(player + 9, 64);
            Write(SignedShort(player + 18), 4);
            Write(SignedShort(player + 20), 2);
            WriteWord(player + 24, 20);
            WriteFlag(player + 28);
        }
        if (WriteFlag(player + 29))
        {
            // What the others must know about the player, what they have chosen, and which voice they have
            WriteWord(player + 32, 32);
            Write(Load32(player + 36) + 1, 3);
            Call(ctx, base, bitstream_write_player_properties, stream, player + 40, 0u);
            Call(ctx, base, bitstream_write_player_choices, stream, player + 240, 0u);
            WriteWord(player + 312, 32);
        }
    }
    // What belongs to the whole session: the number that the next player gets, by which one sees who came first; who leads; who is the host
    if (WriteFlag(update + 10136))
        WriteWord(update + 10140, 20);
    if (WriteFlag(update + 10144))
        WriteWord(update + 10148, 4);
    if (WriteFlag(update + 10152))
        WriteWord(update + 10156, 4);
    // How many places are open to all, and how many only to invited ones
    if (WriteFlag(update + 10160))
    {
        WriteWord(update + 10164, 5);
        WriteWord(update + 10168, 5);
        WriteFlag(update + 10172);
        WriteFlag(update + 10173);
    }
    // A number made of the whole list, so that the receiver can test whether both lists are the same
    WriteWord(update + 10176, 32);
    return stream;
})

// Reads the news about who is in a session from a message, and tests on the way that every number is allowed. It is the counterpart of
// the function that writes them.
//   In:  r3 stream: the message
//        r5 update: gets what was read; the function that writes it tells what is where
//   Out: r3 = 1 if everything was right
H3_REPLACE_INT(823F14D8, network_message_membership_update_read, {
    const uint32_t stream = ctx.r3.u32, update = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kConsoleBytes = 312, kPlayerBytes = 320;
    constexpr int32_t kMostChanges = 32, kMostPlaces = 16;
    bool isRight = true;
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto ReadRaw = [&](uint32_t at, uint32_t bits) { Call(ctx, base, bitstream_read_raw, stream, at, bits); };
    const auto ReadFlag = [&](uint32_t at)
    {
        const uint32_t flag = Call(ctx, base, bitstream_read_bool, stream);
        Store8(at, flag);
        return True(flag);
    };
    // Reads a number that may be from 0 to `most`
    const auto ReadNumber = [&](uint32_t at, uint32_t bits, int32_t most)
    {
        const uint32_t number = Bits(bits);
        Store32(at, number);
        isRight = isRight && int32_t(number) >= 0 && int32_t(number) <= most;
    };

    ReadRaw(update, 64);
    Store32(update + 8, Bits(32));
    // Is it the whole list, or only what changed since a count?
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
        Store32(update + 12, kNone);
    else
    {
        Store32(update + 12, Bits(32));
        Store32(update + 16, Bits(32));
    }
    Store16(update + 20, Bits(5));
    Store16(update + 22, Bits(5));
    isRight = Short(update + 20) >= 0 && Short(update + 20) <= kMostChanges && Short(update + 22) >= 0 && Short(update + 22) <= kMostChanges;
    const bool hasLists = isRight;
    for (int32_t i = 0; hasLists && i < Short(update + 20); ++i)
    {
        // A console: its place, and whether it is still there. Then what is new about it; each part has its own bit
        const uint32_t console = update + 24 + uint32_t(i) * kConsoleBytes;
        ReadNumber(console, 4, kMostPlaces - 1);
        ReadNumber(console + 4, 1, 1);
        if (Load32(console + 4) != 1)
            continue;
        ReadNumber(console + 8, 4, 8);
        if (ReadFlag(console + 12))
        {
            // New here: its address and two numbers
            ReadRaw(console + 13, 288);
            ReadRaw(console + 56, 64);
            ReadRaw(console + 64, 64);
            Store32(console + 72, Bits(32));
            Store32(console + 76, Bits(32));
        }
        if (!ReadFlag(console + 80))
            continue;
        if (ReadFlag(console + 88))
        {
            // Its name, and the name of its session
            Call(ctx, base, bits_read_text_16, stream, 0u, console + 90, 16u);
            Call(ctx, base, bits_read_text_16, stream, 0u, console + 122, 32u);
        }
        ReadFlag(console + 186);
        Store16(console + 188, Bits(16));
        Store32(console + 192, Bits(6));
        if (ReadFlag(console + 196))
            Store32(console + 200, Bits(32));
        // How far it has loaded the map: a state, and a number up to 100
        if (ReadFlag(console + 204))
        {
            ReadNumber(console + 208, 3, 4);
            ReadNumber(console + 212, 7, 100);
        }
        // A number of 8 bytes, or none
        if (ReadFlag(console + 216))
        {
            if (True(Call(ctx, base, bitstream_read_bool, stream)))
                ReadRaw(console + 224, 64);
            else
                Store64(console + 224, ~uint64_t(0));
        }
        if (ReadFlag(console + 232))
            Store32(console + 236, Bits(32));
        // What it can do as a host, and how its connection is: three parts of 100, and three speeds up to 2000
        if (ReadFlag(console + 240))
        {
            Store32(console + 244, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
            Store32(console + 248, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
            ReadFlag(console + 252);
            Store32(console + 256, Bits(2));
            for (uint32_t at = 260; at <= 268; at += 4)
                ReadNumber(console + at, 7, 100);
            Store32(console + 272, Bits(4));
            Store16(console + 276, Bits(16));
            Store16(console + 278, Bits(16));
            for (uint32_t at = 280; at <= 288; at += 4)
                ReadNumber(console + at, 11, 2000);
        }
        if (ReadFlag(console + 292))
        {
            Store32(console + 296, Bits(8));
            Store32(console + 300, Bits(8));
        }
        if (ReadFlag(console + 304))
            ReadNumber(console + 308, 17, (1 << 17) - 1);
    }
    // The players, in the same way
    for (int32_t i = 0; hasLists && i < Short(update + 22); ++i)
    {
        const uint32_t player = update + 5016 + uint32_t(i) * kPlayerBytes;
        ReadNumber(player, 4, kMostPlaces - 1);
        ReadNumber(player + 4, 1, 1);
        if (Load32(player + 4) != 1)
            continue;
        if (ReadFlag(player + 8))
        {
            // New here: the player's number, and at which console and controller they sit
            ReadRaw(player + 9, 64);
            Store16(player + 18, Bits(4));
            Store16(player + 20, Bits(2));
            Store32(player + 24, Bits(20));
            ReadFlag(player + 28);
            const int32_t console = Short(player + 18), controller = Short(player + 20);
            isRight = isRight && console >= 0 && console < kMostPlaces && controller >= 0 && controller < 4;
        }
        if (ReadFlag(player + 29))
        {
            // What the others must know about the player, what they have chosen, and which voice they have
            Store32(player + 32, Bits(32));
            Store32(player + 36, Bits(3) - 1);
            if (!True(Call(ctx, base, bitstream_read_player_properties, stream, player + 40, 0u)))
                isRight = false;
            if (!True(Call(ctx, base, bitstream_read_player_choices, stream, player + 240, 0u)))
                isRight = false;
            Store32(player + 312, Bits(32));
        }
    }
    // What belongs to the whole session: the number that the next player gets, who leads, who is the host, and how many places there are, open
    // and private ones
    if (ReadFlag(update + 10136))
        Store32(update + 10140, Bits(20));
    if (ReadFlag(update + 10144))
        Store32(update + 10148, Bits(4));
    if (ReadFlag(update + 10152))
        Store32(update + 10156, Bits(4));
    if (ReadFlag(update + 10160))
    {
        Store32(update + 10164, Bits(5));
        Store32(update + 10168, Bits(5));
        ReadFlag(update + 10172);
        ReadFlag(update + 10173);
    }
    // A number made of the whole list, so that the receiver can test whether both lists are the same
    Store32(update + 10176, Bits(32));
    // Did the message end too early?
    if (!isRight || IsBroken(stream))
        return 0;
    // The count before must be smaller than the new one
    const uint32_t countBefore = Load32(update + 12);
    return countBefore == kNone || int32_t(countBefore) < int32_t(Load32(update + 8)) ? 1 : 0;
})

// Reads from a message what a console tells about itself: its address, its names, how its connection is, and how well it could lead a
// match. Tests that the numbers are allowed.
//   In:  r3 stream: the message
//        r5 properties: gets it, 240 bytes
//   Out: r3 = 1 if everything was right
H3_REPLACE_INT(823F21A8, network_message_peer_properties_read, {
    const uint32_t stream = ctx.r3.u32, properties = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    bool isRight = true;
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto ReadRaw = [&](uint32_t at, uint32_t bits) { Call(ctx, base, bitstream_read_raw, stream, properties + at, bits); };
    const auto ReadFlag = [&](uint32_t at) { Store8(properties + at, Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t at, uint32_t bits) { Store32(properties + at, Bits(bits)); };
    // The same for a number that may be from 0 to `most`
    const auto ReadUpTo = [&](uint32_t at, uint32_t bits, int32_t most)
    {
        Read(at, bits);
        const int32_t number = int32_t(Load32(properties + at));
        isRight = isRight && number >= 0 && number <= most;
    };
    // Its number, its address in the network, and the names of the console and of its session
    ReadRaw(0, 64);
    ReadRaw(8, 288);
    Call(ctx, base, bits_read_text_16, stream, 0u, properties + 48, 16u);
    Call(ctx, base, bits_read_text_16, stream, 0u, properties + 80, 32u);
    ReadFlag(176);
    Read(168, 16);
    Read(172, 6);
    Read(148, 32);
    // How far it has loaded the map: one of five states, and a number up to 100
    ReadUpTo(152, 3, 4);
    ReadUpTo(156, 7, 100);
    Read(144, 32);
    ReadRaw(160, 64);
    Store32(properties + 180, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    Store32(properties + 184, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    ReadFlag(188);
    // How good its connection is: three parts of 100, how freely its router lets others in, and then its speeds
    ReadUpTo(196, 7, 100);
    ReadUpTo(200, 7, 100);
    ReadUpTo(204, 7, 100);
    Read(192, 2);
    Store16(properties + 208, Bits(16));
    Store16(properties + 210, Bits(16));
    Read(212, 11);
    Read(216, 11);
    Read(220, 11);
    Read(224, 4);
    Read(228, 8);
    Read(232, 8);
    ReadUpTo(236, 17, (1 << 17) - 1);
    // Did the message end too early?
    const bool isWhole = !IsBroken(stream);
    return isRight && isWhole ? 1 : 0;
})

// Writes settings of a session into a message for the others. One bit tells for each of the 47 kinds whether it is in there.
//   In:  r3 stream: the message
//        r5 update: {the session's number (8 bytes), +8 1 = forget all others, +16 the kinds that are empty now, +24 the kinds that
//          follow, +32 their values}
//   Out: r3 = what the last writer gave back, or the message
H3_REPLACE_INT(823F2EF0, network_message_parameters_update_write, {
    const uint32_t stream = ctx.r3.u32, update = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kKinds = 47, kTypeBytes = 32;
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(update + 8)));
    Call(ctx, base, bitstream_write_memory, stream, update, 64u);
    Call(ctx, base, bitstream_write_memory, stream, update + 16, 64u);
    Call(ctx, base, bitstream_write_memory, stream, update + 24, 64u);
    uint32_t last = stream;
    uint32_t valueAt = update + 32;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        // Does this kind follow?
        if ((Load64(update + 24) >> kind & 1) == 0)
            continue;
        // Its entry in the table: {.., +8 writes the value, .., +16 how large it is, ..}
        const uint32_t type = Load32(kParameterTypes) + kind * kTypeBytes, size = Load32(type + 16), content = valueAt + 4;
        // In memory the first word tells where the value stands; it is cleared again afterwards
        Store32(valueAt, content);
        last = CallIndirect(ctx, base, Load32(type + 8), stream, content, size);
        Store32(valueAt, 0);
        valueAt = content + size;
    }
    return last;
})

// Writes the wish for other settings of a session into a message for the console that leads it. One bit tells for each of the 47 kinds
// whether there is a wish.
//   In:  r3 stream: the message
//        r5 request: {the session's number (8 bytes), +8 the kinds that follow, +16 the wishes}
//   Out: r3 = what the last writer gave back, or the message
H3_REPLACE_INT(823F2FB8, network_message_parameters_request_write, {
    const uint32_t stream = ctx.r3.u32, request = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kKinds = 47, kTypeBytes = 32;
    Call(ctx, base, bitstream_write_memory, stream, request, 64u);
    Call(ctx, base, bitstream_write_memory, stream, request + 8, 64u);
    uint32_t last = stream;
    uint32_t wishAt = request + 16;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        // Is there a wish for this kind?
        if ((Load64(request + 8) >> kind & 1) == 0)
            continue;
        // Its entry in the table: {.., +20 writes the wish, .., +28 how large it is}
        const uint32_t type = Load32(kParameterTypes) + kind * kTypeBytes, size = Load32(type + 28);
        last = CallIndirect(ctx, base, Load32(type + 20), stream, wishAt, size);
        // The next wish stands right behind it
        wishAt += size;
    }
    return last;
})

// Reads the results of a match from a message: the count before, the new count, and what has changed.
//   In:  r3 stream: the message
//        r5 results: gets {the count before, the new count, the results}
//   Out: r3 = 1 if everything was right
H3_REPLACE_INT(823F3F98, network_message_game_results_read, {
    const uint32_t stream = ctx.r3.u32, results = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(results, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    Store32(results + 4, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    // The results themselves
    return True(Call(ctx, base, match_changes_read, stream, results + 8)) ? 1 : 0;
})

// Takes a message that belongs to no connection, and gives it to the part of the game that it is for: questions whether this console is
// there, the search for games, and everything about connecting, joining, leaving and a new leader.
//   In:  r3 handler: {.., +12 the packets to send, +16 the connections, +20 the sessions}
//        r4 address: from where it came
//        r5 kind: what it is, 0 to 25
//        r7 message: what it says
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(823F4108, network_message_handle_without_connection, {
    const uint32_t handler = ctx.r3.u32, address = ctx.r4.u32, kind = ctx.r5.u32, message = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kOldestVersion = 0x8279E200;
    constexpr uint32_t kKindOfNetwork = 7, kOwnVersion = 0x2E4F, kIsTooOld = 25, kIsTooNew = 26;
    // The kinds of messages with the game's own names
    enum Message : uint32_t
    {
        kPing = 0,
        kPong = 1,
        kBroadcastSearch = 2,
        kBroadcastReply = 3,
        kConnectRequest = 4,
        kConnectRefuse = 5,
        kConnectEstablish = 6,
        kConnectClosed = 7,
        kJoinRequest = 8,
        kPeerConnect = 9,
        kJoinAbort = 10,
        kJoinRefuse = 11,
        kLeaveSession = 12,
        kLeaveAcknowledge = 13,
        kSessionDisband = 14,
        kSessionBoot = 15,
        kHostReestablish = 19,
        kElection = 23,
        kElectionRefuse = 24,
        kTimeSynchronize = 25
    };
    // Which session is meant? Its number stands in the message
    const auto FindSession = [&](uint32_t at) { return Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message + at); };
    switch (kind)
    {
    case kPing:
    {
        // "Are you there?" The answer has 12 bytes and holds the same number
        const uint32_t answer = frame.Address(0);
        Store16(answer, Load16(message));
        Store32(answer + 4, Load32(message + 4));
        Store32(answer + 8, 2);
        return Call(ctx, base, view_add_message, Load32(handler + 12), address, uint32_t(kPong), 12u, answer);
    }
    case kBroadcastSearch:
        // Another console of the local network looks for games
        return Call(ctx, base, network_message_handle_search, handler, 0u, message);
    case kBroadcastReply:
        // The answer to a search. It counts if it holds the number of the search that runs now
        if (Load16(message) != kKindOfNetwork || Load8(kLocalSearchRuns) == 0 || Load64(message + 8) != Load64(kLocalSearchNumber))
            return handler;
        return Call(ctx, base, local_games_note, address, message);
    case kConnectRequest:
        return Call(ctx, base, connection_receive_request, Load32(handler + 16), address, message);
    case kConnectRefuse:
    {
        // It refuses the connection that this console asked for
        const uint32_t channel = Call(ctx, base, channel_find_by_address, address);
        if (channel == 0)
            return 0;
        const uint32_t state = Load32(channel + 2572), reason = Load32(message + 4);
        if (int32_t(state) <= 2 || state == 5 || Load32(channel + 2564) != Load32(message))
            return channel;
        return reason <= 2 || reason == 5 || reason == 6 ? Call(ctx, base, channel_close, channel, 5u) : channel;
    }
    case kConnectEstablish:
    {
        const uint32_t channel = Call(ctx, base, channel_find_by_address, address);
        return channel != 0 ? Call(ctx, base, channel_handle_connect_establish, channel, message) : 0;
    }
    case kConnectClosed:
    {
        const uint32_t channel = Call(ctx, base, channel_find_by_address, address);
        if (channel == 0 || int32_t(Load32(channel + 2572)) <= 2 || Load32(channel + 2564) != Load32(message))
            return channel;
        return Call(ctx, base, channel_close, channel, 10u);
    }
    case kJoinRequest:
    {
        if (Load16(message) != kKindOfNetwork)
            return handler;
        const uint32_t session = FindSession(12);
        if (session == 0)
            return 0;
        const uint32_t isHost = Call(ctx, base, session_is_host, session);
        if (!True(isHost))
            return isHost;
        // {.., +4 the oldest, +8 the newest version of the game with which it can play}
        if (int32_t(Load32(message + 8)) < int32_t(Load32(kOldestVersion)))
            return Call(ctx, base, session_send_join_refuse, session, address, kIsTooOld);
        if (int32_t(Load32(message + 4)) > int32_t(kOwnVersion))
            return Call(ctx, base, session_send_join_refuse, session, address, kIsTooNew);
        return Call(ctx, base, join_queue_add, session, address, message + 24);
    }
    case kPeerConnect:
    {
        // A console that just joined says hello
        if (Load16(message) != kKindOfNetwork)
            return handler;
        const uint32_t session = FindSession(4);
        return session != 0 ? Call(ctx, base, session_message_peer_connect, session, address, message) : 0;
    }
    case kJoinAbort:
        return Call(ctx, base, network_message_handle_leave_request, handler, address, message);
    case kJoinRefuse:
        return Call(ctx, base, session_handle_join_refuse, handler, address, message);
    case kLeaveSession:
        return Call(ctx, base, session_handle_leave, handler, address, message);
    case kLeaveAcknowledge:
    {
        // The leader has heard that this console leaves (state 5), so the session can be closed
        const uint32_t session = FindSession(0);
        if (session == 0)
            return 0;
        const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
        if (!True(isLeaving) || Load32(session + 424440) != 5)
            return isLeaving;
        const uint32_t console = Call(ctx, base, session_find_console_by_address, session + 32, address);
        return console == Load32(session + 48) ? Call(ctx, base, session_close, session) : console;
    }
    case kSessionDisband:
    {
        const uint32_t session = FindSession(0);
        return session != 0 ? Call(ctx, base, session_message_is_over, session, address) : 0;
    }
    case kSessionBoot:
    {
        // This console is thrown out
        const uint32_t session = FindSession(0);
        return session != 0 ? Call(ctx, base, session_message_thrown_out, session, address, message) : 0;
    }
    case kHostReestablish:
    {
        // A new leader says who it is
        const uint32_t session = FindSession(0);
        return session != 0 ? Call(ctx, base, session_message_new_leader, session, address, message) : 0;
    }
    case kElection:
        // The leader is gone, and the others vote for a new one
        return Call(ctx, base, network_message_handle_election, handler, address, message);
    case kElectionRefuse:
    {
        const uint32_t session = FindSession(0);
        return session != 0 && Load32(session + 424440) == 10 ? Call(ctx, base, session_message_election_refused, session, address) : session;
    }
    case kTimeSynchronize:
    {
        const uint32_t session = FindSession(0);
        return session != 0 ? Call(ctx, base, session_message_time_synchronize, session, address, message) : 0;
    }
    default:
        // The others need a connection
        return handler;
    }
})

// Another console of the local network looks for games: answers with what this console offers, so that it appears in the list there. No
// answer is given to an own question, or when the session isn't open to the local network.
//   In:  r3 handler: {.., +12 the packets to send}
//        r5 message: the question {the version of the network part, .., +8 the number of the search}
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(823F5280, network_message_handle_search, {
    const uint32_t handler = ctx.r3.u32, message = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 10272);
    constexpr uint32_t kSearch = 7, kOwnNetwork = 1, kIsOpen = 2, kPort = 1001, kOfferBytes = 5064, kAnswerBytes = 5080;
    const uint32_t flags = frame.Address(0), address = frame.Address(16), answer = frame.Address(64), offer = frame.Address(5152);
    if (Load16(message) != kSearch)
        return handler;
    // Does the question come from this console itself?
    const uint32_t cleared = Call(ctx, base, list16_initialize, offer);
    if (Load8(kLocalSearchRuns) != 0 && Load64(message + 8) == Load64(kLocalSearchNumber))
        return cleared;
    // Is there a session for the local network, and is it open?
    if (Load8(kLifeCycle) == 0)
        return cleared;
    const uint32_t session = Load32(kPartySession);
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost) || Load32(session + 24) != kOwnNetwork)
        return isHost;
    Call(ctx, base, system_session_get_flags, flags, Load32(session + 426736));
    if ((Load16(flags) & kIsOpen) == 0)
        return flags;
    // What is played, and by whom
    const uint32_t isDescribed = Call(ctx, base, session_describe_to_others, offer);
    if (!True(isDescribed))
        return isDescribed;
    // This console needs an address, too
    const uint32_t hasAddress = Call(ctx, base, network_get_local_address, address);
    if (!True(hasAddress))
        return hasAddress;
    // The answer {its kind, +8 the number of the question, +16 the offer}. It goes to everybody in the network
    Call(ctx, base, list16_initialize, answer + 16);
    Call(ctx, base, memory_fill, answer, 0u, kAnswerBytes);
    Store64(answer + 8, Load64(message + 8));
    Store16(answer, kSearch);
    Call(ctx, base, memory_copy, answer + 16, offer, kOfferBytes);
    const uint32_t sender = Load32(handler + 12);
    Store16(address + 18, 4);
    Store32(address, kNone);
    Store16(address + 16, kPort);
    return Call(ctx, base, view_add_message, sender, address, 3u, kAnswerBytes, answer);
})

// Reads settings of a session from a message of the console that leads it. One bit tells for each of the 47 kinds whether it is in
// there.
//   In:  r3 stream: the message
//        r4 update: gets them {the session's number (8 bytes), +8 1 = forget all others, +16 the kinds that are empty now, +24 the kinds
//          that follow, +32 their values}
//   Out: r3 = 1 if everything was right
H3_REPLACE_INT(823F66F8, session_parameters_read_update, {
    const uint32_t stream = ctx.r3.u32, update = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kKinds = 47, kTypeSize = 32;
    Store8(update + 8, Call(ctx, base, bitstream_read_bool, stream));
    Call(ctx, base, bitstream_read_raw, stream, update, 64u);
    Call(ctx, base, bitstream_read_raw, stream, update + 16, 64u);
    Call(ctx, base, bitstream_read_raw, stream, update + 24, 64u);
    uint32_t valueAt = update + 32;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        if ((ppc::Sld(1, kind) & Load64(update + 24)) == 0)
            continue;
        // Its entry in the table {.., +12 reads the value, +16 how large it is}
        const uint32_t type = Load32(kParameterTypes) + kind * kTypeSize, size = Load32(type + 16), content = valueAt + 4;
        // In memory the first word tells where the value stands; it is cleared again afterwards
        Store32(valueAt, content);
        const uint32_t isRead = CallIndirect(ctx, base, Load32(type + 12), stream, content, size);
        Store32(valueAt, 0);
        // A value that isn't allowed: stop
        if (!True(isRead))
            return 0;
        valueAt = content + size;
    }
    return IsBroken(stream) ? 0 : 1;
})

// Reads from a message which settings of a session another console wants to change. One bit tells for each of the 47 kinds whether there
// is a wish.
//   In:  r3 stream: the message
//        r4 request: gets them {the session's number (8 bytes), +8 the kinds that follow, +16 the wishes}
//   Out: r3 = 1 if everything was right
H3_REPLACE_INT(823F6840, session_parameters_read_request, {
    const uint32_t stream = ctx.r3.u32, request = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kKinds = 47, kTypeSize = 32;
    Call(ctx, base, bitstream_read_raw, stream, request, 64u);
    Call(ctx, base, bitstream_read_raw, stream, request + 8, 64u);
    uint32_t wishAt = request + 16;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        // Is there a wish for this kind?
        if ((ppc::Sld(1, kind) & Load64(request + 8)) == 0)
            continue;
        // Its entry in the table {.., +24 reads the wish, +28 how large it is}
        const uint32_t type = Load32(kParameterTypes) + kind * kTypeSize, size = Load32(type + 28);
        // A wish that isn't allowed: stop
        if (!True(CallIndirect(ctx, base, Load32(type + 24), stream, wishAt, size)))
            return 0;
        wishAt += size;
    }
    return IsBroken(stream) ? 0 : 1;
})

// Takes over the settings of the session that its leader has sent. The leader's own console doesn't need them.
//   In:  r3 parameters: the session's settings {47 of them, .., +0x62A28 a pointer to each, .., +404000 the session}
//        r4 update: the message {the session's number (8 bytes), +8 1 = forget all others, +16 the kinds that are empty now, +24 the
//          kinds that follow, +32 their values}
//   Out: r3 = 0 if a value could not be taken
// (name unconfirmed)
H3_REPLACE_INT(823F8C08, session_parameters_take_update, {
    const uint32_t parameters = ctx.r3.u32, update = ctx.r4.u32;
    constexpr uint32_t kSettings = 47, kPointers = 0x62A28, kSession = 404000, kBits = 404196, kHaveChanged = 1 << 0, kMostBytes = 6144;
    constexpr uint32_t kWaits = 1 << 1;    // a bit of a setting (+40)
    constexpr uint32_t kWasCleared = 56;   // a function of a setting
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Is it for this session, does another console lead, and is there anything in it?
    const uint32_t session = Load32(parameters + kSession);
    if (!True(Call(ctx, base, session_has_id, session, update)) || True(Call(ctx, base, session_is_host, session)) || Load64(update + 24) == 0)
        return 1;
    const uint32_t isWhole = Load8(update + 8), sizeAt = frame.Address(0), takenAt = frame.Address(8);
    Store32(sizeAt, 0);
    Store64(takenAt, 0);
    // If it is the whole list, forget what was there
    if (isWhole != 0)
        Call(ctx, base, shared_values_clear_all, parameters);
    // Clear the settings that are empty now {.., +24 its times, 16 bytes, +40 bits}. One that waits for something is left as it is
    for (uint32_t kind = 0; kind < kSettings; ++kind)
    {
        if ((Load64(update + 16) >> kind & 1) == 0)
            continue;
        const uint32_t setting = Load32(parameters + kPointers + kind * 4);
        if ((Load32(setting + 40) & kWaits) != 0)
            continue;
        SetToZero(setting + 24, 16);
        Store32(setting + 40, 0);
        CallMethod(ctx, base, setting, kWasCleared);
    }
    // The new values. (If some were taken, they have a size: the original tests that, too)
    const uint32_t isTaken = Call(ctx, base, session_settings_take_values, parameters, h3::native::Whole{ Load64(update + 24) }, update + 32, kMostBytes,
        sizeAt, takenAt);
    if (True(isTaken) && (Load64(takenAt) == 0 || Load32(sizeAt) != 0))
        Store32(parameters + kBits, Load32(parameters + kBits) | kHaveChanged);
    return isTaken;
})

// The leader of the session takes the wishes of another console for some settings. Each setting decides itself whether the wish is
// granted.
//   In:  r3 parameters: the session's settings {.., +0x62A28 a pointer to each, .., +404000 the session}
//        r5 request: the message {the session's number (8 bytes), +8 the kinds that follow, +16 the wishes}
//   Out: r3 = 1 if all wishes were taken
// (name unconfirmed)
H3_REPLACE_INT(823F8D68, session_parameters_take_requests, {
    const uint32_t parameters = ctx.r3.u32, request = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kKinds = 47, kRoom = 6144, kGetSize = 44, kTake = 48;  // the last two are functions of a setting
    // Is it about this session? And only the leader may change settings
    const uint32_t session = Load32(parameters + 404000);
    if (!True(Call(ctx, base, session_has_id, session, request)) || !True(Call(ctx, base, session_is_host, session)))
        return 1;
    uint32_t used = 0, isTaken = 1;
    for (uint32_t i = 0; i < kKinds; ++i)
    {
        if ((Load64(request + 8) >> i & 1) == 0)
            continue;
        // The next wish must fit into the message
        const uint32_t setting = Load32(parameters + 0x62A28 + i * 4), end = used + CallMethod(ctx, base, setting, kGetSize);
        if (end > kRoom)
            return 0;
        isTaken = CallMethod(ctx, base, setting, kTake, request + 16 + used);
        if (!True(isTaken))
            return isTaken;
        used = end;
    }
    return isTaken;
})
