// Sessions and who may speak in them: which players hear each other, what of a session's list of consoles and players changed since a
// console was told last, joining and leaving, the users' statistics at the online service, and how the consoles of a match tell each other
// what the players do.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(82095390, player_get_group);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A1970, player_action_clear);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823B2C80, own_report_get);
H3_GAME_FUNCTION(823B2D08, own_report_set);
H3_GAME_FUNCTION(823C0968, network_player_flag_1);
H3_GAME_FUNCTION(823C09B8, network_player_flag_2);
H3_GAME_FUNCTION(823C0A08, network_user_has_setting_16);
H3_GAME_FUNCTION(823C2598, microphone_begin);
H3_GAME_FUNCTION(823C3690, search_request_cancel);
H3_GAME_FUNCTION(823C5E48, network_settings_translate);
H3_GAME_FUNCTION(823C6A10, user_record_refresh);
H3_GAME_FUNCTION(823C6FF8, record_block_clear_end);
H3_GAME_FUNCTION(823C99D8, session_remove_console);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA610, session_find_player);
H3_GAME_FUNCTION(823CA8A0, session_remove_player_at);
H3_GAME_FUNCTION(823CC0B0, player_look_write_change);
H3_GAME_FUNCTION(823CC748, session_membership_hash);
H3_GAME_FUNCTION(823CD870, session_values_begin);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D15E8, session_send_to_all);
H3_GAME_FUNCTION(823D45A0, target_unpack);
H3_GAME_FUNCTION(823D5498, match_watcher_player_has_left);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823F8A50, shared_values_are_there);
H3_GAME_FUNCTION(823FD908, system_session_make_anew);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(82405030, web_cache_release_file);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(82408300, statistics_ask_begin);
H3_GAME_FUNCTION(82408530, stats_query_take_answer);
H3_GAME_FUNCTION(824096B8, shared_thing_make);
H3_GAME_FUNCTION(8240ABB8, object_get_foreign_shared_thing);
H3_GAME_FUNCTION(8240DE30, object_get_correction);
H3_GAME_FUNCTION(8240E340, object_apply_motion);
H3_GAME_FUNCTION(82410560, machine_players_apply_change);
H3_GAME_FUNCTION(8241DF30, voice_set_ways_for_user);
H3_GAME_FUNCTION(8241FDF8, voice_get_possible_listeners);
H3_GAME_FUNCTION(824243E0, session_begin_to_give_up_joining);
H3_GAME_FUNCTION(82424648, session_begin_leaving);
H3_GAME_FUNCTION(82424708, session_begin_leading);
H3_GAME_FUNCTION(82424790, session_begin_handoff);
H3_GAME_FUNCTION(82424A08, session_begin_new_lead);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // In a session: its parts, its consoles and players, its state (and what it leaves with), and its number for the system
    constexpr uint32_t kSessionParts = 20232, kPeers = 32, kSessionState = 0x679F8, kLeaving = 0x67A00, kSystemNumber = 0x682F0;
    constexpr uint32_t kPeerCounts = 19060;         // in the peers {which one is this console, +4 changes}
    constexpr uint32_t kMostPlayers = 16;

    // Speech: {.., +16 who may speak, +20 which session, .., +172 16 players, 36 bytes each, .., +953 1 when it is on}
    constexpr uint32_t kVoiceIsOn = 953;
    constexpr uint32_t kSpeechKinds = 0x8201AAB8;   // the kinds of speech that the system should handle
    constexpr uint32_t kOnSystem = 2;               // a bit of a player: one of those on this console
    constexpr uint64_t kRemotePlayer = uint64_t(0x5F77E57F) << 33;  // with a player's number: the name of one on another console
    // A player's record {number, .., +8 controller, +12 the state, .., +20 bits, .., +26 more bits}
    uint32_t VoicePlayer(uint32_t player) { return kVoices + 172 + player * 36; }
    bool IsVoiceOn() { return Load8(kVoices + kVoiceIsOn) != 0; }
    uint32_t VoiceBits(uint32_t player)
    {
        return IsVoiceOn() && (Load8(VoicePlayer(player) + 20) & 1) != 0 ? Load16(VoicePlayer(player) + 26) : 0;
    }
    uint32_t ControllerOf(uint32_t player)
    {
        return IsVoiceOn() && (Load8(VoicePlayer(player) + 20) & kOnSystem) != 0 ? Load32(VoicePlayer(player) + 8) : kNone;
    }
    Whole RemoteName(uint32_t player) { return Whole{kRemotePlayer | uint64_t(int64_t(int32_t(player)))}; }

    // The network's saves: 128 requests of 180 bytes {.., +12 the state, +16 its number, .., +24 whether it worked}
    constexpr uint32_t kRequestsLock = 50;
    uint32_t FindRequest(uint32_t number)
    {
        if (Load8(kWebCache) == 0)
            return 0;
        for (uint32_t i = 0; i < 128; ++i)
            if (const uint32_t request = kWebCache + i * 180; Load32(request + 16) == number)
                return Load32(request + 12) != 0 ? request : 0;
        return 0;
    }
    constexpr uint32_t kStatisticsBytes = 2336;
    constexpr uint32_t kStatisticsNames = 0x82026BC8;  // 98 entries {the board, +4 a list of {the place here, its number}, +8 how many}

    bool AreSame(uint32_t a, uint32_t b, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }
    uint32_t RotateLeft(uint32_t value, uint32_t by) { return value << by | value >> (32 - by); }
    void Zero(uint32_t to, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, 0);
    }

    namespace actions = h3::native::actions;  // what units do, with the game's own names
}

// Tells the system about each player whose speech it doesn't handle yet.
// (name unconfirmed)
H3_REPLACE_INT(823C22B0, voice_register_players, {
    constexpr uint32_t kIsPlayer = 1, kIsRegistered = 4;
    GuestFrame frame(ctx, base, 80);
    const uint32_t numberAt = frame.Address(0);
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t bitsAt = VoicePlayer(i) + 20, bits = Load8(bitsAt);
        // Only places with a player, and only those that the system doesn't know yet
        if ((bits & kIsPlayer) == 0 || (bits & kIsRegistered) != 0)
            continue;
        bool isDone = false;
        // A player on this console: its microphone. Anybody else is known to the system by a name that is made of the number
        if (const uint32_t controller = ControllerOf(i); controller != kNone)
            isDone = True(Call(ctx, base, microphone_begin, controller, 1u));
        else if (Load8(kVoiceEngine + 4) != 0)
        {
            uint32_t speech = Load32(kVoiceEngine);
            const Whole name = RemoteName(i);
            if (int32_t(CallMethod(ctx, base, speech, 40, name, 0u, 0u, 0u)) >= 0)
            {
                speech = Load32(kVoiceEngine);
                Store32(numberAt, i);
                CallMethod(ctx, base, speech, 68, name, 0u, 0u, 0u, 2u, numberAt);
                isDone = true;
            }
        }
        // If it didn't work, the next call tries it again
        Store8(bitsAt, isDone ? Load8(bitsAt) | kIsRegistered : Load8(bitsAt) & ~kIsRegistered);
    }
    return ctx.r3.u32;
})

// Sets for what the system uses a player's speech: ends the present use, and begins the new one.
//   In:  r3 which player; r4 the use, 0 for none
//   Out: r3 = 1 if it is so now
// (name unconfirmed)
H3_REPLACE_INT(823C2700, voice_set_player_use, {
    const uint32_t player = ctx.r3.u32, use = ctx.r4.u32, useAt = VoicePlayer(player) + 12, before = Load32(useAt);
    GuestFrame frame(ctx, base, 80);
    if (before == use)
        return 1;
    const uint32_t controller = ControllerOf(player);
    // On this console by the controller, otherwise by name; +12 of the system's functions begins it, +16 ends it
    const auto Ask = [&](uint32_t function) {
        const uint32_t speech = Load32(kVoiceEngine);
        return CallMethod(ctx, base, speech, function, controller, kSpeechKinds, 1u);
    };
    // End the present use first
    if (before != 0)
    {
        if (controller == kNone)
            Call(ctx, base, voice_set_ways_for_user, kVoiceEngine, RemoteName(player));
        else if (Load8(kVoiceEngine + 4) != 0)
            Ask(16);
        Store32(useAt, 0);
    }
    if (use == 0)
        return 1;
    // Then begin the new one. If that fails, the use stays 0
    bool isDone = false;
    if (controller == kNone)
        isDone = True(Call(ctx, base, voice_set_ways_for_user, kVoiceEngine, RemoteName(player)));
    else if (Load8(kVoiceEngine + 4) != 0)
        isDone = int32_t(Ask(12)) >= 0;
    if (!isDone)
        return 0;
    Store32(useAt, use);
    return 1;
})

// Can two players speak with each other? That depends on the rules for voices, on whom they silenced, and on their settings.
//   In:  r3 and r4 the players
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823C2C00, voice_players_may_speak, {
    constexpr uint32_t kSilenced = 1, kMayNotSpeak = 2, kGameSession = 2;
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const bool isOn = IsVoiceOn(), hasLists = Load8(kVoiceNotes) != 0;
    const auto HeardBy = [&](uint32_t player) { return hasLists ? Load32(kVoiceNotes + 260 + player * 4) : 0; };
    const uint32_t bitA = ShiftBit(a), bitB = ShiftBit(b);
    const int32_t rules = int32_t(Load32(kVoices + 16));
    bool may = false;
    // 1: everybody with everybody, 2: those who are on each other's lists, 3 and 4: those whom the match lets speak (its teams)
    if (a == b || (isOn && rules == 1))
        may = true;
    else if (isOn && rules == 2)
        may = (bitB & HeardBy(a)) != 0 && (bitA & HeardBy(b)) != 0;
    else if (isOn && (rules == 3 || rules == 4))
        may = (Call(ctx, base, voice_get_possible_listeners, kVoiceNotes, a) & bitB) != 0
            && (Call(ctx, base, voice_get_possible_listeners, kVoiceNotes, b) & bitA) != 0;
    // One of the two marks is enough to forbid it
    if ((VoiceBits(a) >> kSilenced & 1) != 0 || True(Call(ctx, base, network_player_flag_1, b)))
        may = false;
    if ((VoiceBits(a) >> kMayNotSpeak & 1) != 0 || True(Call(ctx, base, network_player_flag_2, b)))
        may = false;
    // In a game, somebody who only wants to speak with friends does that with those of the same group
    const bool isGame = Load32(kVoices + 20) == kGameSession && isOn;
    const auto OnlyWithFriends = [&](uint32_t player, uint32_t other) {
        if (!may || !isGame || !True(Call(ctx, base, network_user_has_setting_16, player)))
            return;
        const uint32_t heard = HeardBy(player);
        may = (Call(ctx, base, player_get_group, player) & other) != 0 || (other & heard) != 0;
    };
    OnlyWithFriends(a, bitB);
    OnlyWithFriends(b, bitA);
    return may ? 1 : 0;
})

// Gets what the playlist says about who may speak: before, in and after a match.
//   In:  r3 where to put it {before, +4 in and +8 after the match (see voice_players_may_speak), +12 (byte) only friends, +13 (byte) has teams}
//   Out: r3 = 1 if there is a playlist
// (name unconfirmed)
H3_REPLACE_INT(823C2F70, voice_get_playlist_rules, {
    constexpr uint32_t kPlaylist = 0x60000 + 7296;  // a part of the session {.., +40 bits, +44 the playlist}
    enum { kLobbySession = 1, kGameSession = 2 };
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t sessionAt = frame.Address(0);
    Store32(sessionAt, 0);
    Zero(out, 16);
    // Which session is it about: the one of the lobby, or the one of the match?
    uint32_t hasSession = 0;
    if (const uint32_t which = Load32(kVoices + 20); IsVoiceOn() && which == kLobbySession)
        hasSession = Call(ctx, base, party_session_find, sessionAt);
    else if (IsVoiceOn() && which == kGameSession)
        hasSession = Call(ctx, base, network_game_get_session, sessionAt);
    if (!True(hasSession))
        return 0;
    const uint32_t part = Load32(sessionAt) + kSessionParts + kPlaylist, playlist = part + 44;
    // Is the playlist known here (bit 0)?
    if ((Load32(part + 40) & 1) == 0)
        return 0;
    const uint32_t before = Load32(playlist + 60), during = Load32(playlist + 64), after = Load32(playlist + 68);
    const uint32_t onlyFriends = Load8(playlist + 72), hasTeams = Load8(playlist + 6);
    Store32(out, before);
    Store32(out + 4, during);
    Store32(out + 8, after);
    Store8(out + 12, onlyFriends);
    Store8(out + 13, hasTeams);
    return 1;
})

// Looks whether a request to load something is finished, and goes on with that: it worked, or the wait goes on or ends.
//   In:  r3 the one who asked {.., +1640 the state, .., +1648 the request's number, .., +1676 how often it didn't work}
// (name unconfirmed)
H3_REPLACE_INT(823C3578, load_request_update, {
    enum { kHasWorked = 1, kHasFailed = 3 };
    const uint32_t asker = ctx.r3.u32, number = Load32(asker + 1648);
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kRequestsLock);
    const uint32_t request = FindRequest(number);
    bool isOver = false;
    if (request != 0)
        if (const uint32_t state = Load32(request + 12); state == kHasWorked || state == kHasFailed)
            isOver = Load32(request + 24) != 0;
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kRequestsLock);
    if (request == 0)
    {
        // The system doesn't know it any more
        Call(ctx, base, web_cache_release_file, kWebCache, Load32(asker + 1648));
        Store32(asker + 1648, kNone);
        Store32(asker + 1640, 2);
    }
    else if (isOver)
    {
        const uint32_t failures = Load32(asker + 1676);
        Store32(asker + 1648, kNone);
        Store32(asker + 1640, 5);
        Store32(asker + 1676, failures + 1);
    }
    return ctx.r3.u32;
})

// The same for a request that needs nothing else when it is finished.
//   In:  r3 the one who asked, as above
// (name unconfirmed)
H3_REPLACE_INT(823C3738, load_request_update_simple, {
    const uint32_t asker = ctx.r3.u32, number = Load32(asker + 1648);
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kRequestsLock);
    const uint32_t request = FindRequest(number), state = request != 0 ? Load32(request + 12) : 0;
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kRequestsLock);
    if (request == 0)
        Call(ctx, base, search_request_cancel, asker);
    else if (state == 1 || state == 2)
    {
        Store32(asker + 1640, 5);
        Store32(asker + 1648, kNone);
    }
    return ctx.r3.u32;
})

// Asks the online service for a user's statistics again: the numbers of two, three or four boards.
//   In:  r3 which user
// (name unconfirmed)
H3_REPLACE_INT(823C5EF0, user_statistics_ask, {
    constexpr uint32_t kLists = 0x82027060, kBoardBytes = 136;
    enum { kAsks = 2, kWasThere = 4, kAsksAgain = 5 };
    const uint32_t user = ctx.r3.u32, record = kNetworkSaves + 32 + user * kStatisticsBytes;
    GuestFrame frame(ctx, base, 592);
    const uint32_t boards = frame.Address(0);
    // Which boards, 136 bytes each {the board, how many numbers of it, which ones}: at first none
    Call(ctx, base, memory_fill, boards, 0u, 544u);
    uint32_t count = 0;
    const auto Add = [&](uint32_t kind, uint32_t values, uint32_t list) {
        Call(ctx, base, network_settings_translate, boards + count * kBoardBytes, kind, values, kLists + list);
        ++count;
    };
    // The first board has 11 numbers that the game wants, the others 2 or 4: together the 19 places of the record
    Add(Load32(kNetworkSaves + 4), 11, 24);
    Add(Load32(kNetworkSaves + 8), 2, 68);
    // (these two aren't always known)
    if (const uint32_t kind = Load32(kNetworkSaves + 28); kind != kNone)
        Add(kind, 4, 8);
    if (const uint32_t kind = Load32(kNetworkSaves + 24); kind != kNone)
        Add(kind, 2, 0);
    // When it was asked, and how far it is: 2 it is asked for the first time, 5 again although the numbers are there
    Store32(record + 56, Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds));
    if (!True(Call(ctx, base, statistics_ask_begin, user, 1u, record + 8, count, boards)))
        Call(ctx, base, record_block_clear_end, user);
    else
        Store32(record + 48, Load32(record + 48) == kWasThere ? kAsksAgain : kAsks);
    return ctx.r3.u32;
})

// Takes the answer of the online service about a user's statistics: the numbers of it, if all of them are known and it is about this user.
//   In:  r3 which user
// (name unconfirmed)
H3_REPLACE_INT(823C6AA8, user_statistics_take_answer, {
    constexpr uint32_t kAnswerBytes = 12808, kUserBytes = 800, kValueBytes = 24;  // {kind, +4 how many users, +8 them}
    constexpr uint32_t kAnswers = 4, kBoards = 98, kUsers = 4, kNumbersBytes = 456, kNoValue = 0xFF;
    constexpr uint32_t kIsThere = 3;
    const uint32_t user = ctx.r3.u32, record = kNetworkSaves + 32 + user * kStatisticsBytes;
    GuestFrame frame(ctx, base, 51856);
    const uint32_t numbers = frame.Address(0), countAt = frame.Address(464), answers = frame.Address(472);

    // Only the boards that were asked for are right
    const auto WasAskedFor = [](uint32_t kind) {
        return kind != kNone && (kind == Load32(kNetworkSaves + 4) || kind == Load32(kNetworkSaves + 8) ||
            kind == Load32(kNetworkSaves + 24) || kind == Load32(kNetworkSaves + 28));
    };
    // Are these values about this user? The number that the online service gave them says it
    const auto IsAboutUser = [&](uint32_t about) {
        uint32_t which = 0;
        while (which < kUsers && (Load8(kNetworkSaves + 32 + which * kStatisticsBytes) == 0 ||
                                  Load64(about) != Load64(kNetworkSaves + 32 + which * kStatisticsBytes + 8)))
            ++which;
        return which < kUsers && which == user;
    };
    // Which of the save's numbers is it? The list of its board says the place. kNone if nobody knows it
    const auto PlaceOfNumber = [](uint32_t kind, uint32_t name) {
        uint32_t place = kNone;
        for (uint32_t entry = 0; name != kNone && entry < kBoards; ++entry)
        {
            const uint32_t names = kStatisticsNames + entry * 12, list = Load32(names + 4);
            if (Load32(names) != kind)
                continue;
            uint32_t n = 0;
            while (int32_t(n) < int32_t(Load32(names + 8)) && Load32(list + n * 8 + 4) != name)
                ++n;
            if (int32_t(n) < int32_t(Load32(names + 8)))
                place = Load32(list + n * 8);
        }
        return place;
    };
    // Takes all values about the user {their number, .., +24 how many values, +32 them}. False if one of them is unknown
    const auto TakeValues = [&](uint32_t kind, uint32_t about) {
        bool isGood = true;
        const int32_t values = int32_t(Load32(about + 24));
        for (int32_t k = 0; k < values; ++k)
        {
            const uint32_t value = about + 32 + uint32_t(k) * kValueBytes, place = PlaceOfNumber(kind, Load32(value));
            // A number that nobody knows spoils the whole answer. One without a value (kind 255) is only left out
            if (place == kNone)
                isGood = false;
            else if (Load8(value + 8) != kNoValue)
            {
                const uint32_t number = numbers + place * kValueBytes;
                // {(byte) 1 it is known, .., +8 its kind, .., +16 the number}
                Copy(number + 8, value + 8, 16);
                Store8(number, 1);
            }
        }
        return isGood;
    };

    Store32(countAt, 0);
    // At first nothing
    Call(ctx, base, memory_fill, answers, 0u, kAnswers * kAnswerBytes);
    bool isGood = false;
    if (True(Call(ctx, base, stats_query_take_answer, user, countAt)))
    {
        Call(ctx, base, memory_fill, numbers, 0u, kNumbersBytes);
        isGood = true;
        const int32_t count = int32_t(Load32(countAt));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t answer = answers + uint32_t(i) * kAnswerBytes, kind = Load32(answer);
            const bool isAsked = WasAskedFor(kind);
            const int32_t users = isAsked ? int32_t(Load32(answer + 4)) : 0;
            isGood = isGood && isAsked;
            for (int32_t j = 0; j < users; ++j)
            {
                const uint32_t about = answer + 8 + uint32_t(j) * kUserBytes;
                if (!IsAboutUser(about) || !TakeValues(kind, about))
                    isGood = false;
            }
        }
        // Only when all was right the new numbers take the place of the old ones
        if (isGood)
            Call(ctx, base, memory_copy, record + 64, numbers, kNumbersBytes);
    }
    if (!isGood)
    {
        Call(ctx, base, record_block_clear_end, user);
        return ctx.r3.u32;
    }
    // The question is over
    Store32(record + 60, 0);
    Store32(record + 48, kIsThere);
    Call(ctx, base, user_record_refresh, user);
    return ctx.r3.u32;
})

// Empties a part of what this console tells the others about one of its players.
//   In:  r3 which player; r4 which part: 0 the record in the playlist, 1 the rank, more: both, and the points between them
// (name unconfirmed)
H3_REPLACE_INT(823C70C0, player_report_clear_part, {
    const uint32_t player = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t firstAt = frame.Address(0), secondAt = frame.Address(4), report = frame.Address(16);
    // Get what is noted about the player: 200 bytes, and 72 that the others see in the lobby
    Call(ctx, base, memory_fill, report, 0u, 200u);
    Call(ctx, base, memory_fill, report + 200, 0u, 72u);
    Store32(report + 236, kNone);
    Store32(report + 232, kNone);
    if (!True(Call(ctx, base, own_report_get, player, firstAt, report, secondAt)))
        return ctx.r3.u32;
    // +112 the rank (16 bytes), +128 the points, +172 the record in the playlist (28 bytes)
    if (part == 0)
        Zero(report + 172, 28);
    else if (part == 1)
        Zero(report + 112, 16);
    else
        Call(ctx, base, memory_fill, report + 112, 0u, 88u);
    // And write all of it back
    Call(ctx, base, own_report_set, player, Load32(firstAt), report, Load32(secondAt));
    return ctx.r3.u32;
})

// Writes a message that says what changed in a session's list of consoles and players since the one that the receiver has.
//   In:  r3 the peers {the session, ..}; r4 the list as it is; r5 the list that the receiver has, or 0; r6 where to put it (10184 bytes)
// (name unconfirmed)
H3_REPLACE_INT(823CAD38, session_write_membership_change, {
    constexpr uint32_t kPeerBytes = 280, kPlayerBytes = 312;                       // in a list
    constexpr uint32_t kPeerEntries = 24, kPeerEntryBytes = 312;                   // in the message, counted at +20
    constexpr uint32_t kPlayerEntries = 5016, kPlayerEntryBytes = 320;             // counted at +22
    constexpr uint32_t kPeersThere = 28, kPlayersThere = 4516;                     // which ones are there, as bits
    const uint32_t peers = ctx.r3.u32, now = ctx.r4.u32, before = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t session = Load32(peers);
    // Begin with everything 0
    Call(ctx, base, memory_fill, out, 0u, 10184u);
    Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), out);
    Store32(out + 8, Load32(now));
    Store32(out + 12, kNone);
    if (before != 0)
    {
        Store32(out + 12, Load32(before));
        Store32(out + 16, Load32(peers + 19048));
    }
    const auto IsThere = [](uint32_t list, uint32_t bits, uint32_t which) { return (Load32(list + bits) >> which & 1) != 0; };
    // The next free entry {which one, +4 1 if it is there and 0 if it left, ..}
    const auto NextEntry = [&](uint32_t countAt, uint32_t entries, uint32_t bytes) {
        const int32_t count = Short(out + countAt);
        Store16(out + countAt, uint32_t(count) + 1);
        return out + entries + uint32_t(count) * bytes;
    };

    // The consoles
    uint32_t gone = 0, changed = 0;
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t peer = now + 32 + i * kPeerBytes;
        const uint32_t old = before != 0 && IsThere(before, kPeersThere, i) ? before + 32 + i * kPeerBytes : 0;
        if (!IsThere(now, kPeersThere, i))
        {
            if (old != 0)
            {
                gone |= 1u << i;
                const uint32_t entry = NextEntry(20, kPeerEntries, kPeerEntryBytes);
                Store32(entry, i);
                Store32(entry + 4, 0);
            }
            continue;
        }
        // Who it is {36 bytes, +36 a number, +40 and +44, .., +240 16 bytes}, and what is known about it {+48 192 bytes}
        const bool isOther = old == 0 || Load32(peer + 40) != Load32(old + 40) || !AreSame(peer, old, 36) ||
                             Load64(peer + 240) != Load64(old + 240) || Load64(peer + 248) != Load64(old + 248) ||
                             Load32(peer + 44) != Load32(old + 44);
        const bool isDifferent = isOther || !AreSame(peer + 48, old + 48, 192);
        if (!isDifferent && Load32(peer + 36) == Load32(old + 36))
            continue;
        const uint32_t entry = NextEntry(20, kPeerEntries, kPeerEntryBytes);
        Store32(entry, i);
        Store32(entry + 4, 1);
        Store8(entry + 12, isOther ? 1 : 0);
        Store32(entry + 8, Load32(peer + 36));
        if (isOther)
        {
            Store32(entry + 72, Load32(peer + 40));
            Call(ctx, base, memory_copy, entry + 13, peer, 36u);
            changed |= 1u << i;
            Store64(entry + 56, Load64(peer + 240));
            Store64(entry + 64, Load64(peer + 248));
            Store32(entry + 76, Load32(peer + 44));
        }
        Store8(entry + 80, isDifferent ? 1 : 0);
        if (isDifferent)
            Call(ctx, base, player_look_write_change, peer + 48, isOther ? 0u : old + 48, entry + 88);
    }

    // The players {a number, +4 8 bytes: who it is, +12 which console, +16, +20 and +24, +28, +32 272 bytes, +304}
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t player = now + 4520 + i * kPlayerBytes;
        const uint32_t old = before != 0 && IsThere(before, kPlayersThere, i) ? before + 4520 + i * kPlayerBytes : 0;
        const uint32_t console = ShiftBit(Load32(player + 12));
        if (!IsThere(now, kPlayersThere, i))
        {
            // When its console left, the receiver knows that this one did too
            if (old != 0 && (console & gone) == 0 && (console & changed) == 0)
            {
                const uint32_t entry = NextEntry(22, kPlayerEntries, kPlayerEntryBytes);
                Store32(entry, i);
                Store32(entry + 4, 0);
            }
            continue;
        }
        const bool isKnown = old != 0 && (console & changed) == 0;
        if (isKnown && AreSame(player, old, kPlayerBytes))
            continue;
        const uint32_t entry = NextEntry(22, kPlayerEntries, kPlayerEntryBytes);
        Store32(entry, i);
        Store32(entry + 4, 1);
        const bool isOther = !isKnown || !AreSame(player + 4, old + 4, 8) || Load32(player + 12) != Load32(old + 12) ||
                             Load32(player + 16) != Load32(old + 16) || Load32(player + 20) != Load32(old + 20) ||
                             Load8(player + 24) != Load8(old + 24);
        Store8(entry + 8, isOther ? 1 : 0);
        if (isOther)
        {
            Copy(entry + 9, player + 4, 8);
            Store16(entry + 18, Load32(player + 12));
            Store16(entry + 20, Load32(player + 16));
            Store32(entry + 24, Load32(player + 20));
            Store8(entry + 28, Load8(player + 24));
        }
        const bool isDifferent = isOther || Load32(player) != Load32(old) || Load32(player + 28) != Load32(old + 28) ||
                                 !AreSame(player + 32, old + 32, 272) || Load32(player + 304) != Load32(old + 304);
        Store8(entry + 29, isDifferent ? 1 : 0);
        if (isDifferent)
        {
            Store32(entry + 32, Load32(player));
            Store32(entry + 36, Load32(player + 28));
            Call(ctx, base, memory_copy, entry + 40, player + 32, 272u);
            Store32(entry + 312, Load32(player + 304));
        }
    }

    // Single numbers of the list, each with a byte that says whether it follows
    const auto Number = [&](uint32_t from, uint32_t to) {
        if (before != 0 && Load32(now + from) == Load32(before + from))
            return;
        Store8(out + to, 1);
        Store32(out + to + 4, Load32(now + from));
    };
    Number(9512, 10136);
    Number(4, 10144);
    Number(8, 10152);
    if (before == 0 || Load32(now + 12) != Load32(before + 12) || Load32(now + 16) != Load32(before + 16) ||
        Load8(now + 20) != Load8(before + 20) || Load8(now + 21) != Load8(before + 21))
    {
        Store8(out + 10160, 1);
        Store32(out + 10164, Load32(now + 12));
        Store32(out + 10168, Load32(now + 16));
        Store8(out + 10172, Load8(now + 20));
        Store8(out + 10173, Load8(now + 21));
    }
    // And a number made of the whole list, so that the receiver can check it
    Store32(out + 10176, Call(ctx, base, session_membership_hash, kNone, now));
    return ctx.r3.u32;
})

// Makes one number out of a session's list of consoles and players, so that two of them can be compared.
//   In:  r3 a number to begin with; r4 the list (9520 bytes)
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(823CC748, session_membership_hash, {
    // This is the well known "lookup3" by Bob Jenkins, with whole words
    constexpr uint32_t kBytes = 9520;
    uint32_t from = ctx.r4.u32, a = 0xDEADBEEF + kBytes + ctx.r3.u32, b = a, c = a;
    for (uint32_t left = kBytes / 4; left > 3; left -= 3, from += 12)
    {
        // One word is left over (9520 bytes are 3 x 793 + 1 words). It is mixed in at the end
        a += Load32(from);
        b += Load32(from + 4);
        c += Load32(from + 8);
        a = (a - c) ^ RotateLeft(c, 4), c += b;
        b = (b - a) ^ RotateLeft(a, 6), a += c;
        c = (c - b) ^ RotateLeft(b, 8), b += a;
        a = (a - c) ^ RotateLeft(c, 16), c += b;
        b = (b - a) ^ RotateLeft(a, 19), a += c;
        c = (c - b) ^ RotateLeft(b, 4), b += a;
    }
    a += Load32(from);
    c = (c ^ b) - RotateLeft(b, 14);
    a = (a ^ c) - RotateLeft(c, 11);
    b = (b ^ a) - RotateLeft(a, 25);
    c = (c ^ b) - RotateLeft(b, 16);
    a = (a ^ c) - RotateLeft(c, 4);
    b = (b ^ a) - RotateLeft(a, 14);
    return (c ^ b) - RotateLeft(b, 24);
})

// Leaves a session. What is to do depends on its state: a member simply goes, a host gives the lead to another console, or ends the session
// for all.
//   In:  r3 the session; r4 1: a host ends it for all
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CE618, session_leave, {
    // The messages "session-disband" and "election-refuse", and the states of a session
    constexpr uint32_t kDisbandMessage = 14, kDisbandBytes = 8, kRefuseMessage = 24, kRefuseBytes = 52, kReliable = 2;
    enum { kIsBeingMade = 1, kIsJoining = 2, kIsGuest = 4, kIsLeader = 6, kIsEnded = 7, kGivesLeadAway = 8, kTakesLeadAgain = 9, kElects = 10 };
    const uint32_t session = ctx.r3.u32, endsForAll = ctx.r4.u32, state = Load32(session + kSessionState);
    GuestFrame frame(ctx, base, 112);
    const uint32_t message = frame.Address(0), refusal = frame.Address(16);
    // There is no session, or it is being left already
    if (state == 0 || True(Call(ctx, base, session_is_leaving, session)))
        return ctx.r3.u32;
    const auto Send = [&](uint32_t kind, uint32_t bytes, uint32_t what) {
        Call(ctx, base, session_send_to_all, session, kReliable, kind, bytes, what);
    };
    switch (state)
    {
    case kIsBeingMade:
        break;
    case kIsJoining:
        Call(ctx, base, session_begin_to_give_up_joining, session);
        break;
    case kIsGuest:
        Call(ctx, base, session_begin_leaving, session);
        break;
    case kIsLeader:
    case kGivesLeadAway:
        // Tell everybody that it is over, and wait until they know (state 7)
        if (True(endsForAll))
        {
            Store64(message, 0);
            Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), message);
            Send(kDisbandMessage, kDisbandBytes, message);
            Call(ctx, base, memory_fill, session + kLeaving, 0u, 2264u);
            Store32(session + kSessionState, kIsEnded);
        }
        else if (state == kGivesLeadAway)
        {
            const uint32_t own = Load32(session + kPeers + kPeerCounts);
            // It is giving the lead away already: note that this console goes, too, so that the others don't wait for it
            Store8(session + kLeaving, 1);
            Store32(session + kLeaving + 4, Load32(session + kLeaving + 4) & ~ShiftBit(own));
        }
        else
            // Give the lead to another console, and then go
            Call(ctx, base, session_begin_handoff, session, kNone, 1u, 0u, 0u);
        break;
    case kTakesLeadAgain:
        // Only note it: it goes as soon as it leads the session again
        Store8(session + kLeaving + 4, 1);
        break;
    case kElects:
        // A new host is being chosen: say that this one doesn't want to be it (reason 10)
        if (True(endsForAll))
        {
            Zero(refusal, kRefuseBytes);
            Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), refusal);
            Store32(refusal + 8, 10);
            Send(kRefuseMessage, kRefuseBytes, refusal);
        }
        else
            Call(ctx, base, session_close, session);
        break;
    default:
        return std::nullopt;  // a console with these states leads the session
    }
    return ctx.r3.u32;
})

// What happened when a player here asked to join a session: is that player in it now?
//   In:  r3 the session; r4 which player of this console; r5 who that is, 8 bytes
//   Out: r3 = 0 if so, or a number that says why not
// (name unconfirmed)
H3_REPLACE_INT(823CEE70, session_get_join_answer, {
    constexpr uint32_t kIsSomebodyElse = 21, kAnswers = 0x68338, kAnswerBytes = 16;  // an answer {who, +8 the number}
    const uint32_t session = ctx.r3.u32, player = ctx.r4.u32, who = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = session + kAnswers + player * kAnswerBytes;
    if (!AreSame(who, answer, 8))
        return kIsSomebodyElse;
    if (const uint32_t why = Load32(answer + 8); why != 0)
        return why;
    const uint32_t found = Call(ctx, base, session_find_player, session + kPeers, who);
    if (found == kNone)
        return kIsSomebodyElse;
    // On this console, and with this controller?
    const uint32_t record = session + found * 312 + 4572;
    return Load32(record) == Load32(session + 19092) && Load32(record + 4) == player ? 0 : kIsSomebodyElse;
})

// Lets one of this console's players leave a session: as the host at once, otherwise by asking the host.
//   In:  r3 the session; r4 which player of this console
//   Out: r3 = 1 if it goes or the host is asked
// (name unconfirmed)
H3_REPLACE_INT(823CF108, session_remove_own_player, {
    constexpr uint32_t kOnline = 2, kRemoveMessage = 32, kMessageBytes = 12;
    const uint32_t session = ctx.r3.u32, player = ctx.r4.u32, peers = session + kPeers;
    GuestFrame frame(ctx, base, 64);
    const uint32_t message = frame.Address(0);
    // The states 4 to 9: this console is in the session
    if (const uint32_t state = Load32(session + kSessionState); state < 4 || state >= 10)
        return 0;
    // Which player of the session is it? Each console's entry (280 bytes) says that for its four controllers
    const uint32_t playerInSession = Load32(peers + (Load32(peers + kPeerCounts) * 70 + player + 75) * 4);
    // Over the online service nobody can stay without an account, so this console goes on alone
    if (Load32(session + 24) == kOnline)
    {
        if (Load8(kOwnReports + 152) != 0 && int32_t(Load32(session + 64)) > 1 && int32_t(Load32(session + 4552)) > 0)
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSignedOutWhileInLiveSession, 0u, 0u, 255u, 0u, 1u);
        Call(ctx, base, session_become_only_host, session, 0u);
    }
    // The host does it at once
    if (True(Call(ctx, base, session_is_host, session)))
    {
        if (playerInSession == kNone)
            return 0;
        Call(ctx, base, session_remove_player_at, peers, playerInSession);
        return 1;
    }
    // {the session's number for the system, +8 which player}
    Zero(message, kMessageBytes);
    Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), message);
    // The connection to the host (+48 which console that is, +19104 the connections, 12 bytes each)
    const uint32_t channel = Load32(session + (Load32(session + 48) + 1592) * 12);
    Store32(message + 8, player);
    if (channel != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), channel, 0u, kRemoveMessage, kMessageBytes, message);
    return 1;
})

// Makes this console the host of a session, with nobody else in it.
//   In:  r3 the session; r4 1: and hand it over in the usual way
// (name unconfirmed)
H3_REPLACE_INT(823CF700, session_become_only_host, {
    constexpr uint32_t kEstablished = 8;  // the state of a console
    const uint32_t session = ctx.r3.u32, inUsualWay = ctx.r4.u32, parts = session + kSessionParts, peers = session + kPeers;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, session_send_kept_messages);
    if (Load32(session + 40) == kNone)
        Store32(session + 40, 1);
    const bool wasGuest = !True(Call(ctx, base, shared_values_are_there, parts));
    if (wasGuest)
        Store32(parts + 0x60000 + 10980, Load32(parts + 0x60000 + 10980) | 1);
    if (True(inUsualWay))
        Call(ctx, base, session_begin_new_lead, session, 0u, 0u);
    else
        Call(ctx, base, session_begin_leading, session);
    if (wasGuest)
        Call(ctx, base, session_values_begin, session);
    // All other consoles go
    const uint32_t own = Load32(peers + kPeerCounts);
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, peers); i != kNone; i = Call(ctx, base, bit_vector16_next_set, peers, i))
    {
        if (i != own)
        {
            Call(ctx, base, session_remove_console, peers, i);
            continue;
        }
        const uint32_t console = peers + own * 280;
        Store32(console + 76, kEstablished);
        Store64(console + 288, 0);
        const uint32_t changes = Load32(peers + 8), consoleChanges = Load32(peers + kPeerCounts + 4);
        Store32(peers + 8, changes + 1);
        Store32(peers + kPeerCounts + 4, consoleChanges + 1);
    }
    if (!True(inUsualWay))
        Call(ctx, base, system_session_make_anew, Load32(session + kSystemNumber), 0u);
    // When the game's session goes on alone, the lobby's ends
    if (session == Load32(kLifeCycle + 96))
        Call(ctx, base, session_leave, Load32(kLifeCycle + 88), 0u);
    return ctx.r3.u32;
})

// Shares something with the other consoles: makes a shared thing of a certain kind for an entry of the game's list of such things.
//   In:  r3 the kind, such as 11 for statistics or 13 for the changes of a map (see types/shared_things_names.h); r5 the entry
//   Out: r3 = the shared thing's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(823D1EC8, shared_thing_make_for_entry, {
    // Only the host shares something, and only in a match where it tells the others what happens
    constexpr uint32_t kSharedThings = 4248, kThingBytes = 40;
    const uint32_t kind = ctx.r3.u32, entry = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t world = Load32(kSimulation + 20);
    if (Load32(world + 8) != h3::native::simulation_world::kDistributedHost)
        return kNone;
    const uint32_t shared = Load32(world + 4) + kSharedThings, number = Call(ctx, base, shared_thing_make, shared, kind);
    if (number == kNone)
        return kNone;
    const uint32_t thing = shared + (number & 0x3FF) * kThingBytes;
    // The two know each other: the shared thing its entry, and the entry its number
    Store32(thing + 28, entry);
    Store32(TlsElement(ctx, tls::kNetworkEntities, entry, 16) + 4, Load32(thing + 16));
    return number;
})

// Turns what a player does (sticks, buttons and aim) from the form in which it is sent into the form that the game uses.
//   In:  r3 the form that is sent; r4 where to put the other one (116 bytes)
// (name unconfirmed)
H3_REPLACE_INT(823D3CF8, player_state_unpack, {
    const uint32_t from = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, player_action_clear, out);
    Store32(out, Load32(from));
    Store8(out + 4, Load8(from + 4));
    // Where the player looks, and how far the sticks are moved
    Copy(out + 12, from + 8, 8);
    Copy(out + 20, from + 16, 8);
    // Bits, which are in other places here
    const uint32_t bits = Load16(from + 24);
    uint32_t state = Load32(out + 8), more = Load16(out + 40);
    const auto Set = [](uint32_t& word, uint32_t bit, bool isSet) { word = isSet ? word | bit : word & ~bit; };
    Set(state, 0x1, (bits & 0x1) != 0);
    Set(state, 0x2, (bits & 0x2) != 0);
    Set(state, 0x800, (bits & 0x4) != 0);
    Set(state, 0x4000, (bits & 0x8) != 0);
    Set(more, 0x2, (bits & 0x20) != 0);
    Set(more, 0x1, (bits & 0x10) != 0);
    Store16(out + 40, more);
    Store16(out + 60, Load16(from + 30));
    Copy(out + 54, from + 26, 4);
    // Four more bits, each of them sent as a byte of its own
    Set(state, 0x100000, Load8(from + 32) != 0);
    Set(state, 0x200000, Load8(from + 33) != 0);
    Set(state, 0x2000000, Load8(from + 34) != 0);
    Set(state, 0x4000000, Load8(from + 35) != 0);
    Store32(out + 8, state);
    // What the player aims at: a shared thing becomes an object of this console
    Call(ctx, base, target_unpack, from + 40, out + 76);
    Store8(out + 112, Load8(from + 72));
    return ctx.r3.u32;
})

// Describes where what a player controls is and how it moves, so that this is sent to the other consoles.
//   In:  r3 the player; r4 where to put it {its number, -1, a byte, +12 where, +24 and +36 how it is turned, +48 and +60 its motion}
//   Out: r3 = 1 if there is something to send
// (name unconfirmed)
H3_REPLACE_INT(823D40F8, player_describe_motion, {
    constexpr uint32_t kPlayerBytes = 880;
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32, record = TlsElement(ctx, kPlayers, player, kPlayerBytes);
    GuestFrame frame(ctx, base, 80);
    const uint32_t monitorAt = frame.Address(0);
    Store32(monitorAt, kNone);
    const uint32_t unit = Load32(record + 40);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit), placeNumber = Load8(data + 520);
    uint32_t moved = Load32(data + 16);
    if (moved != kNone)
    {
        // The vehicle, if this one drives it
        const uint32_t vehicle = Data(ctx, moved);
        // It must be a character, a vehicle or a giant (kinds 0, 1 and 12), and +664 says who drives it
        if ((ShiftBit(uint32_t(Byte(vehicle + 154))) & 4099) == 0 || unit != Load32(vehicle + 664))
            return 0;
    }
    else
    {
        // In Forge what the monitor carries: always, or in every second tick
        moved = unit;
        if (True(Call(ctx, base, player_is_forge_monitor, player, monitorAt, 0u)) && Load32(monitorAt) != kNone)
            if (Load8(record + 764) != 0 || (Load32(TlsSlot(ctx, kGameTime) + 12) & 1) == 0)
                moved = Load32(monitorAt);
    }
    const uint32_t number = moved != kNone ? Call(ctx, base, object_get_foreign_shared_thing, moved, 1u) : kNone;
    if (number == kNone)
        return 0;
    Call(ctx, base, memory_fill, out, 0u, 72u);
    // +520 counts how often the unit was put somewhere else: a description from before that is too old
    Store32(out, number);
    Store32(out + 4, kNone);
    Store8(out + 8, placeNumber);
    Call(ctx, base, object_get_origin, moved, out + 12);
    Call(ctx, base, object_get_orientation, moved, out + 24, out + 36);
    Call(ctx, base, object_get_velocities, moved, out + 48, out + 60);
    return 1;
})

// Takes from another console where what its player controls is, if that player really controls it now.
//   In:  r3 the player; r4 the description, as above
// (name unconfirmed)
H3_REPLACE_INT(823D4260, player_apply_motion, {
    constexpr uint32_t kPlayerBytes = 880, kUnits = 4099, kIsDead = 2, kAsPlayer = 2;
    const uint32_t player = ctx.r3.u32, motion = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t monitorAt = frame.Address(0);
    if (Load32(motion + 4) == kNone)
        return ctx.r3.u32;
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, Load32(motion + 4));
    if (object == kNone)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    const auto IsUnit = [&] { return (ShiftBit(uint32_t(Byte(data + 154))) & kUnits) != 0; };
    // It is the player's own unit, or a vehicle that the player drives; or the player is a monitor in Forge
    bool isAllowed = true;
    if (!True(Call(ctx, base, player_is_forge_monitor, player, 0u, 0u)))
    {
        isAllowed = false;
        if (IsUnit())
        {
            const uint32_t driver = Load32(data + 664);
            isAllowed = (Load32(data + 380) == player && (Load32(data + 276) >> kIsDead & 1) == 0) ||
                        (driver != kNone && Load32(Data(ctx, driver) + 380) == player);
        }
    }
    // Not in the middle of a blow about which this console decides (byte +64 of the task is 0; unit_shared_become_owner sets it)
    if (IsUnit() && True(Call(ctx, base, unit_does_action, object, actions::kMeleePlayer)) && Load8(data + uint32_t(Short(data + 362)) + 64) == 0)
        isAllowed = false;
    // The description must be newer than the last time that the unit was put somewhere else
    if (const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 40); unit != kNone)
        if (Load8(Data(ctx, unit) + 520) != Load8(motion + 8))
        {
            Store32(monitorAt, kNone);
            if (!True(Call(ctx, base, player_is_forge_monitor, player, monitorAt, 0u)) || Load32(monitorAt) != object)
                isAllowed = false;
        }
    if (!isAllowed || Load32(data + 16) != kNone)
        return ctx.r3.u32;
    // How far is it from what this console thinks? Put it right, at once or little by little
    const uint32_t place = motion + 12, forward = motion + 24, up = motion + 36, speed = motion + 48, turning = motion + 60;
    const uint32_t how = Call(ctx, base, object_get_correction, object, kAsPlayer, place);
    Call(ctx, base, object_apply_motion, object, kAsPlayer, how, place, forward, up, speed, turning);
    return ctx.r3.u32;
})

// Takes the players whose console isn't in the match any more out of what is sent about players.
//   In:  r3 the players {.., +28 which consoles there are, one bit each, .., +36 their addresses, 6 bytes each, .., +136 which players}
// (name unconfirmed)
H3_REPLACE_INT(823D61A8, shared_players_remove_gone, {
    constexpr uint32_t kPlayersAt = 144, kPlayerBytes = 304, kAddressBytes = 6;  // {the name, +8 1 if it is gone, .., +16 the address}
    const uint32_t players = ctx.r3.u32;
    GuestFrame frame(ctx, base, 400);
    const uint32_t change = frame.Address(0);  // {which player, +4 the name, +12 what, .., +40 200 bytes, .., +240 72 bytes}
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        const uint32_t player = players + kPlayersAt + i * kPlayerBytes;
        if ((Load32(players + 136) >> i & 1) == 0 || Load8(player + 8) != 0)
            continue;
        const uint32_t consoles = Load32(players + 28);
        bool isThere = false;
        for (uint32_t j = 0; j < kMostPlayers && !isThere; ++j)
            isThere = (consoles >> j & 1) != 0 && AreSame(players + 36 + j * kAddressBytes, player + 16, kAddressBytes);
        if (isThere)
            continue;
        // Tell the list with an empty change (+12 = 0) that this player is gone
        Call(ctx, base, memory_fill, change + 40, 0u, 200u);
        Call(ctx, base, memory_fill, change + 240, 0u, 72u);
        Store32(change + 276, kNone);
        Store32(change + 272, kNone);
        Store32(change + 12, 0);
        Store32(change, i);
        Copy(change + 4, player, 8);
        Call(ctx, base, machine_players_apply_change, players + 136, change);
        Call(ctx, base, match_watcher_player_has_left, players, i);
    }
    // Remember which consoles were there now, with their addresses
    Store32(players + 5008, Load32(players + 28));
    Call(ctx, base, memory_copy, players + 5012, players + 36, 96u);
    Store32(players + 24, kNone);
    return ctx.r3.u32;
})
