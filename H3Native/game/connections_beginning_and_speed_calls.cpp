// Connections between consoles: how one is begun, kept up and given up, how fast it may send, what is sent on it (a session's
// parameters, the players' actions), and what the system is told about the players of a session.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D2F40, connections_measure_begin);
H3_GAME_FUNCTION(823D3088, connections_measure_end);
H3_GAME_FUNCTION(823D3258, connections_measure_get_result);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(823D88F8, simulation_view_send_statistics);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8F98, connections_restart_measuring);
H3_GAME_FUNCTION(823D9318, connection_note_measurement);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9CD0, connection_is_too_full);
H3_GAME_FUNCTION(823DA388, connection_update_address);
H3_GAME_FUNCTION(823DA470, connection_update_channel);
H3_GAME_FUNCTION(823DA878, connection_set_state);
H3_GAME_FUNCTION(823DADA0, connection_should_end);
H3_GAME_FUNCTION(823DAF28, connection_update_beginning);
H3_GAME_FUNCTION(823DB360, connection_try_next_address);
H3_GAME_FUNCTION(823DB438, session_make_connection_address);
H3_GAME_FUNCTION(823DB510, connection_clear_address);
H3_GAME_FUNCTION(823DB638, connection_get_address_state);
H3_GAME_FUNCTION(823DC918, connection_set_rate);
H3_GAME_FUNCTION(823DCB18, network_get_players_for_speed);
H3_GAME_FUNCTION(823DCC78, measurements_get_typical);
H3_GAME_FUNCTION(823DCFD0, network_send_speed_update);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(823EE338, link_send_packet_now);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823F8E70, session_parameters_write);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FF9E0, system_session_collect_leaving_players);
H3_GAME_FUNCTION(823FFB08, system_session_collect_coming_players);
H3_GAME_FUNCTION(823FFD38, session_player_list_remove);
H3_GAME_FUNCTION(82400620, system_session_note_players_in);
H3_GAME_FUNCTION(82415E18, kept_messages_add);
H3_GAME_FUNCTION(82417FC0, channel_begin_connecting);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(8243CBF0, time_window_clear);
H3_GAME_FUNCTION(82444C10, system_session_get_wished_places);
H3_GAME_FUNCTION(82445108, system_session_task_set_players);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826BD730, XSessionModify);
H3_GAME_FUNCTION(826BD898, XSessionJoinRemote);
H3_GAME_FUNCTION(826BD940, XSessionLeaveRemote);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using h3::native::Call;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    uint32_t Now(PPCContext& ctx, uint8_t* base) { return Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4)
        : Call(ctx, base, system_milliseconds); }

    // The connections {.., +4 where single messages go, .., +16 the settings, +20 four owners {object, session}, .., +56 32 connections}
    constexpr uint32_t kConnections = 32, kConnectionBytes = 4328, kOwners = 4;
    uint32_t Connection(uint32_t connections, uint32_t which) { return connections + 56 + which * kConnectionBytes; }
    // In a connection: the state of its channel, why that was closed, its state, since when, bits, the owners as bits, how many tries
    constexpr uint32_t kChannel = 2572, kWhyClosed = 2576, kState = 2672, kSince = 2676, kBits = 2680, kOwnerBits = 2681, kTries = 2682;
    // Its number for the owners, its address, since when nobody wants it, since when nothing is on its way any more, the messages that it owes
    constexpr uint32_t kNumber = 2684, kAddress = 2732, kUnwantedSince = 2828, kArrivedSince = 2832, kOwed = 4320;
    enum { kUnused = 0, kEnded = 1, kFindsAddress = 2, kAsksAddress = 3, kHasAddress = 4, kBegins = 5, kConnects = 6, kIsConnected = 7,
           kReconnects = 8, kBeginsAgain = 9 };
    constexpr uint32_t kChannelIsOpen = 5;
    constexpr int32_t kChannelIsClosed = 2;         // or less
    constexpr uint32_t kIsReported = 2, kWasConnected = 4, kIsMeasured = 8, kMeasureWorked = 16;  // some of the bits
    bool IsClosed(uint32_t connection) { return int32_t(Load32(connection + kChannel)) <= kChannelIsClosed; }
    void CountTry(uint32_t connection) { Store16(connection + kTries, Load16(connection + kTries) + 1); }

    // Numbers of all connections together, from +0x20000 on
    constexpr uint32_t kTogether = 0x20000;
    // The last 128 results of something as bits, the newest one lowest
    void NoteResult(uint32_t at, bool result)
    {
        const uint64_t newer = Load64(at), older = Load64(at + 8);
        Store64(at + 8, older << 1 | newer >> 63);
        Store64(at, newer << 1 | (result ? 1 : 0));
    }
    uint64_t MessageBit(uint32_t kind) { return (kind & 127) < 64 ? uint64_t(1) << (kind & 127) : 0; }
    // Notes that a message couldn't be sent and is owed, if the channel is open
    void Owe(uint32_t connection, uint32_t kind)
    {
        if (Load32(connection + kChannel) != kChannelIsOpen)
            return;
        if (const uint64_t owed = Load64(connection + kOwed); (owed & MessageBit(kind)) == 0)
            Store64(connection + kOwed, owed | MessageBit(kind));
    }

    // A session as the system knows it, 1592 bytes {the state, +4 a number, +8 bits, ..}
    uint32_t SystemSession(uint32_t which) { return kSystemSessions + which * 1592; }

    // A session's parameters: 47 objects with functions, and which of the consoles got the first message
    constexpr uint32_t kParameters = 47, kSessionAt = 0x62A20, kConnectionsAt = 0x62A24, kParametersAt = 0x62A28, kHadFirstAt = 0x62AE8;
    constexpr uint32_t kSystemNumber = 0x682F0, kParameterBytes = 6144;
    bool HasPeer(uint32_t session,
                 uint32_t peer) { return (Load32(session + (uint32_t(int32_t(peer) >> 5) + 17) * 4) >> (peer & 31) & 1) != 0; }
    uint32_t PeerConnection(uint32_t session, uint32_t peer) { return Load32(session + (peer + 1592) * 12); }
}

// Gets a new block for a list of blocks, if the list doesn't become too long to be sent.
//   In:  r3 the list {1 when it is in use, +4 how many blocks, +8 how many bytes}; r4 how many bytes; r5 where to put the block's address
//   Out: the block {0, 0, +8 the bytes, +12 where they are, +16 the bytes}, or 0
// (name unconfirmed)
H3_REPLACE_INT(823D6B50, block_list_add, {
    constexpr int32_t kMostBlocks = 4096, kMostBytes = 0x20000, kMostInBlock = 1024, kMostSent = 0xE800;
    constexpr uint32_t kNoMemoryText = 0x8203B9FC, kHeadBytes = 16;
    const uint32_t list = ctx.r3.u32, bytes = ctx.r4.u32, out = ctx.r5.u32, all = bytes + kHeadBytes;
    GuestFrame frame(ctx, base, 1088);
    Store32(out, 0);
    if (Load8(list) == 0)
        return ctx.r3.u32;
    const uint32_t count = Load32(list + 4), used = Load32(list + 8);
    // Not too many blocks, not too many bytes in all, and not too many in this one
    if (int32_t(count + 1) >= kMostBlocks || int32_t(used + all) >= kMostBytes || int32_t(bytes) >= kMostInBlock)
        return ctx.r3.u32;
    // As a message, each block has 14 bits in place of the 16 bytes
    if (int32_t(used - count * kHeadBytes + uint32_t(int32_t(count * 14 + 36) / 8) + bytes + 2) >= kMostSent)
        return ctx.r3.u32;
    const uint32_t block = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), all);
    if (block == 0)
    {
        Call(ctx, base, csstrncpy, frame.Address(0), kNoMemoryText, 1024u);
        return ctx.r3.u32;
    }
    Call(ctx, base, memory_fill, block, 0u, all);
    Store32(block, 0);
    Store32(block + 8, bytes);
    Store32(block + 4, 0);
    Store32(out, block);
    Store32(block + 12, block + kHeadBytes);
    const uint32_t blocks = Load32(list + 4), bytesNow = Load32(list + 8);
    Store32(list + 4, blocks + 1);
    Store32(list + 8, bytesNow + all);
    return ctx.r3.u32;
})

// Sends a message about the simulation to the console that this view belongs to.
//   In:  r3 the view {.., +16 the simulation, .., +36 the connections, +40 which one}; r4 the kind; r5 how many bytes; r6 the message;
//        r7 needsRoom: only if there is room, otherwise it is owed
// (name unconfirmed)
H3_REPLACE_INT(823D71E8, simulation_view_send, {
    constexpr uint32_t kForSimulation = 3;
    const uint32_t view = ctx.r3.u32, kind = ctx.r4.u32, bytes = ctx.r5.u32, message = ctx.r6.u32, needsRoom = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    if (True(Call(ctx, base, simulation_world_flag_get, Load32(view + 16))))
        return ctx.r3.u32;
    const uint32_t which = Load32(view + 40);
    if (which == kNone)
        return ctx.r3.u32;
    const uint32_t connections = Load32(view + 36);
    // Its queue is full: note that the message is owed, so that it is sent as soon as there is room
    if (True(needsRoom) && True(Call(ctx, base, connection_is_too_full, connections, kForSimulation, which, kind)))
    {
        Owe(Connection(connections, which), kind);
        return ctx.r3.u32;
    }
    Call(ctx, base, connection_send, Load32(view + 36), kForSimulation, which, 0u, kind, bytes, message);
    return ctx.r3.u32;
})

// Looks whether one of a view's parts failed, and gives the view up then; otherwise goes on with sending.
//   In:  r3 the view {.., +4 its kind, .., +12 its parts (what it knows about events, things and updates), .., +44 why it was given up, or 0}
// (name unconfirmed)
H3_REPLACE_INT(823D7330, simulation_view_check_parts, {
    enum { kIsClient = 3, kIsHost = 4, kEventsFailed = 9, kEntitiesFailed = 10, kUpdatesFailed = 11 };
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const auto HasParts = [&] {
        const uint32_t kind = Load32(view + 4);
        return Load32(view + 44) == 0 && (kind == kIsClient || kind == kIsHost);
    };
    if (HasParts())
    {
        const uint32_t parts = Load32(view + 12);
        // Each part has a flag that says that something went wrong in it: the events, the things, or the updates
        uint32_t why = 0;
        if (Load8(parts + 58) != 0)
            why = kEventsFailed;
        else if (Load8(parts + 16633) != 0)
            why = kEntitiesFailed;
        else if (Load8(parts + 21732) != 0)
            why = kUpdatesFailed;
        if (why != 0)
            Call(ctx, base, simulation_view_give_up, view, why);
    }
    // It still goes on
    if (HasParts())
        Call(ctx, base, simulation_view_send_statistics, Load32(view + 12) + 21728);
    return ctx.r3.u32;
})

// Sends what the players of this console do to the host.
//   In:  r3 the view; r4 which of the four players, as bits; r5 their actions, 116 bytes each; r6 a number that goes with them
// (name unconfirmed)
H3_REPLACE_INT(823D7E70, simulation_view_send_actions, {
    constexpr uint32_t kActionsMessage = 40, kMessageBytes = 480, kActionBytes = 116, kLocalPlayers = 4;
    const uint32_t view = ctx.r3.u32, players = ctx.r4.u32, actions = ctx.r5.u32, number = ctx.r6.u32;
    GuestFrame frame(ctx, base, 528);
    const uint32_t message = frame.Address(0);  // {which message, +4 the tick, +8 the players, +12 the actions, +476 the number}
    if (Load8(view + 124) == 0)
        return ctx.r3.u32;
    // Begin with everything 0
    Call(ctx, base, memory_fill, message, 0u, kMessageBytes);
    const uint32_t which = Load32(view + 180);
    Store32(message, which);
    Store32(view + 180, which + 1);
    Store32(message + 8, players);
    Store32(message + 4, Load32(Load32(view + 16) + 40) - 1);
    for (uint32_t i = 0; i < kLocalPlayers; ++i)
        if ((players >> i & 1) != 0)
            Call(ctx, base, memory_copy, message + 12 + i * kActionBytes, actions + i * kActionBytes, kActionBytes);
    Store32(message + 476, number);
    Call(ctx, base, simulation_view_send, view, kActionsMessage, kMessageBytes, message, 1u);
    return ctx.r3.u32;
})

// Notes for the statistics whether something worked with a connection, for each of four things that were begun and not noted yet.
//   In:  r3 the connections; r4 which one; r5 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823D9388, connection_note_results, {
    const uint32_t connections = ctx.r3.u32, connection = Connection(connections, ctx.r4.u32), worked = ctx.r5.u32;
    if (Load8(connection + 2776) != 0)
        return ctx.r3.u32;
    // For each of the four things: where its last 128 results are, one bit for each
    const uint32_t results[] = {7504, 7488, 7536, 7520};
    for (uint32_t i = 0; i < 4; ++i)
        if (Load8(connection + 4305 + i) == 0 && Load8(connection + 4309 + i) != 0)
        {
            NoteResult(connections + kTogether + results[i], True(worked));
            Store8(connection + 4305 + i, 1);
        }
    return ctx.r3.u32;
})

// Sends a message to another console: on its connection, or as a single one that may get lost.
//   In:  r3 the connections; r4 which owner sends it; r5 which connection; r6 1: as a single one; r7 the kind; r8 how many bytes; r9 the
//        message
// (name unconfirmed)
H3_REPLACE_INT(823D9568, connection_send, {
    const uint32_t connections = ctx.r3.u32, owner = ctx.r4.u32, connection = Connection(connections, ctx.r5.u32), isSingle = ctx.r6.u32;
    const uint32_t kind = ctx.r7.u32, bytes = ctx.r8.u32, message = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t address = frame.Address(0);
    if (True(isSingle))
    {
        // The address is known, or the system has to tell it
        bool hasAddress = true;
        if (True(Call(ctx, base, address_is_set, connection + kAddress)))
            Copy(address, connection + kAddress, 20);
        else
            hasAddress = True(Call(ctx, base, session_make_connection_address, connections, owner, Load8(connection + kBits) >> 5 & 1,
                connection + 2688, address));
        if (hasAddress)
            Call(ctx, base, view_add_message, Load32(connections + 4), address, kind, bytes, message);
        return ctx.r3.u32;
    }
    if (IsClosed(connection))
        return ctx.r3.u32;
    // It isn't owed any more
    if (const uint64_t owed = Load64(connection + kOwed); (owed & MessageBit(kind)) != 0)
        Store64(connection + kOwed, owed & ~MessageBit(kind));
    Call(ctx, base, kept_messages_add, connection + 2420, kind, bytes, message);
    return ctx.r3.u32;
})

// Goes on with finding the address of a connection's other end.
//   In:  r3 the connections; r4 which one
// (name unconfirmed)
H3_REPLACE_INT(823DA388, connection_update_address, {
    enum { kIsAsked = 1, kIsKnown = 2, kLostAddress = 13 };
    const uint32_t connections = ctx.r3.u32, which = ctx.r4.u32, connection = Connection(connections, which);
    GuestFrame frame(ctx, base, 32);
    const int32_t state = int32_t(Load32(connection + kState));
    if (state >= kUnused && state <= kFindsAddress)
        return ctx.r3.u32;
    const uint32_t address = Call(ctx, base, connection_get_address_state, connections, which);
    if (state == kAsksAddress)
    {
        if (address == kIsKnown)
            Call(ctx, base, connection_set_state, connections, which, uint32_t(kHasAddress));
        else if (address != kIsAsked)
        {
            // It didn't work: once more
            Call(ctx, base, connection_clear_address, connections, which, 1u, 0u);
            Call(ctx, base, connection_set_state, connections, which, uint32_t(kFindsAddress));
            CountTry(connection);
        }
        return ctx.r3.u32;
    }
    if (address == kIsKnown)
        return ctx.r3.u32;
    // The system doesn't know it any more: from the beginning
    Call(ctx, base, connection_clear_address, connections, which, 0u, uint32_t(kLostAddress));
    Call(ctx, base, connection_set_state, connections, which, uint32_t(kFindsAddress));
    Store16(connection + kTries, 0);
    return ctx.r3.u32;
})

// Lets a connection's state follow its channel's: open, closed or failed; and tells the owners when it is there or gone.
//   In:  r3 the connections; r4 which one
// (name unconfirmed)
H3_REPLACE_INT(823DA470, connection_update_channel, {
    enum { kRefused = 1, kRefusedToo = 2, kEndedByOther = 5, kNoAddress = 9, kWasRefused = 15 };
    const uint32_t connections = ctx.r3.u32, which = ctx.r4.u32, connection = Connection(connections, which);
    GuestFrame frame(ctx, base, 80);
    const auto SetState = [&](uint32_t state) { Call(ctx, base, connection_set_state, connections, which, state); };
    const auto Close = [&](uint32_t how, uint32_t why) { Call(ctx, base, connection_clear_address, connections, which, how, why); };
    switch (Load32(connection + kState))
    {
    case kUnused:
        return ctx.r3.u32;
    case kConnects:
    case kReconnects:
        // It was just being connected: the channel is open now, or it was closed before it was ever open
        if (Load32(connection + kChannel) == kChannelIsOpen)
            SetState(kIsConnected);
        else if (IsClosed(connection))
        {
            const uint32_t why = Load32(connection + kWhyClosed);
            // The address was wrong: look for another one
            if (why == kNoAddress)
            {
                Close(1, 0);
                SetState(kFindsAddress);
                Store16(connection + kTries, 0);
            }
            // The other console doesn't want it: the end. Otherwise begin once more
            if (why == kRefused || why == kRefusedToo || why == kEndedByOther)
            {
                Close(1, kWasRefused);
                SetState(kEnded);
            }
            else
            {
                SetState(Load32(connection + kState) == kConnects ? kBegins : kBeginsAgain);
                CountTry(connection);
            }
        }
        break;
    // It was connected: is it still? If the channel is closed it begins from anew, else the channel tries it by itself
    case kIsConnected:
        if (Load32(connection + kChannel) == kChannelIsOpen)
            break;
        if (IsClosed(connection))
        {
            SetState(kBeginsAgain);
            Store16(connection + kTries, 0);
        }
        else
            SetState(kReconnects);
        break;
    case kEnded:
    case kFindsAddress:
    case kAsksAddress:
    case kHasAddress:
    case kBegins:
    case kBeginsAgain:
        break;
    default:
        return std::nullopt;
    }
    // Function +12 of an owner hears that the connection with this number is there, or gone
    const auto Tell = [&](uint32_t isThere) {
        for (uint32_t i = 0; i < kOwners; ++i)
            if ((Load8(connection + kOwnerBits) >> i & 1) != 0)
            {
                const uint32_t owner = Load32(connections + 20 + i * 8);
                CallMethod(ctx, base, owner, 12, which, Load32(connection + kNumber), isThere);
            }
    };
    constexpr uint32_t kChannelNumber = 2564;
    if ((Load8(connection + kBits) & kIsReported) != 0)
        // The owners know of a connection that is gone, or that is another one now
        if (Load32(connection + kChannel) != kChannelIsOpen || Load32(connection + kChannelNumber) != Load32(connection + kNumber))
        {
            Tell(0);
            Store32(connection + kNumber, kNone);
            Store8(connection + kBits, Load8(connection + kBits) & ~kIsReported);
        }
    if ((Load8(connection + kBits) & kIsReported) != 0 || Load32(connection + kState) != kIsConnected)
        return ctx.r3.u32;
    // It is new: its statistics begin
    Store32(connection + 2824, Now(ctx, base));
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t numbers = connection + 2840 + i * 216;
        Store64(numbers, 0);
        Store64(numbers + 8, 0);
        // (three groups of numbers: all, and two kinds of traffic of their own)
        for (const uint32_t at : {16u, 20u, 24u, 40u})
            Store32(numbers + at, 0);
        Call(ctx, base, memory_fill, numbers + 44, 0u, 160u);
        Store32(numbers + 204, 0);
        Store32(numbers + 208, 0);
    }
    Call(ctx, base, time_window_clear, connection + 3488);
    Call(ctx, base, time_window_clear, connection + 3760);
    Store32(connection + 4072, Now(ctx, base) - 1000);
    Store32(connection + kNumber, Load32(connection + kChannelNumber));
    Store8(connection + kBits, Load8(connection + kBits) | kIsReported | kWasConnected);
    Tell(1);
    return ctx.r3.u32;
})

// Lets the system measure how good a connection is, for one connection at a time, and takes the result.
//   In:  r3 the connections; r4 which one
// (name unconfirmed)
H3_REPLACE_INT(823DAAB0, connection_update_measuring, {
    constexpr uint32_t kMeasurement = 2788, kResult = 2792;  // which measurement runs, or -1; what came out
    const uint32_t connections = ctx.r3.u32, which = ctx.r4.u32, connection = Connection(connections, which), bitsAt = connection + kBits;
    GuestFrame frame(ctx, base, 192);
    const uint32_t question = frame.Address(0), about = frame.Address(64);
    bool isBusy = false;
    // Is one of the other connections being measured? Only one can be at a time
    for (uint32_t i = 0; i < kConnections && !isBusy; ++i)
        isBusy = Load32(Connection(connections, i) + kState) == kIsConnected && Load32(Connection(connections, i) + kMeasurement) != kNone;
    // When it didn't work, it is done again once the connection is there; when it worked, once the connection ended
    if (const uint32_t bits = Load8(bitsAt);
        (bits & kIsMeasured) != 0 && (bits & kMeasureWorked) == 0 && Load32(connection + kState) == kIsConnected)
        Store8(bitsAt, bits & ~kIsMeasured);
    if (const uint32_t bits = Load8(bitsAt);
        (bits & kIsMeasured) != 0 && (bits & kMeasureWorked) != 0 && Load32(connection + kState) == kEnded)
        Store8(bitsAt, bits & ~kMeasureWorked);

    if (!isBusy && Load32(connection + kMeasurement) == kNone && (Load8(bitsAt) & kIsMeasured) == 0)
    {
        const uint32_t state = Load32(connection + kState);
        if (state == kIsConnected)
        {
            // One of the owners' sessions tells who the other console is
            for (uint32_t i = 0; i < kOwners; ++i)
            {
                if ((Load8(connection + kOwnerBits) >> i & 1) == 0)
                    continue;
                const uint32_t session = Load32(connections + 24 + i * 8);
                if (session == kNone || !True(Call(ctx, base, system_session_get_description, session, 0u, about, 0u)))
                    continue;
                Store64(question, Load64(about));
                Call(ctx, base, memory_copy, question + 8, about + 44, 16u);
                Call(ctx, base, memory_copy, question + 24, connection + 2688, 36u);
                Store32(connection + kMeasurement, Call(ctx, base, connections_measure_begin, 1u, 1u, question, kNone));
                break;
            }
        }
        else if (state == kEnded)
        {
            Call(ctx, base, connection_note_measurement, connections, which, 0u);
            Store8(bitsAt, (Load8(bitsAt) & ~(kIsMeasured | kMeasureWorked)) | kIsMeasured);
        }
    }

    const uint32_t measurement = Load32(connection + kMeasurement);
    if (measurement == kNone)
        return ctx.r3.u32;
    // Is it finished? One that isn't in the table any more is
    if (Load8(kMeasuringIsReady) != 0)
    {
        const uint32_t table = Load32(kMeasuringIsReady + 4), index = measurement & 0xFFFF;
        if (int32_t(index) < int32_t(Load32(table + 56)))
        {
            const uint32_t entry = index * Load32(table + 36) + Load32(table + 68);
            const int32_t salt = Short(entry);
            if (salt != 0 && salt == int32_t(measurement) >> 16 && Load32(Load32(entry + 8) + 4) != 0)
                return ctx.r3.u32;
        }
    }
    const bool worked = True(Call(ctx, base, connections_measure_get_result, measurement, 0u, connection + kResult));
    if (worked)
    {
        Store32(connection + 2820, 0);
        Store32(connection + 2816, 0);
        Store8(bitsAt, Load8(bitsAt) | kMeasureWorked);
    }
    if (Load8(connection + 2776) == 0 && Load8(connection + 4304) == 0)
    {
        NoteResult(connections + kTogether + 7552, !worked);
        Store8(connection + 4304, 1);
    }
    Call(ctx, base, connections_measure_end, Load32(connection + kMeasurement));
    Store32(connection + kMeasurement, kNone);
    Store8(bitsAt, Load8(bitsAt) | kIsMeasured);
    return ctx.r3.u32;
})

// May a connection that nobody wants any more be ended? First everything that is on its way must arrive, then the channel is closed. It
// is over a while after that, or if all of it takes too long, or if the connection has no address.
//   In:  r3 the connections; r4 which one; r5 the reason for the other console
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823DADA0, connection_should_end, {
    constexpr uint32_t kLongestUnwanted = kNetworkSettings + 3852, kLongestSilence = kNetworkSettings + 3848;
    constexpr int32_t kAllRoom = 16384;
    const uint32_t connection = Connection(ctx.r3.u32, ctx.r4.u32), reason = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The channel has room for 512 pieces of 32 bytes that nobody has confirmed yet. If all of it is free, everything has arrived
    bool hasArrived = true;
    if (Load32(connection + kChannel) == kChannelIsOpen)
    {
        const uint32_t room = (Load32(connection + 2452) - Load32(connection + 2448) + 512) << 5;
        if (int32_t(room) < kAllRoom)
            hasArrived = false;
        else
            Call(ctx, base, channel_close, connection, reason);
    }
    // How long is it since the time at this place, which is now if there is none?
    const auto Since = [&](uint32_t at) {
        if (Load32(at) == 0)
            Store32(at, Now(ctx, base));
        const uint32_t since = Load32(at);
        return int32_t(Now(ctx, base) - since);
    };
    // It ends when all this takes too long, or a while after everything has arrived
    bool isTooLong = Since(connection + kUnwantedSince) > int32_t(Load32(kLongestUnwanted));
    if (hasArrived)
    {
        const int32_t time = Since(connection + kArrivedSince);
        isTooLong = isTooLong || time > int32_t(Load32(kLongestSilence));
    }
    else
        Store32(connection + kArrivedSince, 0);
    return isTooLong || !True(Call(ctx, base, address_is_set, connection + kAddress)) ? 1 : 0;
})

// Goes on with beginning a connection: asks for the address, and opens the channel, each several times with longer and longer waits.
//   In:  r3 the connections; r4 which one
// (name unconfirmed)
H3_REPLACE_INT(823DAF28, connection_update_beginning, {
    const uint32_t connections = ctx.r3.u32, which = ctx.r4.u32, connection = Connection(connections, which);
    GuestFrame frame(ctx, base, 96);
    const auto SetState = [&](uint32_t state) { Call(ctx, base, connection_set_state, connections, which, state); };
    const auto Close = [&](uint32_t how, uint32_t why) { Call(ctx, base, connection_clear_address, connections, which, how, why); };
    if (Load32(connection + kState) == kUnused)
        return ctx.r3.u32;
    if (Load32(connection + kState) == kEnded)
    {
        // After some time it is tried again from the beginning
        const uint32_t since = Load32(connection + kSince), now = Now(ctx, base);
        if (int32_t(now - since) >= int32_t(Load32(Load32(connections + 16) + 144)))
        {
            SetState(kFindsAddress);
            Store16(connection + kTries, 0);
            Store32(connection + 2724, 0);
            Store32(connection + 2728, kNone);
            Close(0, 0);
            Call(ctx, base, connection_update_address, connections, which);
            Call(ctx, base, connection_update_channel, connections, which);
            Call(ctx, base, connection_update_beginning, connections, which);
        }
    }
    // The address is known, and somebody wants the connection (bit 1): begin
    if (Load32(connection + kState) == kHasAddress && (Load8(connection + kBits) & 1) != 0)
    {
        SetState(kBegins);
        Store16(connection + kTries, 0);
    }
    const uint32_t state = Load32(connection + kState);
    if (state != kFindsAddress && state != kBegins && state != kBeginsAgain)
        return ctx.r3.u32;

    // How often, and with which waits {how many, +4 the waits}
    const uint32_t settings = Load32(connections + 16);
    uint32_t waits = settings;
    if (state != kFindsAddress)
    {
        // Four lists of waits: for the address, for the first time, and two for a connection that was there before
        if ((Load8(connection + kBits) & kWasConnected) == 0)
            waits = settings + 36;
        else if (Load8(connections + kTogether + 7724) != 0 && Load8(connection + 4076) != 0 && Load8(connection + 4078) == 0)
            waits = settings + 72;
        else
            waits = settings + 108;
    }
    const int32_t most = int32_t(Load32(waits));

    // The first try is always allowed, for others an owner must want the connection (its function +8)
    bool isWanted = Load16(connection + kTries) == 0 && (Load8(connection + kBits) & kWasConnected) == 0;
    if (!isWanted)
        for (uint32_t i = 0; i < kOwners; ++i)
            if ((Load8(connection + kOwnerBits) >> i & 1) != 0)
            {
                const uint32_t owner = Load32(connections + 20 + i * 8), wasConnected = Load8(connection + kBits) >> 2 & 1;
                if (True(CallMethod(ctx, base, owner, 8, which, wasConnected)))
                    isWanted = true;
            }
    bool shouldEnd = false;
    uint32_t isTime = 0;
    if (!isWanted)
        shouldEnd = True(Call(ctx, base, connection_should_end, connections, which, 0u));
    else
    {
        Store32(connection + kUnwantedSince, 0);
        Store32(connection + kArrivedSince, 0);
        const int32_t tries = Short(connection + kTries);
        if (tries < 0 || tries >= most)
            shouldEnd = true;
        else
        {
            const uint32_t since = Load32(connection + kSince), wait = Load32(waits + 4 + uint32_t(tries) * 4);
            isTime = int32_t(Now(ctx, base) - since) >= int32_t(wait) ? 1 : 0;
        }
    }
    if (shouldEnd)
    {
        Close(0, 0);
        SetState(kEnded);
    }
    // It isn't time for the next try. Otherwise ask for the next address, or open the channel
    if (isTime == 0)
        return ctx.r3.u32;
    if (Load32(connection + kState) == kFindsAddress)
    {
        SetState(True(Call(ctx, base, connection_try_next_address, connections, which)) ? kAsksAddress : kEnded);
        return ctx.r3.u32;
    }
    Call(ctx, base, channel_begin_connecting, connection, connection + kAddress, 1u, kNone);
    SetState(Load32(connection + kState) == kBegins ? kConnects : kReconnects);
    return ctx.r3.u32;
})

// Sets how fast a connection may send, within several limits.
//   In:  r3 the connections; r4 which one; r5 how many consoles share the speed; r6 the highest speed, r7 the same for the beginning, r8 what
//        the noted highest speed (+4240) may be at most, unless the new speed is higher
//   Out: r3 = the speed
// (name unconfirmed)
H3_REPLACE_INT(823DBBE0, connection_limit_rate, {
    constexpr uint32_t kIsLimited = 4233, kHighest = 4240, kWanted = 4244, kMeasured = 2784, kIsHost = 4080, kRate = 4084;
    const uint32_t connections = ctx.r3.u32, which = ctx.r4.u32, connection = Connection(connections, which);
    const int32_t consoles = ctx.r5.s32, most = ctx.r6.s32, mostAtFirst = ctx.r7.s32, least = ctx.r8.s32;
    GuestFrame frame(ctx, base, 16);
    int32_t rate = std::min(int32_t(Load32(connection + kWanted)), most);
    Store32(connection + kHighest, uint32_t(std::max(std::min(least, int32_t(Load32(connection + kHighest))), rate)));
    // It has a limit already: it only gets slower here, never faster
    if (Load8(connection + kIsLimited) != 0)
    {
        if (int32_t(Load32(connection + kRate)) > rate)
            Call(ctx, base, connection_set_rate, connections, which, uint32_t(rate));
        return uint32_t(rate);
    }
    // At first: some percent of what was measured, which the consoles share if this one is the host
    const uint32_t isHost = Load8(connection + kIsHost), measured = Load32(connection + kMeasured), settings = Load32(connections + 16);
    Store8(connection + kIsLimited, 1);
    if (measured != 0)
    {
        const bool isShared = isHost != 0 && consoles != 0;
        const int32_t part = int32_t(Load32(settings + (isShared ? 756 : 752)) * measured) / 100;
        rate = std::min(rate, isShared ? part / consoles : part);
    }
    rate = std::min(rate, mostAtFirst);
    Call(ctx, base, connection_set_rate, connections, which, uint32_t(rate));
    return uint32_t(rate);
})

// Takes a new measurement of how fast this console can send into the list of the last eight.
// (name unconfirmed)
H3_REPLACE_INT(823DCDC0, network_speed_take_measurement, {
    constexpr uint32_t kIsNew = 17, kMost = 8, kCount = 36, kFast = 40, kSlow = 72;  // in the list: how many, and two numbers of each
    GuestFrame frame(ctx, base, 64);
    if (Load8(kNetworkQuality + kIsNew) == 0)
        return ctx.r3.u32;
    const uint32_t together = Load32(kNetworkQuality + 4) + kTogether, fast = Load32(together + 7696), slow = Load32(together + 7700);
    const uint32_t lost = Load32(together + 7716), all = lost + Load32(together + 7712);
    if (fast != kNone && slow != kNone && int32_t(all) > 0 && Load32(kNetworkQuality + 12) != 0)
    {
        const float lostPart = float(int32_t(lost)) / float(int32_t(all));
        const uint32_t since = Load32(kNetworkQuality + 20);
        const int32_t time = int32_t(Now(ctx, base) - since);
        const uint32_t settings = Load32(kNetworkQuality + 8);
        const int32_t speed = int32_t(Load32(kNetworkQuality + 28));
        // It counts if it took long enough, and either little got lost or it isn't slower than what is known
        const bool isLong = time >= int32_t(Load32(settings + 16)), isClean = lostPart < float(Real(settings + 20));
        if (isLong && (isClean || (int32_t(fast) >= speed && int32_t(slow) >= speed)))
        {
            uint32_t list = Load32(kNetworkQuality + 12);
            if (int32_t(Load32(list + kCount)) >= int32_t(kMost))
            {
                // The oldest one goes
                Store32(list + kCount, kMost - 1);
                Call(ctx, base, memory_move, list + kFast, list + kFast + 4, (kMost - 1) * 4);
                list = Load32(kNetworkQuality + 12);
                Call(ctx, base, memory_move, list + kSlow, list + kSlow + 4, Load32(list + kCount) * 4);
                list = Load32(kNetworkQuality + 12);
            }
            Store32(list + kFast + Load32(list + kCount) * 4, fast);
            Store32(list + kSlow + Load32(list + kCount) * 4, slow);
            Store32(list + kCount, Load32(list + kCount) + 1);
            Store32(list + 104, 0);
            Call(ctx, base, network_send_speed_update);
        }
    }
    Call(ctx, base, connections_restart_measuring, Load32(kNetworkQuality + 4));
    Store8(kNetworkQuality + kIsNew, 0);
    return ctx.r3.u32;
})

// Works out how fast this console can send, from the last measurements and from what games showed, and lets the connections use that.
// (name unconfirmed)
H3_REPLACE_INT(823DCFD0, network_send_speed_update, {
    constexpr int32_t kUnknown = -1, kFastest = 0x100000;
    constexpr uint32_t kPlayersIfUnknown = 16;
    GuestFrame frame(ctx, base, 64);
    int32_t speed = kUnknown;
    uint32_t players = kPlayersIfUnknown, isMeasured = 0;
    if (Load32(kNetworkQuality + 12) != 0 && Load8(kNetworkQuality + 16) != 0)
    {
        // Typical values {how many, +4 from games, +36 how many, +40 and +72 from measurements}
        const auto Typical = [&](uint32_t countAt, uint32_t valuesAt) {
            const uint32_t list = Load32(kNetworkQuality + 12);
            return int32_t(Call(ctx, base, measurements_get_typical, Load32(list + countAt), list + valuesAt));
        };
        int32_t fast = 0, slow = 0, shown = 0;
        if (int32_t(Load32(Load32(kNetworkQuality + 12) + 36)) >= int32_t(Load32(Load32(kNetworkQuality + 8) + 4)))
        {
            fast = Typical(36, 40);
            slow = Typical(36, 72);
        }
        if (int32_t(Load32(Load32(kNetworkQuality + 12))) > 0)
            shown = Typical(0, 4);
        const uint32_t list = Load32(kNetworkQuality + 12), settings = Load32(kNetworkQuality + 8);
        // From measurements: something is taken off the typical slow one (+8 how much), but it is never below the least (+12)
        const int32_t least = int32_t(Load32(settings + 12));
        if (fast > 0)
        {
            speed = std::max(std::min(int32_t(uint32_t(slow) - Load32(settings + 8)), fast), least);
            isMeasured = 1;
            // Games showed that it is faster: with each game a little more of that is believed
            const uint32_t games = Load32(list + 104), needed = Load32(settings + 24);
            if (shown > speed && int32_t(games) > int32_t(needed))
                speed = std::min(int32_t((games - needed) * Load32(settings + 32) + uint32_t(speed)), shown);
        }
        else if (shown > 0)
            speed = std::max(shown, least);
        // How many players this console can be the host for with that speed
        if (speed != kUnknown)
            players = Call(ctx, base, network_get_players_for_speed, uint32_t(speed));
    }
    Store32(kNetworkQuality + 28, uint32_t(speed));
    Store8(kNetworkQuality + 24, isMeasured);
    Store32(kNetworkQuality + 32, players);
    // The connections, unless their speed is fixed
    const uint32_t connections = Load32(kNetworkQuality + 4), together = connections + kTogether, isFixedAt = together + 7691;
    if (Load8(isFixedAt) != 0)
        return ctx.r3.u32;
    if (speed == kUnknown)
    {
        Store32(together + 7692, uint32_t(kFastest));
        Store8(together + 7690, 1);
    }
    else
    {
        const int32_t slowest = int32_t(Load32(Load32(connections + 16) + 320));
        Store32(together + 7692, uint32_t(std::min(std::max(speed, slowest), kFastest)));
        Store8(together + 7690, isMeasured);
    }
    Call(ctx, base, connections_restart_measuring, connections);
    Store8(isFixedAt, 0);
    return ctx.r3.u32;
})

// Lets the host give one of a session's parameters a new number, so that the consoles get it again.
//   In:  r3 the parameter {its functions, .., +24 which consoles have it, 16 bytes, +40 bits, +44 how often it changed, +48 the number, +52
//        when} r4 the number
//   Out: r3 = 1 if this console is the host
// (name unconfirmed)
H3_REPLACE_INT(823ED6C8, session_parameter_set_number, {
    constexpr uint32_t kIsSet = 1;
    const uint32_t parameter = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, parameter)))
        return 0;
    // It is that number already: nothing to tell
    if (Load32(parameter + 48) == number && (Load32(parameter + 40) & kIsSet) != 0)
        return 1;
    Store32(parameter + 48, number);
    Store32(parameter + 44, Load32(parameter + 44) + 1);
    const uint32_t now = Now(ctx, base);
    Store32(parameter + 52, now);
    Store32(parameter + 40, Load32(parameter + 40) | kIsSet);
    // None of the 16 consoles has the new number yet, and the parameter's own function +0 hears of the change
    for (uint32_t i = 0; i < 16; ++i)
        Store8(parameter + 24 + i, 0);
    CallMethod(ctx, base, parameter, 0);
    return 1;
})

// Sends a packet to an address.
//   In:  r3 what sends it; r4 the packet {where the bytes are, .., +8 how many}; r5 the address, 20 bytes
// (name unconfirmed)
H3_REPLACE_INT(823EE168, network_send_packet, {
    constexpr uint32_t kMostBytes = 1536;
    const uint32_t sender = ctx.r3.u32, packet = ctx.r4.u32, address = ctx.r5.u32;
    GuestFrame frame(ctx, base, 2112);
    const uint32_t order = frame.Address(0);  // {1, a byte, +8 the address, +28 how many bytes, +32 the bytes, .., +1568 0}
    Store32(order, 1);
    Store8(order + 4, 0);
    Store32(order + 1568, 0);
    Copy(order + 8, address, 20);
    const uint32_t bytes = Load32(packet + 8);
    Store32(order + 28, bytes);
    // Too big for a packet: it isn't sent at all
    if (bytes > kMostBytes)
        return ctx.r3.u32;
    Call(ctx, base, memory_copy, order + 32, Load32(packet), bytes);
    Call(ctx, base, link_send_packet_now, sender, order);
    return ctx.r3.u32;
})

// Writes those of the session's parameters into a message that a console doesn't have yet.
//   In:  r3 the parameters {.., +0x62A28 47 addresses of parameters {functions, .., +16 for whom, .., +24 for each console: it has this
//        one, .., +40 bit 0: it was set}}; r4 which console; r5 1 = only those that are for everyone; r6 the message; r7 unused; r8 where
//        to put which ones are in it (64 bits); r9 where to put how many bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823F8E70, session_parameters_write, {
    constexpr uint32_t kList = 0x62A28, kParameters = 47, kMostBytes = 6144, kForEveryone = 1;
    constexpr uint32_t kWrite = 28, kGetBytes = 32;  // two of a parameter's own functions
    const uint32_t parameters = ctx.r3.u32, console = ctx.r4.u32, whichOut = ctx.r8.u32, bytesOut = ctx.r9.u32;
    const bool isForEveryone = True(ctx.r5.u32);
    uint32_t to = ctx.r6.u32, bytes = 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    uint64_t which = Load64(whichOut);
    for (uint32_t i = 0; i < kParameters; ++i)
    {
        const uint32_t parameter = Load32(parameters + kList + i * 4);
        const bool isNews = (Load32(parameter + 40) & 1) != 0 && Load8(parameter + 24 + console) == 0;
        if (!isNews || (isForEveryone && Load32(parameter + 16) != kForEveryone))
            continue;
        // Each one begins with 4 bytes for the address of what follows. That is only of use while it is written: afterwards it is 0
        const uint32_t size = CallMethod(ctx, base, parameter, kGetBytes) + 4;
        if (int32_t(bytes + size) >= int32_t(kMostBytes))
            break;  // the message is full: the rest comes with the next one
        Store32(to, to + 4);
        CallMethod(ctx, base, parameter, kWrite, console, to + 4);
        Store32(to, 0);
        bytes += size;
        to += size;
        which |= uint64_t(1) << i;
    }
    Store64(whichOut, which);
    Store32(bytesOut, bytes);
    return ctx.r3.u32;
})

// As the host: sends the session's parameters that changed to each of the other consoles.
//   In:  r3 the parameters
// (name unconfirmed)
H3_REPLACE_INT(823F7AE0, session_parameters_send_changes, {
    constexpr uint32_t kMessage = 34, kMessageBytes = 6176, kIsJoining = 4, kIsHost = 8;
    const uint32_t parameters = ctx.r3.u32, hadFirstAt = parameters + kHadFirstAt;
    GuestFrame frame(ctx, base, 6352);
    // The message {the session's number for the system, +8 1 for the first one, +16 which are set, +24 which follow, +32 those}
    const uint32_t bytesAt = frame.Address(0), whichAt = frame.Address(8), message = frame.Address(16);
    const uint32_t peers = Load32(parameters + kSessionAt) + 32, own = Load32(peers + 19060);
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, peers); peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, peers,
        peer))
    {
        const uint32_t stateAt = peers + peer * 280 + 76;
        // Not to this console itself, not to one that isn't far enough yet, and not to one whose connection
        // is broken
        if (peer == own || int32_t(Load32(stateAt)) < int32_t(kIsJoining) || Load8(peers + (peer + 1589) * 12) != 0)
            continue;
        Store64(message, 0);
        // Begin with everything 0
        Call(ctx, base, memory_fill, message + 8, 0u, kMessageBytes - 8);
        Store64(whichAt, 0);
        Store32(bytesAt, 0);
        // All that is new for this console goes into one message: its parts one after the other, and a bit for each
        const uint32_t isGuest = Load32(stateAt) != kIsHost ? 1 : 0;
        Call(ctx, base, session_parameters_write, parameters, peer, isGuest, message + 32, kParameterBytes, whichAt, bytesAt);
        const uint64_t which = Load64(whichAt);
        if (which == 0)
            continue;
        const uint32_t session = Load32(parameters + kSessionAt), connections = Load32(parameters + kConnectionsAt);
        const uint32_t number = HasPeer(session, peer) ? PeerConnection(session, peer) : kNone;
        const uint32_t connection = Connection(connections, number);
        if (Load32(connection + kState) != kIsConnected)
            continue;
        if (True(Call(ctx, base, connection_is_too_full, connections, Load32(session + 16), number, kMessage)))
        {
            Owe(connection, kMessage);
            continue;
        }
        Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), message);
        const uint32_t peerBit = ShiftBit(peer);
        Store64(message + 24, which);
        Store8(message + 8, (Load32(hadFirstAt) & peerBit) == 0 ? 1 : 0);
        uint64_t areSet = Load64(message + 16);
        for (uint32_t i = 0; i < kParameters; ++i)
            if ((Load32(Load32(parameters + kParametersAt + i * 4) + 40) & 1) != 0)
                areSet |= uint64_t(1) << i;
        Store64(message + 16, areSet);
        Call(ctx, base, connection_send, connections, Load32(session + 16), number, 0u, kMessage, kMessageBytes, message);
        Store32(hadFirstAt, Load32(hadFirstAt) | peerBit);
        // Function +8 of a parameter hears that it was sent, +16 says whether the console has all of it now
        for (uint32_t i = 0; i < kParameters; ++i)
            if ((which >> i & 1) != 0)
            {
                const uint32_t parameter = Load32(parameters + kParametersAt + i * 4);
                CallMethod(ctx, base, parameter, 8, peer);
                if (True(CallMethod(ctx, base, parameter, 16, peer)))
                    Store8(parameter + peer + 24, 1);
            }
    }
    return ctx.r3.u32;
})

// As a guest: asks the host to change the session's parameters that this console wants to be different.
//   In:  r3 the parameters
// (name unconfirmed)
H3_REPLACE_INT(823F7DF0, session_parameters_send_requests, {
    constexpr uint32_t kMessage = 35, kMessageBytes = 6160, kIsRequested = 2;
    const uint32_t parameters = ctx.r3.u32;
    GuestFrame frame(ctx, base, 6272);
    const uint32_t message = frame.Address(0);  // {the session's number for the system, +8 which follow, +16 those}
    const uint32_t session = Load32(parameters + kSessionAt), host = Load32(session + 48);
    if (host == kNone || !HasPeer(session, host))
        return ctx.r3.u32;
    const uint32_t number = PeerConnection(session, host);
    if (number == kNone)
        return ctx.r3.u32;
    // Begin with everything 0
    Call(ctx, base, memory_fill, message, 0u, kMessageBytes);
    Call(ctx, base, system_session_get_id, Load32(session + kSystemNumber), message);
    // Function +44 of a parameter says how many bytes its request has, +40 writes it
    uint32_t to = message + 16, all = 0;
    for (uint32_t i = 0; i < kParameters; ++i)
    {
        const uint32_t parameter = Load32(parameters + kParametersAt + i * 4);
        if ((Load32(parameter + 40) & kIsRequested) == 0)
            continue;
        const uint32_t bytes = CallMethod(ctx, base, parameter, 44);
        all += bytes;
        if (all > kParameterBytes)
            break;
        CallMethod(ctx, base, parameter, 40, host, to);
        to += bytes;
        Store64(message + 8, Load64(message + 8) | uint64_t(1) << i);
    }
    if (Load64(message + 8) == 0)
        return ctx.r3.u32;
    const uint32_t connections = Load32(parameters + kConnectionsAt), connection = Connection(connections, number);
    if (Load32(connection + kState) != kIsConnected)
        return ctx.r3.u32;
    const uint32_t owner = Load32(Load32(parameters + kSessionAt) + 16);
    if (True(Call(ctx, base, connection_is_too_full, connections, owner, number, kMessage)))
    {
        Owe(connection, kMessage);
        return ctx.r3.u32;
    }
    Call(ctx, base, connection_send, connections, owner, number, 0u, kMessage, kMessageBytes, message);
    // Function +12 hears that the request was sent, +20 says whether it is finished with that
    for (uint32_t i = 0; i < kParameters; ++i)
        if ((Load64(message + 8) >> i & 1) != 0)
        {
            const uint32_t parameter = Load32(parameters + kParametersAt + i * 4);
            CallMethod(ctx, base, parameter, 12);
            if (True(CallMethod(ctx, base, parameter, 20)))
                Store32(parameter + 40, Load32(parameter + 40) & ~kIsRequested);
        }
    return ctx.r3.u32;
})

// Tells the system about the players of a session: who left, which places there are now, and who came.
//   In:  r3 which of the system's sessions; r4 the session's list of consoles and players
//   Out: r3 = 1 if all of that worked
// (name unconfirmed)
H3_REPLACE_INT(823FDBD8, system_session_update_players, {
    constexpr uint32_t kIsThere = 2, kPlayers16 = 16, kPlayerBytes = 312, kEntryBytes = 16;
    // Bits of an entry {the bits, +8 the player's number}
    constexpr uint32_t kIsUsed = 1, kHasKeptPlace = 2, kMayPlayOnline = 4;
    // Bits of the session: change it, it was changed, and two that end here
    constexpr uint32_t kChanges = 1u << 17, kWasChanged = 1u << 18, kEndsHere = 0x800, kEndsHereToo = 0x1000;
    // Where in the session: the question for the system (+64 how many players, +72 who, +200 whether on a kept place), the wanted
    // players, those that the system knows, those who come or go, and how many these are
    constexpr uint32_t kAsk = 16, kAskCount = 64, kAskNames = 72, kAskPrivate = 200;
    constexpr uint32_t kWantedPlayers = 368, kKnownPlayers = 1072, kNames = 1328, kFlags = 1456, kMoreFlags = 1472, kCount = 1488;
    const uint32_t which = ctx.r3.u32, list = ctx.r4.u32, session = SystemSession(which);
    GuestFrame frame(ctx, base, 64);
    const uint32_t firstAt = frame.Address(0), secondAt = frame.Address(4), wanted = session + kWantedPlayers;

    // The players that should be in it, each name once
    Call(ctx, base, memory_fill, wanted, 0u, 256u);
    uint32_t count = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, list); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524, list,
        i))
    {
        const uint32_t player = list + i * kPlayerBytes;
        const uint64_t name = Load64(player + 4624);
        bool isKnown = name == 0;
        for (uint32_t j = 0; j < count && !isKnown; ++j)
            isKnown = Load64(wanted + j * kEntryBytes + 8) == name;
        if (isKnown)
            continue;
        const uint32_t entry = wanted + count * kEntryBytes;
        Store64(entry + 8, name);
        uint32_t bits = (Load16(entry) | kIsUsed) & ~(kMayPlayOnline | kHasKeptPlace);
        if (Load8(player + 4633) != 0)
            bits |= kMayPlayOnline;
        if (Load8(player + 4552) == 0)
            bits |= kHasKeptPlace;
        Store16(entry, bits);
        ++count;
    }

    // Who left
    bool worked = true;
    if (True(Call(ctx, base, system_session_collect_leaving_players, which)))
    {
        if (Load32(session) == kIsThere)
        {
            const int32_t names = int32_t(Load32(session + kCount));
            uint32_t leaving = 0;
            for (int32_t i = 0; i < names; ++i)
                if (Load8(session + kFlags + uint32_t(i)) != 0)
                    Store64(session + kAskNames + leaving++ * 8, Load64(session + kNames + uint32_t(i) * 8));
            Store32(session + kAskCount, leaving);
            if (leaving != 0)
                worked = Call(ctx, base, XSessionLeaveRemote, Load32(session + 712), leaving, session + kAskNames, 0u) == 0;
        }
        if (const uint32_t names = Load32(session + kCount); names != 0)
            Call(ctx, base, session_player_list_remove, session + kKnownPlayers, kPlayers16, session + kNames, names);
        Store32(session + kCount, 0);
    }

    // The session itself
    if (worked && Load32(session) == kIsThere && Load32(session + 360) != 0)
    {
        if ((Load32(session + 8) & kWasChanged) == 0)
        {
            const uint32_t kind = Call(ctx, base, system_session_get_wished_places, session + 272, session + 976, firstAt, secondAt);
            worked = Call(ctx, base, XSessionModify, Load32(session + 360), kind, Load32(secondAt), Load32(firstAt), 0u) == 0;
            if ((Load32(session + 8) & kChanges) != 0)
                Store32(session + 8, Load32(session + 8) | kWasChanged);
        }
        const uint32_t kind = Load16(session + 628), open = Load32(session + 632), closed = Load32(session + 636);
        Store16(session + 980, kind);
        Store32(session + 984, open);
        Store32(session + 988, closed);
    }

    // Who came
    if (worked && True(Call(ctx, base, system_session_collect_coming_players, which)))
    {
        if (Load32(session) == kIsThere)
        {
            Call(ctx, base, system_session_task_set_players, session + kAsk, Load32(session + kCount), session + kNames, session + kFlags,
                 session + kMoreFlags);
            if (const uint32_t coming = Load32(session + kAskCount); coming != 0)
                worked = Call(ctx, base, XSessionJoinRemote, Load32(session + 712), coming, session + kAskNames, session + kAskPrivate, 0u) == 0;
        }
        Call(ctx, base, system_session_note_players_in, which);
    }
    Store32(session + 8, Load32(session + 8) & ~(kEndsHere | kEndsHereToo));
    return worked ? 1 : 0;
})

// Gets the description of a session with which another console can find it.
//   In:  r3 which of the system's sessions; r4 1: the one it is moving to, if there is one; r5 where to put it (60 bytes), or 0;
//        r6 where to put the session's number, or 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(823FE230, system_session_get_description, {
    constexpr uint32_t kIsReady = 1u << 4, kMoves = 1u << 6, kHasNext = 1u << 7, kNextIsBad = 1u << 9;
    const uint32_t which = ctx.r3.u32, wantsNext = ctx.r4.u32, out = ctx.r5.u32, numberOut = ctx.r6.u32, session = SystemSession(which);
    GuestFrame frame(ctx, base, 32);
    // No such session, or the service hasn't set it up yet
    if (which == kNone)
        return 0;
    const uint32_t bits = Load32(session + 8);
    if ((bits & kIsReady) == 0)
        return 0;
    if (out != 0)
    {
        // While the session moves to another leader there are two descriptions: the one now (+992) and the next one (+1494)
        const bool isNext = True(wantsNext) && (bits & kMoves) != 0 && (bits & kHasNext) != 0 && (bits & kNextIsBad) == 0;
        Call(ctx, base, memory_copy, out, session + (isNext ? 1494 : 992), 60u);
    }
    if (numberOut != 0)
        Store32(numberOut, Load32(session + 4));
    return 1;
})
