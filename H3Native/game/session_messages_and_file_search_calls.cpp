// What a console does with the messages of a session (a new leader, a player who leaves, somebody thrown out), the tasks of the system's
// session (that is what the console's online service knows about it), and the search of the online service for the list of games nearby.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(822209D0, bits_read_text_16);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823A0ED8, address_get_machine_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9EC8, session_address_is_host);
H3_GAME_FUNCTION(823CA380, session_peer_address_set);
H3_GAME_FUNCTION(823CA4A0, session_console_state_set);
H3_GAME_FUNCTION(823CA8A0, session_remove_player_at);
H3_GAME_FUNCTION(823CAAD8, session_set_player_facts);
H3_GAME_FUNCTION(823CC510, session_row_remove);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823D0300, session_connection_is_to_host);
H3_GAME_FUNCTION(823D03A8, session_drop_console);
H3_GAME_FUNCTION(823D05B8, session_forget_what_was_told);
H3_GAME_FUNCTION(823D1400, session_host_is_lost);
H3_GAME_FUNCTION(823D15E8, session_send_to_all);
H3_GAME_FUNCTION(823D28F0, session_search_start);
H3_GAME_FUNCTION(823D2988, session_search_get_state);
H3_GAME_FUNCTION(823D2BB8, session_search_translate_results);
H3_GAME_FUNCTION(823D9518, connections_find_by_channel);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9D58, connection_is_quiet);
H3_GAME_FUNCTION(823DD230, address_is_same);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FE638, system_session_change_host);
H3_GAME_FUNCTION(82403198, found_games_initialize);
H3_GAME_FUNCTION(824032D8, found_games_get_state);
H3_GAME_FUNCTION(82403518, found_games_stop_queries);
H3_GAME_FUNCTION(82403600, found_games_add);
H3_GAME_FUNCTION(82424570, session_begin_joined);
H3_GAME_FUNCTION(82424648, session_begin_leaving);
H3_GAME_FUNCTION(824449D8, session_places_count);
H3_GAME_FUNCTION(82444C10, system_session_get_wished_places);
H3_GAME_FUNCTION(82445038, system_session_flags_to_system);
H3_GAME_FUNCTION(82445BF0, online_game_search_note_failure);
H3_GAME_FUNCTION(82445C78, online_game_search_fill_query);
H3_GAME_FUNCTION(8246FD00, user_find_with_own_account);
H3_GAME_FUNCTION(82479CE8, session_tell_thrown_out);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(826BD590, XSessionCreate);
H3_GAME_FUNCTION(826BD730, XSessionModify);
H3_GAME_FUNCTION(826BD7E8, XSessionDelete);
H3_GAME_FUNCTION(826BD898, XSessionJoinRemote);
H3_GAME_FUNCTION(826BD940, XSessionLeaveRemote);
H3_GAME_FUNCTION(826BDAC0, XSessionStart);
H3_GAME_FUNCTION(826BDB58, XSessionEnd);
H3_GAME_FUNCTION(826BE060, XSessionGetDetails);
H3_GAME_FUNCTION(826BE190, XSessionMigrateHost);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kTaskFunction = 0x824007A8;  // the function that a task of the system's session calls
    constexpr uint32_t kPropertyKind1 = 0x8273A6B4;  // the kind of the search value 1 (the kind of player)
    constexpr uint32_t kPropertyKind32 = 0x8273A730;  // the kind of the search value 32

    // The number of the connection (4,328 bytes each) that a channel is part of, or kNone if the channel isn't open for the session
    uint32_t ConnectionOf(uint32_t session, uint32_t channel)
    {
        constexpr int32_t kFirstConnection = 56, kConnectionBytes = 4328;
        // +2672 it is in use, +2681 for which sessions it is open, one bit for each
        if (Load32(channel + 2672) == 0 || (Load8(channel + 2681) & ShiftBit(Load32(session + 16))) == 0)
            return kNone;
        return uint32_t(int32_t(channel - Load32(session + 8) - kFirstConnection) / kConnectionBytes);
    }
}

// Translates an address of the system into the form of the game.
//   In:  r3 size: how many bytes the system's address has: 16 or 28
//        r4 systemAddress
//        r5 address: filled in here: +0 the address, +16 the port, +18 how many bytes it has
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824426A8, address_from_system, {
    const uint32_t size = ctx.r3.u32, systemAddress = ctx.r4.u32, address = ctx.r5.u32;
    // 28 bytes: the new kind
    if (size != 16)
    {
        if (size != 28)
        {
            // Neither the new kind nor the old one: an empty address
            Store32(address, 0);
            Store32(address + 4, 0);
            Store32(address + 8, 0);
            Store32(address + 12, 0);
            Store32(address + 16, 0);
            return 0;
        }
        // Eight parts of 16 bits, the port, and how many bytes the address has (16)
        uint32_t parts[8];
        for (uint32_t index = 0; index < 8; ++index)
            parts[index] = Load16(systemAddress + 8 + index * 2);
        const uint32_t port = Load16(systemAddress + 2);
        for (uint32_t index = 0; index < 8; ++index)
            Store16(address + index * 2, parts[index]);
        Store16(address + 16, port);
        Store16(address + 18, 16);
        return 1;
    }
    // The old kind: one number of 32 bits, the port, and how many bytes (4)
    const uint32_t port4 = Load16(systemAddress + 2);
    Store32(address, Load32(systemAddress + 4));
    Store16(address + 16, port4);
    Store16(address + 18, 4);
    return 1;
})

// The leader of a session says that it is over: closes it, or acts as if the leader were lost.
//   In:  r3 session
//        r4 address: who says it
//   Out: r3 = 1 if it was the leader
// (name unconfirmed)
H3_REPLACE_INT(82442A18, session_message_is_over, {
    constexpr uint32_t kIsJoining = 2, kSessionIsOver = 9;
    const uint32_t address = ctx.r4.u32, session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, session_address_is_host, session + 32, address)))
        return 0;
    // Was this console just about to join that leader? Then it gives up, and notes why. (The original asks twice)
    const bool isJoining = Load32(session + 424440) == kIsJoining;
    const auto IsJoiningThere = [&] { return isJoining && True(Call(ctx, base, address_is_same, address, session + 0x67A28)); };
    if (IsJoiningThere())
    {
        if (!IsJoiningThere())
            return 1;
        Store32(session + 426740, kSessionIsOver);
        Call(ctx, base, session_close, session);
        return 1;
    }
    // Otherwise the others go on without the leader
    Call(ctx, base, session_host_is_lost, session);
    return 1;
})

// The leader of a session has thrown this console out: leaves it.
//   In:  r3 session
//        r4 address: who says it
//        r5 message: +8 why
//   Out: r3 = 1 if it was the leader
// (name unconfirmed)
H3_REPLACE_INT(82442AF0, session_message_thrown_out, {
    constexpr uint32_t kIsJoining = 2, kIsThrownOut = 10;
    const uint32_t message = ctx.r5.u32, address = ctx.r4.u32, session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, session_address_is_host, session + 32, address)))
        return 0;
    // Was this console just about to join that leader? Then it gives up, and notes why. (The original asks twice)
    const bool isJoining = Load32(session + 424440) == kIsJoining;
    const auto IsJoiningThere = [&] { return isJoining && True(Call(ctx, base, address_is_same, address, session + 0x67A28)); };
    if (IsJoiningThere())
    {
        if (!IsJoiningThere())
            return 1;
        Store32(session + 426740, kIsThrownOut);
        Call(ctx, base, session_close, session);
        return 1;
    }
    // Otherwise it was a member: the game hears why, and this console leaves
    Call(ctx, base, session_tell_thrown_out, Load32(session + 20), Load32(message + 8));
    Call(ctx, base, session_leave, session, 0u);
    return 1;
})

// A console was chosen as the next leader: notes that, and tells the present leader that this is accepted.
//   In:  r3 session
//        r4 message: {the session's number, +8 the address of the chosen console, +44 its number}
//   Out: r3 = 1 if this console belongs to the session
// (name unconfirmed)
H3_REPLACE_INT(82442BD8, session_message_new_leader_chosen, {
    const uint32_t session = ctx.r3.u32, message = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMembers = 68, kFirstAddress = 72, kConsoleBytes = 280, kNextLeader = 19088, kMayLead = 19085, kMessageBytes = 46;
    constexpr uint32_t kLeaderIsAccepted = 17;
    const uint32_t chosen = SignedShort(message + 44), chosenAddress = message + 8, leader = Load32(session + 48);
    // Is there a console with this number in the session?
    const uint32_t members = Load32(session + kMembers + uint32_t(int32_t(chosen) >> 5) * 4);
    if ((members & ShiftBit(chosen & 0x1F)) == 0)
        return 0;
    // .. and has it the address that the message says?
    if (!True(Call(ctx, base, network_addresses_are_same_console, chosenAddress, session + kFirstAddress + chosen * kConsoleBytes)))
        return 0;
    // It is the present leader anyway
    if (chosen == leader)
        return 0;
    // It is this one: can it do that? Not while it leaves, and only if it may lead
    if (chosen == Load32(session + 19092) && (True(Call(ctx, base, session_is_leaving, session)) || Load8(session + kMayLead) == 0))
        return 1;
    Store32(session + kNextLeader, chosen);
    // Answer the present one: {the session's number, +8 the address of the chosen console, +44 its number}
    const uint32_t answer = frame.Address(0);
    SetToZero(answer, kMessageBytes);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), answer);
    Store16(answer + 44, Load16(message + 44));
    Call(ctx, base, memory_copy, answer + 8, chosenAddress, 36u);
    const uint32_t channel = Load32(session + (leader + 1592) * 12);
    if (channel != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), channel, 0u, uint32_t(kLeaderIsAccepted),
            uint32_t(kMessageBytes), answer);
    return 1;
})

// Another console says that it accepts the new leader: notes it, while this one hands over.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 the address of the new leader, +44 its number
//   Out: r3 = 1 if it fits
// (name unconfirmed)
H3_REPLACE_INT(82442D40, session_message_leader_accepted, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Only while this console hands over (state 8) and has named somebody (+424478)
    if (Load32(session + 424440) != 8 || Load8(session + 424478) == 0)
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t member = Call(ctx, base, session_find_peer_of, session + 32, connection);
    // Another console of the session, but not the old leader?
    if (member == kNone || member == Load32(session + 19092) || member == Load32(session + 48))
        return 0;
    const uint32_t chosenConsole = SignedShort(message + 44);
    // Does the message name the console that was chosen? Then note with a bit that this member accepts it
    if (int32_t(chosenConsole) < 0 || (ShiftBit(chosenConsole & 0x1F) & (Load32(((uint32_t(int32_t(chosenConsole) >> 5) + 17) << 2)
        + session))) == 0 || chosenConsole != Load32(session + 424472))
        return 0;
    const uint32_t isSame = Call(ctx, base, network_addresses_are_same_console, message + 8,
        chosenConsole * 280 + session + 72);
    if (True(isSame))
    {
        Store32(session + 424484, ShiftBit(member) | Load32(session + 424484));
        return 1;
    }
    return 0;
})

// A console says that it leads the session now: follows it, if that is possible, and tells it to all others when this one had led.
//   In:  r3 session
//        r4 address: who says it
//        r5 message: +8 how the system's session is reached now
//   Out: r3 = 1 if it is the leader
// (name unconfirmed)
H3_REPLACE_INT(82442E58, session_message_new_leader, {
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kState = 424440, kIsMade = 10, kHandsOver = 8, kLeaves = 5, kConsoleBytes = 280;
    constexpr uint32_t kLeaderIsNew = 20, kIsAccepted = 21;  // kinds of messages
    const uint32_t members = session + 32, newLeader = Call(ctx, base, session_find_console_by_address, members, address);
    const auto LeadersChannel = [&] { return Load32(session + 19104 + Load32(session + 48) * 12); };
    const auto MayFollow = [&]
    {
        // While the session is being put together, always
        const uint32_t state = Load32(session + kState);
        if (state == kIsMade)
            return true;
        if (state < 4 || state > kIsMade || newLeader == Load32(session + 48))
            return false;
        // If it isn't the one that was announced: only if the connection with the present leader is closed, or if it isn't new any more and
        // packets went over it a short time ago. (Why just then isn't known)
        if (newLeader == Load32(session + 19088))
            return true;
        return !True(Call(ctx, base, session_is_host, session)) && !True(Call(ctx, base, connection_is_quiet, Load32(session + 8), 0u,
            LeadersChannel()));
    };
    // Somebody else of this session?
    if (newLeader != kNone && newLeader != Load32(session + 19092) && MayFollow())
    {
        const bool hadLed = True(Call(ctx, base, session_is_host, session));
        bool wasHandingOver = false;
        if (hadLed)
        {
            // Tell it to all: {the number of the session, +8 to +10 (bytes) all is well, +12 the address of the new leader}
            const uint32_t message20 = frame.Address(16);
            SetToZero(message20, 48);
            Call(ctx, base, system_session_get_id, Load32(session + 426736), message20);
            for (uint32_t i = 8; i <= 10; ++i)
                Store8(message20 + i, 1);
            Call(ctx, base, memory_copy, message20 + 12, session + 72 + newLeader * kConsoleBytes, 36u);
            Call(ctx, base, session_send_to_all, session, 0u, kLeaderIsNew, 48u, message20);
            wasHandingOver = Load32(session + kState) == kHandsOver && Load8(session + 424448) != 0;
        }
        // From now on it is the leader
        Store32(session + 48, newLeader);
        Store8(session + 19084, 0);
        Store32(session + 19088, kNone);
        if (hadLed)
            Call(ctx, base, session_forget_what_was_told, session, 0u);
        // The system's session follows as well
        Call(ctx, base, system_session_change_host, Load32(session + 426736), message + 8);
        // It goes on as a member; if it was about to leave or to hand over, it leaves
        if (Load32(session + kState) != kLeaves && !wasHandingOver)
            Call(ctx, base, session_begin_joined, session);
        else
            Call(ctx, base, session_begin_leaving, session);
        Store32(session + 424448, 1);
        return 1;
    }
    // Was it the leader already? Then tell it that this console accepts it
    if (!True(Call(ctx, base, session_address_is_host, members, address)))
        return 0;
    const uint32_t answer = frame.Address(0), systemSession = Load32(session + 426736);
    SetToZero(answer, 8);
    Call(ctx, base, system_session_get_id, systemSession, answer);
    if (const uint32_t channel = LeadersChannel(); channel != kNone)
        Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), channel, 0u, kIsAccepted, 8u, answer);
    return 1;
})

// Another console wants no connection with this one for a session: leaves the session if it was the leader.
//   In:  r3 session
//        r4 channel: from where it came
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82443110, session_message_connection_refused, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsJoining = 2, kFirstRunning = 4, kLastRunning = 9;
    const uint32_t member = Call(ctx, base, session_find_peer_of, session + 32, ConnectionOf(session, channel));
    const uint32_t state = Load32(session + 424440);
    if (state >= kFirstRunning && state <= kLastRunning)
    {
        // Another console led it, and it was that one: the session has no leader any more
        if (!True(Call(ctx, base, session_is_host, session)) && member == Load32(session + 48))
            Call(ctx, base, session_host_is_lost, session);
    }
    // This console was only joining: give up
    else if (state == kIsJoining && member == Load32(session + 48))
        Call(ctx, base, session_leave, session, 0u);
    return 1;
})

// A console of the session says that it is connected with the new leader, which is this one: notes it.
//   In:  r3 session
//        r4 channel: from where it came
//   Out: r3 = 1 if it is a console of the session
// (name unconfirmed)
H3_REPLACE_INT(82443220, session_message_member_is_there, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Only while a new leader gathers the session again (state 9)
    if (Load32(session + 424440) != 9)
        return 0;
    const uint32_t connection = ConnectionOf(session, channel);
    const uint32_t member = Call(ctx, base, session_find_peer_of, session + 32, connection);
    // Another console of the session, but not the old leader: one bit says that it is there. It gets messages again
    if (member == kNone || member == Load32(session + 19092) || member == Load32(session + 48))
        return 0;
    Store32(session + 424472, ShiftBit(member) | Load32(session + 424472));
    Store8(member * 12 + session + 19100, 0);
    return 1;
})

// A console doesn't accept this one as the new leader: notes it, or tells it who leads.
//   In:  r3 session
//        r4 channel: from where it came
//   Out: r3 = 1 if it was dealt with
// (name unconfirmed)
H3_REPLACE_INT(82443310, session_message_new_leader_refused, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32;
    constexpr uint32_t kConsoleBytes = 280, kLinkBytes = 12;
    constexpr uint32_t kLeaderIsNew = 20, kMessageBytes = 48, kAddressBytes = 36;  // a kind of message, and its size
    GuestFrame frame(ctx, base, 96);
    const uint32_t connection = ConnectionOf(session, channel);
    const uint32_t member = Call(ctx, base, session_find_peer_of, session + 32, connection);
    const auto IsHost = [&] { return True(Call(ctx, base, session_is_host, session)); };
    // This one leads, and it is another member: that one gets the session's messages again (+19100 is 1 while its connection is broken)
    if (IsHost() && member != kNone && member != Load32(session + 19092))
    {
        Store8(session + 19100 + member * kLinkBytes, 0);
        return 1;
    }
    if (IsHost() || connection == kNone)
        return 0;
    // This one doesn't lead: tell who does {the number of the session, +8 (byte) 1, +9 (byte) whether the other is a member, +10 (byte) whether
    // the leader is known, +12 the leader's address}
    const uint32_t message = frame.Address(0);
    SetToZero(message, kMessageBytes);
    Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
    Store8(message + 8, 1);
    const uint32_t state = Load32(session + 424440);
    Store8(message + 9, member != kNone);
    if (state >= 4 && state < 10)
    {
        const uint32_t leader = Load32(session + 48);
        Store8(message + 10, 1);
        Call(ctx, base, memory_copy, message + 12, session + 72 + leader * kConsoleBytes, uint32_t(kAddressBytes));
    }
    Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, uint32_t(kLeaderIsNew), uint32_t(kMessageBytes),
        message);
    return 1;
})

// A console refuses in the election of a new leader: it is no candidate any more.
//   In:  r3 session
//        r4 address: who says it
//   Out: r3 = 1 if it is a candidate
// (name unconfirmed)
H3_REPLACE_INT(82443C88, session_message_election_refused, {
    const uint32_t session = ctx.r3.u32, address = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // The election: {.., +8 which one this console is, .., +48 how many candidates, +52 their addresses, 36 bytes each, .., +632 with whom each of
    // them is
    // connected, one bit for each, .., +696 who hasn't answered yet, +700 who has}
    constexpr uint32_t kElection = 0x67A00, kOwn = 8, kCount = 48, kAddresses = 52, kAddressBytes = 36, kLinks = 632, kIsOpen = 696,
        kHasAnswered = 700;
    // The number of the session, with which addresses are translated
    const uint32_t systemSession = Load32(session + 426736), systemOffset = systemSession * 1592, address_ = frame.Address(16);
    if (systemSession == kNone || ((Load32(kSystemSessionFlags + systemOffset) >> 4) & 1) == 0)
        return 0;
    if (!True(Call(ctx, base, address_get_machine_address, address, Load32(kSystemSessionUser + systemOffset), address_)))
        return 0;
    const uint32_t election = session + kElection;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(election + kCount)); ++i)
    {
        if (!True(Call(ctx, base, network_addresses_are_same_console, address_, election + kAddresses + i * kAddressBytes)))
            continue;
        // This console itself: that can't be right
        const uint32_t own = Load32(election + kOwn), bit = ShiftBit(i);
        if (i == own)
            return 0;
        Store32(election + kHasAnswered, Load32(election + kHasAnswered) | bit);
        Store32(election + kIsOpen, Load32(election + kIsOpen) & ~bit);
        // It is connected with nobody, and this console isn't connected with it
        const uint32_t ownLinks = election + kLinks + own * 4;
        Store32(election + kLinks + i * 4, 0);
        Store32(ownLinks, Load32(ownLinks) & ~bit);
        return 1;
    }
    return 0;
})

// A console of the session tells its own facts to the leader, which is this one: writes them down.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 its address, +48 its facts
//   Out: r3 = 1 if it is a console of the session
// (name unconfirmed)
H3_REPLACE_INT(82443DC8, session_message_console_facts, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only the leader writes it down
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t members = session + 32;
    // Which console is it? Only another one, not this one itself
    const uint32_t member = Call(ctx, base, session_find_peer_of, members, connection);
    if (member == kNone || member == Load32(session + 19092))
        return 0;
    const uint32_t memberOffset = member * 280;
    // It is fully there now
    if (Load32(memberOffset + session + 108) == 6)
    {
        Store32(memberOffset + members + 76, 7);
        const uint32_t changeCount = Load32(session + 19096);
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, changeCount + 1);
    }
    Call(ctx, base, session_peer_address_set, members, member, message + 8);
    Call(ctx, base, session_console_state_set, members, member, message + 48);
    return 1;
})

// The one who leads the group passes that on to another console: notes it and tells it to all.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 the address of the new one
//   Out: r3 = 1 if that is possible
// (name unconfirmed)
H3_REPLACE_INT(82443ED0, session_message_pass_group_lead, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only the leader of the session does it
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t members = session + 32;
    const uint32_t member = Call(ctx, base, session_find_peer_of, members, connection);
    const uint32_t newLeader = Call(ctx, base, session_find_console_by_secure_address, members, message + 8);
    const uint32_t groupLeader = Load32(session + 44);
    // Only the one who has it can do that
    if (member != groupLeader || member == Load32(session + 19092) || newLeader == kNone)
        return 0;
    // Something new: the list has changed, so that all are told (+40 and +19096 count the changes)
    if (groupLeader == newLeader)
        return 1;
    const uint32_t changeCount = Load32(session + 40);
    const uint32_t changeCount2 = Load32(session + 19096);
    Store32(session + 44, newLeader);
    Store32(session + 40, changeCount + 1);
    Store32(session + 19096, changeCount2 + 1);
    return 1;
})

// The one who leads the group throws a console out of the session: does that.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 why, +12 the address of the console
//   Out: r3 = 1 if that is possible
// (name unconfirmed)
H3_REPLACE_INT(82443FC0, session_message_throw_out, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only the leader of the session does it
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t members = session + 32;
    const uint32_t member = Call(ctx, base, session_find_peer_of, members, connection);
    const uint32_t console = Call(ctx, base, session_find_console_by_secure_address, members, message + 12);
    // Only the one who leads the group may throw somebody out, and nobody can throw out themselves
    if (member != Load32(session + 44))
        return 0;
    const uint32_t ownConsole = Load32(session + 19092);
    if (member == ownConsole || console == kNone || console == member)
        return 0;
    // This one itself: leaves
    if (console == ownConsole)
    {
        Call(ctx, base, session_tell_thrown_out, Load32(session + 20), Load32(message + 8));
        Call(ctx, base, session_leave, session, 0u);
        return 1;
    }
    Call(ctx, base, session_drop_console, session, console, Load32(message + 8));
    return 1;
})

// The leader of the session doesn't take a player: takes the player out of the wishes and out of the session.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 the number of the player, 8 bytes, +16 which controller, +20 why
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82444260, session_message_player_refused, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only if the leader says it
    if (state < 4 || state >= 10 || !True(Call(ctx, base, session_connection_is_to_host, session, channel)))
        return 1;
    // Is it still the same player at this controller? Then note why
    const uint32_t playerId = message + 8, wish = session + 0x68338 + Load32(message + 16) * 16;
    if (CompareBytes(playerId, wish, 8) == 0)
        Store32(wish + 8, Load32(message + 20));
    Call(ctx, base, session_row_remove, session + 32, playerId);
    return 1;
})

// A console of the session says that one of its players leaves: takes the player out.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 which controller
//   Out: r3 = 1 if there is such a player
// (name unconfirmed)
H3_REPLACE_INT(82444340, session_message_remove_player, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only the leader changes the list
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t members = session + 32;
    const uint32_t member = Call(ctx, base, session_find_peer_of, members, connection);
    if (member == kNone || member == Load32(session + 19092))
        return 0;
    const uint32_t controller = Load32(message + 8);
    // One of four controllers
    if (int32_t(controller) < 0 || int32_t(controller) >= 4)
        return 0;
    // Each console has a list of the players at its controllers
    const uint32_t player = Load32(((member * 70 + controller + 83) << 2) + session);
    if (player != kNone)
    {
        Call(ctx, base, session_remove_player_at, members, player);
        return 1;
    }
    return 0;
})

// A console of the session tells the facts of one of its players: writes them down.
//   In:  r3 session
//        r4 channel: from where it came
//        r5 message: +8 which of its four controllers, +12 and +16 two numbers of the player, +24 the facts (200 bytes), +224 the settings for the
//        voice
//   Out: r3 = 1 if there is such a player
// (name unconfirmed)
H3_REPLACE_INT(82444428, session_message_player_facts, {
    const uint32_t session = ctx.r3.u32, channel = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = Load32(session + 424440);
    // Only in a session (states 4 to 9), and only the leader changes the list
    if (state < 4 || state >= 10)
        return 0;
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    if (!True(isHost))
        return 0;
    const uint32_t connection = Call(ctx, base, connections_find_by_channel, Load32(session + 8), Load32(session + 16), channel);
    const uint32_t members = session + 32;
    const uint32_t member = Call(ctx, base, session_find_peer_of, members, connection);
    if (member == kNone || member == Load32(session + 19092))
        return 0;
    const uint32_t controller = Load32(message + 8);
    // One of four controllers
    if (int32_t(controller) < 0 || int32_t(controller) >= 4)
        return 0;
    // Each console has a list of the players at its controllers
    const uint32_t player = Load32(((member * 70 + controller + 83) << 2) + session);
    if (player != kNone)
    {
        Call(ctx, base, session_set_player_facts, members, player, Load32(message + 12), Load32(message + 16), message + 24,
            Load32(message + 224));
        return 1;
    }
    return 0;
})

// Writes a block of 128 bytes with its number into a packet, and with the first one how much there is in all.
//   In:  r3 stream: the packet
//        r4 block: +0 its number, +4 the bytes, +132 how many blocks there are, +136 how many bytes, +140 their check sum
// (name unconfirmed)
H3_REPLACE_INT(82444520, numbered_block_write, {
    const uint32_t stream = ctx.r3.u32, block = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, Load32(block), 9u);
    Call(ctx, base, bitstream_write_memory, stream, block + 4, 1024u);
    // Only the first one tells how much there is
    if (Load32(block) != 0)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(block + 132), 9u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(block + 136), 16u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(block + 140), 32u);
    return stream;
})

// Reads a block of 128 bytes with its number from a packet, and with the first one how much there is in all.
//   In:  r3 stream: the packet
//        r4 block: filled in here: +0 its number, +4 the bytes, +132 how many blocks there are, +136 how many bytes, +140 their
//        check sum
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(82444590, numbered_block_read, {
    const uint32_t stream = ctx.r3.u32, block = ctx.r4.u32;
    constexpr uint32_t kBytes = 4, kBlockBytes = 128, kBlockCount = 132, kByteCount = 136, kChecksum = 140;
    GuestFrame frame(ctx, base, 32);
    Store32(block, Call(ctx, base, bitstream_read_bits, stream, 9u));
    Call(ctx, base, bitstream_read_raw, stream, block + kBytes, kBlockBytes * 8);
    // The first block also says how much there is in all
    if (Load32(block) == 0)
    {
        Store32(block + kBlockCount, Call(ctx, base, bitstream_read_bits, stream, 9u));
        Store32(block + kByteCount, Call(ctx, base, bitstream_read_bits, stream, 16u));
        Store32(block + kChecksum, Call(ctx, base, bitstream_read_bits, stream, 32u));
    }
    const int32_t number = int32_t(Load32(block));
    const bool makesSense = number > 0 || (number == 0 && int32_t(Load32(block + kBlockCount)) > 0 && int32_t(Load32(block + kByteCount)) > 0);
    return makesSense && !IsBroken(stream) ? 1 : 0;
})

// Reads a message with a name and a text from a packet.
//   In:  r3 stream: the packet
//        r4 message: filled in here: +0 the kind, +4 and +8 two numbers, +12 a small one, +16 the name, up to 256 letters, +272 the
//          text, up to 128 letters, +528 a controller, +532 a last number
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(824448A8, text_message_read, {
    constexpr uint32_t kNameLetters = 256, kTextLetters = 128;
    const uint32_t message = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(message, Call(ctx, base, bitstream_read_bits, stream, 4u));
    Store32(message + 4, Call(ctx, base, bitstream_read_bits, stream, 32u));
    Store32(message + 8, Call(ctx, base, bitstream_read_bits, stream, 32u));
    Store32(message + 12, Call(ctx, base, bitstream_read_bits, stream, 2u));
    // The name, letter by letter, up to the 0 that ends it
    uint32_t length = 0;
    for (; length < kNameLetters; ++length)
    {
        const uint32_t letter = Call(ctx, base, bitstream_read_bits, stream, 8u);
        Store8(message + 16 + length, letter);
        if (uint8_t(letter) == 0)
            break;
    }
    // It has no end: the packet is broken
    if (length == kNameLetters)
    {
        Store8(message + 271, 0);
        Store8(stream + 20, 1);
    }
    // The text, and the controller. -1 stands for "none", so one was added
    Call(ctx, base, bits_read_text_16, stream, 0u, message + 272, kTextLetters);
    Store32(message + 528, Call(ctx, base, bitstream_read_bits, stream, 3u) - 1);
    Store32(message + 532, Call(ctx, base, bitstream_read_bits, stream, 32u));
    // Was something read past the end of the packet (+24 bits read, +8 its bytes), or has it been broken before?
    return IsBroken(stream) ? 0 : 1;
})

// Works out how many places of each kind the system's session must have for the players of a session: places for everybody (open ones), and
// places that are kept for the group and its friends.
//   In:  r3 session: +96 its 16 players, 16 bytes each {bits, .., +8 the player's number}
//        r4 keptPlaces: how many places are kept
//        r5 openPlaces: how many are open
//        r6 keptAt: the number of kept places goes here
//        r7 openAt: the number of open places goes here
// (name unconfirmed)
H3_REPLACE_INT(824449D8, session_places_count, {
    enum : uint32_t { kIsUsed = 1, kIsKept = 2, kIsOnline = 4 };
    constexpr uint32_t kPlaces = 16;
    const uint32_t openAt = ctx.r7.u32, keptAt = ctx.r6.u32, openPlaces = ctx.r5.u32, keptPlaces = ctx.r4.u32, session = ctx.r3.u32;
    const auto Flags = [&](uint32_t player) { return Load16(session + 96 + player * 16); };
    // How many players have a place of each kind?
    uint32_t openTaken = 0, keptTaken = 0;
    for (uint32_t i = 0; i < kPlaces; ++i)
        if (const uint32_t flags = Flags(i); (flags & kIsUsed) != 0)
            ((flags & kIsKept) != 0 ? keptTaken : openTaken) += 1;
    // What is still free of one kind gets less by the players on the other kind of place, too, but never less than 0
    const auto Rest = [](uint32_t places, uint32_t taken) { return uint32_t(std::max(int32_t(places - taken), 0)); };
    uint32_t kept = Rest(Rest(keptPlaces, keptTaken), openTaken) + keptTaken;
    uint32_t open = Rest(Rest(openPlaces, openTaken), keptTaken) + openTaken;
    // Players who may not play online don't take part in the system's session, so they need no place there
    for (uint32_t i = 0; i < kPlaces; ++i)
        if (const uint32_t flags = Flags(i); (flags & (kIsUsed | kIsOnline)) == kIsUsed)
            ((flags & kIsKept) != 0 ? kept : open) -= 1;
    Store32(keptAt, kept);
    Store32(openAt, open);
    return ctx.r3.u32;
})

// Works out how many places the system's session must have, so that all who are there and all who are to come have one.
//   In:  r3 wished: how the session shall be {.., +4 its flags (2 bytes), +8 open places, +12 kept places, .., +88 the system's handle for it}
//        r4 present: the same, as it is now
//        r5 keptAt: the number of kept places goes here
//        r6 openAt: the number of open places goes here
//   Out: r3 = the flags of the session
// (name unconfirmed)
H3_REPLACE_INT(82444C10, system_session_get_wished_places, {
    constexpr uint32_t kDetailsBytes = 640, kFriendsOnly = 2048;
    const uint32_t openAt = ctx.r6.u32, keptAt = ctx.r5.u32, present = ctx.r4.u32, wished = ctx.r3.u32;
    GuestFrame frame(ctx, base, 752);
    const uint32_t wishedKept = frame.Address(0), presentOpen = frame.Address(4), presentKept = frame.Address(8),
        wishedOpen = frame.Address(12), sizeAt = frame.Address(16), details = frame.Address(32);
    const uint32_t openPlaces = Load32(wished + 8), keptPlaces = Load32(wished + 12);
    Call(ctx, base, session_places_count, wished, keptPlaces, openPlaces, wishedKept, wishedOpen);
    Call(ctx, base, session_places_count, present, keptPlaces, openPlaces, presentKept, presentOpen);
    // What the system itself says: {.., +12 the flags, .., +36 how many players, .., +124 where they are: {.., +12 bit 0: on a kept place}}
    const uint32_t handle = Load32(present + 88);
    uint32_t flags = 0;
    int32_t openTaken = 0, keptTaken = 0;
    Store32(sizeAt, kDetailsBytes);
    if (handle != 0 && handle != kNone && Call(ctx, base, XSessionGetDetails, handle, sizeAt, details, 0u) == 0)
    {
        const uint32_t players = Load32(details + 124), playerCount = Load32(details + 36);
        for (uint32_t i = 0; i < playerCount; ++i)
            ((Load32(players + i * 16 + 12) & 1) != 0 ? keptTaken : openTaken) += 1;
        flags = Load32(details + 12);
    }
    // Enough for what is wished, for what is there and for who is there; and those that are new come on top of it, so that they can join
    // before the others are gone
    const auto Places = [](uint32_t wishedAt, uint32_t presentAt, int32_t taken) {
        const int32_t wishedNow = int32_t(Load32(wishedAt)), presentNow = int32_t(Load32(presentAt));
        return uint32_t(std::max({wishedNow, presentNow, taken}) + std::max(wishedNow - presentNow, 0));
    };
    Store32(keptAt, Places(wishedKept, presentKept, keptTaken));
    Store32(openAt, Places(wishedOpen, presentOpen, openTaken));
    // Of the flags only one can change: whether nobody but friends may join
    return ((Load16(wished + 4) >> 9) & 1) != 0 ? flags | kFriendsOnly : flags & ~kFriendsOnly;
})

// Begins a task of the system's session: makes it, closes it, changes its places, adds or removes players, and so on.
//   In:  r3 task: +8 what is to be done, 0 to 7, +12 the session
//        r4 overlapped: where the system notes that it has finished
//        r5 and r6 are only handed on
//   Out: r3 = the answer of the system: 0 it is done, 997 it is under way, or an error
// (name unconfirmed)
H3_REPLACE_INT(82444D78, system_session_task_begin, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    enum Task : uint32_t
    {
        kMake = 0,
        kEnd = 1,
        kChangeLeader = 2,
        kChangePlaces = 3,
        kAddPlayers = 4,
        kRemovePlayers = 5,
        kBeginMatch = 6,
        kEndMatch = 7
    };
    constexpr uint32_t kGeneralError = 0x80004005, kUserBytes = 2512, kNoUserHere = 254;
    const uint32_t open = frame.Address(0), kept = frame.Address(4), kindOfTask = Load32(task + 8);
    // There is no such task; the answer is only left over
    if (kindOfTask > kEndMatch)
        return Load32(kept);
    // {which controller, +4 flags, +8 open places, +12 kept places, +16 .., +80 .., +88 the system's number for it}
    const uint32_t session = Load32(task + 12), handle = session + 88;
    switch (kindOfTask)
    {
    case kMake:
    {
        // Somebody must have signed in at this controller
        if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + Load32(session) * kUserBytes)))
            return kGeneralError;
        const uint32_t flags = Call(ctx, base, system_session_flags_to_system, uint32_t(Load16(session + 4)) & Load16(task + 40));
        return Call(ctx, base, XSessionCreate, flags, Load32(session), Load32(session + 8), Load32(session + 12), session + 80, session + 16,
            overlapped, handle);
    }
    case kEnd:
        return Call(ctx, base, XSessionDelete, Load32(handle), overlapped);
    case kChangeLeader:
    {
        // Either a user of this console leads now, or somebody at another one
        const uint32_t user = Load8(task + 42) != 0 ? Load32(session) : kNoUserHere;
        return Call(ctx, base, XSessionMigrateHost, Load32(handle), user, Load32(task + 44), overlapped);
    }
    case kChangePlaces:
    {
        const uint32_t flags = Call(ctx, base, system_session_get_wished_places, Load32(task + 16), Load32(task + 20), open, kept);
        return Call(ctx, base, XSessionModify, Load32(handle), flags, Load32(kept), Load32(open), overlapped);
    }
    case kAddPlayers:
        return Call(ctx, base, XSessionJoinRemote, Load32(handle), Load32(task + 48), task + 56, task + 184, overlapped);
    case kRemovePlayers:
        return Call(ctx, base, XSessionLeaveRemote, Load32(handle), Load32(task + 48), task + 56, overlapped);
    case kBeginMatch:
        return Call(ctx, base, XSessionStart, Load32(handle), 0u, overlapped);
    default:
        return Call(ctx, base, XSessionEnd, Load32(handle), overlapped);
    }
})

// Begins a task that takes players out of the system's session.
//   In:  r3 task
//        r4 callback: who is told when it has ended
//        r6 details: the session
//        r7 playerIds: the numbers of the players, 8 bytes each
//        r8 areMeant: for each of them 1 if this one is meant
//        r9 count: how many there are
// (name unconfirmed)
H3_REPLACE_INT(82444F58, system_session_task_remove_players, {
    constexpr uint32_t kRemovePlayers = 5;
    const uint32_t count = ctx.r9.u32, areMeant = ctx.r8.u32, playerIds = ctx.r7.u32, details = ctx.r6.u32, callback = ctx.r4.u32, task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(task + 12, details);
    Store32(task + 8, kRemovePlayers);
    Store32(task + 24, callback);
    Store32(task + 28, kTaskFunction);
    Store8(task + 32, 0);
    Store32(task + 36, 0);
    // Copy the numbers of those who are meant
    uint32_t meantCount = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (Load8(areMeant + i) != 0)
            Store64(task + 56 + meantCount++ * 8, Load64(playerIds + i * 8));
    Store32(task + 48, meantCount);
    // Nobody: it is done already. Function +24 of the task tells the one who waits
    if (meantCount == 0)
    {
        Store8(task + 32, 1);
        return CallMethod(ctx, base, task, 24);
    }
    // Otherwise it waits in the list of tasks for its turn. No room there: it ends without having done anything
    if (True(Call(ctx, base, shared_places_add, task)))
        return ctx.r3.u32;
    return CallMethod(ctx, base, task, 24);
})

// Translates the flags of a session into those that the console's system has for it.
//   In:  r3 flags
//   Out: r3 = the flags of the system
// (name unconfirmed)
H3_REPLACE_INT(82445038, system_session_flags_to_system, {
    // Bits 0 to 5 are the same: it has a leader, friends see it, it counts for statistics, searches find it, it is ranked, and the consoles
    // are connected with each other. Bits 6 to 9 lie two places higher at the system: no invitations, friends can't join by themselves,
    // nobody comes in during a match, only friends come in
    const uint32_t flags = ctx.r3.u32;
    return (flags & 0x3F) | (flags & 0x3C0) << 2;
})

// Writes into a task of the system's session which players it is about, and which of them get a place that is kept.
//   In:  r3 task
//        r4 count: how many there are
//        r5 playerIds: the numbers of the players, 8 bytes each
//        r6 areMeant: for each of them 1 if this one is meant
//        r7 areKept: for each of them 1 if the place is a kept one; or 0 if that doesn't matter
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82445108, system_session_task_set_players, {
    const uint32_t areKept = ctx.r7.u32, areMeant = ctx.r6.u32, playerIds = ctx.r5.u32, count = ctx.r4.u32, task = ctx.r3.u32;
    // Of those who are meant: +56 the numbers, 8 bytes each, and +184 which kind of place they get, 4 bytes each
    uint32_t meantCount = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        if (Load8(areMeant + i) == 0)
            continue;
        Store64(task + 56 + meantCount * 8, Load64(playerIds + i * 8));
        if (areKept != 0)
            Store32(task + 184 + meantCount * 4, Load8(areKept + i));
        ++meantCount;
    }
    Store32(task + 48, meantCount);
    return ctx.r3.u32;
})

// Begins a search for games at the online service, for the page with the list of games nearby.
//   In:  r3 search: {bits, +4 what is searched, .., +16 the round, .., +48 the rounds, 736 bytes each}
//        r4 user: who asks
//        r5 flags: what is searched, one bit for each wish
//        r7 party: the group that wants to play, for the list of found games
//   Out: r3 = 1 if it has begun, 0 if there is no memory for the list
// (name unconfirmed)
H3_REPLACE_INT(82445380, online_game_search_begin, {
    const uint32_t search = ctx.r3.u32, user = ctx.r4.u32, flags = ctx.r5.u32, party = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    Store8(search, 0);
    Store32(search + 4, 0);
    // (nobody looks at the answer: the user comes from the caller)
    Call(ctx, base, user_find_with_own_account);
    Store32(search + 12, 0);
    Store32(search + 20, 0);
    Store32(search + 24, 0);
    Store32(search + 36, 0);
    Store32(search + 28, 0);
    Store32(search + 16, kNone);
    Store32(search + 32, 0);
    // Nothing found so far
    Call(ctx, base, memory_fill, search + 48, 0u, 0x2E00u);
    Store32(search + 40, 0);
    Store32(search + 44, 0);
    Store32(search + 11824, 0);
    Store32(search + 11828, 0);
    Store32(search + 8, user);
    // What time is it? (The game can hold its clock)
    const uint32_t time = Now(ctx, base);
    // When it began, and what is searched. Bit 1 (it is over) goes away
    const uint32_t flagsNow = Load8(search);
    Store32(search + 40, time);
    Store32(search + 4, flags);
    Store8(search, flagsNow & 0xFD);
    const uint32_t isGood = Call(ctx, base, found_games_initialize, kFoundGames, 0u, 0u, party);
    const uint32_t flagsAfter = Load8(search);
    // Bit 0: it works, bit 5: it doesn't
    if (True(isGood))
    {
        Store8(search, flagsAfter | 1);
        return (flagsAfter | 1) & 1;
    }
    Store8(search, flagsAfter | 32);
    return (flagsAfter | 32) & 1;
})

// Looks whether the online service has answered. Puts the games that it has found into the list, so that each of them is asked how good the
// connection is, or notes that it has failed.
//   In:  r3 search
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82445560, online_game_search_take_results, {
    constexpr uint32_t kTextUNKNOWN = 0x8203B9FC, kRoundBytes = 736, kFoundBytes = 240, kNameLetters = 16;
    enum : uint32_t { kNoSearch = 0, kRuns = 1, kHasFailed = 3 };          // states of the search service
    enum : uint32_t { kIsAsking = 4, kHasGames = 16 };                     // bits of the search
    enum : uint32_t { kGameWaits = 4, kGameIsBad = 5 };                    // states of a found game
    const uint32_t search = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 12128);
    const uint32_t owner = frame.Address(0), stateAt = frame.Address(16), found = frame.Address(32), games = found + 8;
    const auto Round = [&] { return search + Load32(search + 16) * kRoundBytes; };
    const uint32_t state = Call(ctx, base, session_search_get_state);
    bool hasFailed = state == kNoSearch || state == kHasFailed;
    if (!hasFailed && state != kRuns)
    {
        // The answer has come: a list of 50 games at most {how many, +8 the games}
        Store32(found, 0);
        Call(ctx, base, memory_fill, games, 0u, 12000u);
        hasFailed = !True(Call(ctx, base, session_search_translate_results, Load32(kSessionSearch) + 8, found));
        if (!hasFailed)
        {
            // Note for the round how many there are and when they came, and for the search when it was, and how many it has got in all
            Store8(search, Load8(search) | kHasGames);
            Store32(Round() + 52, Load32(found));
            Store32(Round() + 60, Now(ctx, base));
            Store32(search + 44, Now(ctx, base));
            Store32(search + 28, Load32(search + 28) + Load32(found));
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(found)); ++i)
            {
                // The name of the owner, in plain letters: a question mark stands for all that are not among the usual 127
                const uint32_t game = games + i * kFoundBytes;
                Call(ctx, base, csstrncpy, owner, kTextUNKNOWN, kNameLetters);
                Store8(owner + kNameLetters - 1, 0);
                for (uint32_t j = 0; j < kNameLetters; ++j)
                {
                    const uint32_t letter = Load16(game + j * 2);
                    Store8(owner + j, j == kNameLetters - 1 ? 0 : letter <= 127 ? letter : '?');
                    if (letter == 0)
                        break;
                }
                // The console's own game is left out
                if (!True(Call(ctx, base, network_addresses_are_same_console, kTransportAddress, game + 72)))
                    Call(ctx, base, found_games_add, kFoundGames, owner, game + 64);
            }
            // How many of all found games are bad, and how many wait for something?
            const uint32_t gameCount = Load32(kFoundGameCount);
            uint32_t badCount = 0, waitingCount = 0;
            for (uint32_t i = 0; int32_t(i) < int32_t(gameCount); ++i)
            {
                Call(ctx, base, found_games_get_state, kFoundGames, i, stateAt);
                const uint32_t gameState = Load32(stateAt);
                badCount += gameState == kGameIsBad ? 1 : 0;
                waitingCount += gameState == kGameWaits ? 1 : 0;
            }
            // There is no good one among them: forget which ones were bad, so that they get another chance
            if (badCount != 0 && badCount + waitingCount == gameCount)
            {
                const uint32_t bytes = Load32(kBadGameRoom), numbers = Load32(kBadGameNumbers);
                Store32(kBadGameCount, 0);
                Call(ctx, base, memory_fill, numbers, 0u, bytes);
            }
        }
    }
    if (hasFailed)
        Call(ctx, base, online_game_search_note_failure, search);
    if (state != kRuns)
        Store8(search, Load8(search) & ~kIsAsking);
    return ctx.r3.u32;
})

// Counts for the present round in which state the found games are, and why some are bad or have to wait.
//   In:  r3 search
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82445820, online_game_search_count_states, {
    constexpr uint32_t kRoundBytes = 736, kGameBytes = 5224, kHasGames = 16;
    enum : uint32_t { kNotAsked = 1, kIsMeasured = 2, kHasAnswered = 3, kWaits = 4 };  // states of a found game; 5 is a bad one
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t stateAt = frame.Address(0), whyBadAt = frame.Address(4), waitsForAt = frame.Address(8);
    const uint32_t round = search + Load32(search + 16) * kRoundBytes, gameCount = Load32(kFoundGameCount);
    const auto CountUp = [](uint32_t at) { Store32(at, Load32(at) + 1); };
    // All counts of the round begin with 0. (The 12 reasons at +144 are forgotten here: the original empties those at +92 twice)
    Store32(search + 32, 0);
    for (const uint32_t at : {76u, 80u, 84u, 88u, 140u})
        Store32(round + at, 0);
    SetToZero(round + 92, 48);
    for (uint32_t i = 0; int32_t(i) < int32_t(gameCount); ++i)
    {
        // Has it answered at least one of the two questions?
        const uint32_t game = Load32(kFoundGameEntries) + i * kGameBytes;
        if (Load8(game + 92) != 0 || Load8(game + 93) != 0)
            CountUp(search + 32);
        Call(ctx, base, found_games_get_state, kFoundGames, i, stateAt);
        switch (Load32(stateAt))
        {
        case kNotAsked: CountUp(round + 76); break;
        case kIsMeasured: CountUp(round + 80); break;
        case kHasAnswered: CountUp(round + 84); break;
        // It waits for something, or it is bad: each reason has a count of its own, too
        case kWaits:
            CountUp(round + 140);
            CountUp(round + 144 + Load32(waitsForAt) * 4);
            break;
        default:
            CountUp(round + 88);
            CountUp(round + 92 + Load32(whyBadAt) * 4);
        }
    }
    // Nothing more can come of any of them: the search needs new games
    if (Load32(round + 88) + Load32(round + 140) == gameCount)
        Store8(search, Load8(search) & ~kHasGames);
    return ctx.r3.u32;
})

// Begins the next round of a search as soon as the pause is over. There are 16 rounds, and each one asks the service again.
//   In:  r3 search
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824459E8, online_game_search_begin_round, {
    constexpr uint32_t kRoundBytes = 736, kLastRound = 15, kIsAsking = 4, kHasFailed = 8;
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Round = [&] { return search + Load32(search + 16) * kRoundBytes; };
    const auto HasPassed = [&](uint32_t since, uint32_t limitAt) {
        return int32_t(Now(ctx, base) - since) > int32_t(Load32(limitAt));
    };
    // The first round begins at once
    bool isTime = true, mustRepeat = false;
    if (Load32(search + 16) != kNone)
    {
        // The last question has failed: wait a while, and then ask the same once more
        if ((Load8(search) & kHasFailed) == 0)
        {
            // The answer has come: a short pause before the next round
            isTime = HasPassed(Load32(search + 44), kSearchRoundPause);
        }
        else
            mustRepeat = isTime = HasPassed(Load32(Round() + 72), kSearchFailurePause);
    }
    // The last of the 16 rounds is repeated again and again, but not too often
    if (isTime && Load32(search + 16) == kLastRound)
    {
        const int32_t runsFor = int32_t(Now(ctx, base) - Load32(Round() + 56));
        isTime = runsFor >= int32_t(Load32(kSearchShortestRound));
        mustRepeat = mustRepeat || isTime;
    }
    if (!isTime)
        return ctx.r3.u32;
    // Give up what is still being asked. +24 counts the rounds, +36 the games of all rounds that have answered
    Store32(search + 24, Load32(search + 24) + 1);
    Store8(search, Load8(search) & ~kHasFailed);
    Call(ctx, base, found_games_stop_queries);
    Store32(search + 36, Load32(search + 36) + Load32(search + 32));
    if (mustRepeat)
        Store32(Round() + 68, Load32(Round() + 68) + 1);
    else
    {
        Store32(search + 16, Load32(search + 16) + 1);
        Store32(search + 12, Load32(search + 12) + 1);
        Call(ctx, base, online_game_search_fill_query, search, 0u, Round() + 232);
    }
    // Ask the service. It doesn't work: try once more later
    if (!True(Call(ctx, base, session_search_start, Round() + 232)))
        return Call(ctx, base, online_game_search_note_failure, search);
    Store32(Round() + 56, Now(ctx, base));
    Store8(search, Load8(search) | kIsAsking);
    return ctx.r3.u32;
})

// The online service gave an error: counts it and notes the time, so that the search asks once more after a while.
//   In:  r3 search
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82445BF0, online_game_search_note_failure, {
    constexpr uint32_t kRoundBytes = 736, kHasFailed = 8;
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const auto Round = [&] { return search + Load32(search + 16) * kRoundBytes; };
    // One failure more: in the whole search, and in this round
    Store32(search + 20, Load32(search + 20) + 1);
    Store32(Round() + 64, Load32(Round() + 64) + 1);
    // When it was. The bit says that the next round has to wait for a while and to ask the same
    Store32(Round() + 72, Now(ctx, base));
    Store8(search, Load8(search) | kHasFailed);
    return ctx.r3.u32;
})

// Makes the question for the online service from the wishes of a search.
//   In:  r3 search: {.., +4 what is searched, one bit for each, +8 the number of the user}
//        r5 query: filled in here: {1, +4 the user, +8 how many values, .., +16 the values, 24 bytes each, .., +496 how many settings, +500 the
//        settings, 8 bytes each}
// (name unconfirmed)
H3_REPLACE_INT(82445C78, online_game_search_fill_query, {
    constexpr uint32_t kPropertyKind0 = 0x8273A6B0;
    const uint32_t query = ctx.r5.u32, search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const auto IsWanted = [&](uint32_t bit) { return (Load32(search + 4) & bit) != 0; };
    // Whose question it is. Nobody: as if it were the first user
    const uint32_t user = Load32(search + 8);
    Store32(query + 4, user);
    if (user == kNone)
        Store32(query + 4, 0);

    // First the settings of the search: which one, and what is wanted there
    const auto AddSetting = [&](uint32_t which, uint32_t wanted) {
        Store32(query + 500 + Load32(query + 496) * 8, which);
        Store32(query + 504 + Load32(query + 496) * 8, wanted);
        Store32(query + 496, Load32(query + 496) + 1);
    };
    // Of some settings only one value can be wanted: that of the first bit that is there
    struct Choice
    {
        uint32_t bit, wanted;
    };
    const auto AddFirst = [&](uint32_t which, std::initializer_list<Choice> choices) {
        for (const Choice& choice : choices)
        {
            if (IsWanted(choice.bit))
            {
                AddSetting(which, choice.wanted);
                break;
            }
        }
    };
    Store32(query + 496, 0);
    Store32(query, 1);
    AddSetting(1, 3);
    AddSetting(0, 22);
    AddFirst(2, {{0x8, 56}, {0x10, 55}, {0x20, 57}, {0x40, 58}});
    AddFirst(3, {{0x80, 5}, {0x100, 6}, {0x200, 7}});
    AddFirst(4, {{0x400, 8}, {0x800, 9}, {0x1000, 10}});
    AddFirst(5, {{0x2000, 12}, {0x4000, 13}, {0x8000, 14}, {0x10000, 15}, {0x20000, 16}, {0x40000, 17}, {0x80000, 18}, {0x100000, 19},
        {0x200000, 20}, {0x400000, 21}});

    // Then the values that a game must have: {.., which one, .., its kind, .., the value}, 24 bytes each
    const auto ValueAt = [&] { return query + 16 + Load32(query + 8) * 24; };
    Store32(query + 8, 0);
    uint32_t answer = search;
    // 1: the same language. Which one this console has is only asked once
    if (IsWanted(1))
    {
        Store32(query + 16, 0);
        uint32_t language = Load32(kConsoleLanguage);
        Store8(ValueAt() + 8, Load32(kPropertyKind0));
        if (language == kNone)
        {
            language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
            Store32(kConsoleLanguage, language);
        }
        Store32(ValueAt() + 16, language);
        Store32(query + 8, Load32(query + 8) + 1);
        answer = language;
    }
    // 2: the same kind of player as the user: 0 none, 1 recreation, 2 professional, 3 family, 4 underground
    if (IsWanted(2))
    {
        const auto KeepBetween = [](uint32_t number, int32_t least, int32_t most) { return uint32_t(std::clamp(int32_t(number), least, most)); };
        const uint32_t number = Load32(kUserPlayerKind + KeepBetween(Load32(search + 8), 0, 3) * 2512);
        Store32(ValueAt(), 1);
        Store8(ValueAt() + 8, Load32(kPropertyKind1));
        Store32(ValueAt() + 16, KeepBetween(number, 0, 4));
        Store32(query + 8, Load32(query + 8) + 1);
    }
    // 4: value 32 must be 0
    if (!IsWanted(4))
        return answer;
    Store32(ValueAt(), 32);
    Store8(ValueAt() + 8, Load32(kPropertyKind32));
    Store32(ValueAt() + 16, 0);
    Store32(query + 8, Load32(query + 8) + 1);
    return answer;
})
