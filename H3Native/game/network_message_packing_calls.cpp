// The messages that consoles send each other for a game over the network: how each one is packed into a packet, bit by bit, and taken
// out again. A session is a group of consoles that play together; one of them is the host, who decides.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "cseries/bit_streams.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820A2810, player_action_write);
H3_GAME_FUNCTION(820A2EB0, player_action_read);
H3_GAME_FUNCTION(820A55F0, tick_update_write);
H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820A5A00, simulation_update_read);
H3_GAME_FUNCTION(8211AAC8, record_end_both);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822454A8, match_changes_write);
H3_GAME_FUNCTION(823AE060, player_controls_are_nearly_equal);
H3_GAME_FUNCTION(823AE928, synchronous_updates_are_equal);
H3_GAME_FUNCTION(823C7550, broadcast_reply_write);
H3_GAME_FUNCTION(823C7DB0, broadcast_reply_read);
H3_GAME_FUNCTION(823C8568, bitstream_read_playlist_record);
H3_GAME_FUNCTION(823C8638, bitstream_write_player_properties);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823D3508, session_get_shared_time);
H3_GAME_FUNCTION(823F66F8, session_parameters_read_update);  // network_message_parameters_update_read_helper
H3_GAME_FUNCTION(823F6840, session_parameters_read_request);  // network_message_parameters_request_read_helper
H3_GAME_FUNCTION(82422FF8, join_request_read);
H3_GAME_FUNCTION(82423C70, join_players_write);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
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
}

// Packs the message "ping" into a packet for another console. It asks another console to answer at once, which shows how long a message
// is under way.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EED60, network_message_ping_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message)), 16u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 32u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 8)));
    return packet;
})

// Takes the message "ping" out of a packet and checks it. It asks this console to answer at once.
//   In:  r3 the packet
//        r5 message: filled in here: {number of the ping (2 bytes), +4 when it was sent, +8 (byte) one more question}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EEDA8, network_message_ping_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(message, number);
    const uint32_t time = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message + 4, time);
    const uint32_t wantsQuality = Call(ctx, base, bitstream_read_bool, packet);
    Store8(message + 8, wantsQuality);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "pong" into a packet for another console. It is the answer to a "ping".
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EEE48, network_message_pong_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message)), 16u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 2u);
    return packet;
})

// Takes the message "pong" out of a packet and checks it. It is the answer to a "ping"; the time since then is how long messages take.
//   In:  r3 the packet
//        r5 message: filled in here: {number of the ping (2 bytes), +4 the time that stood in the ping, +8 0 to 2}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EEE98, network_message_pong_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(message, number);
    const uint32_t time = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message + 4, time);
    const uint32_t quality = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(message + 8, quality);
    // Did the packet end too early?
    // Two bits could also hold a 3, which doesn't exist
    return IsBroken(packet) || int32_t(quality) < 0 || int32_t(quality) >= 3 ? 0 : 1;
})

// Packs the message "broadcast-search" into a packet for another console. It asks all consoles in the local network whether they have a
// game to join.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EEF58, network_message_broadcast_search_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message)), 16u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 64u);
    return packet;
})

// Takes the message "broadcast-search" out of a packet and checks it. Somebody in the local network looks for games.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EEF98, network_message_broadcast_search_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(message, result);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 64u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "broadcast-reply" into a packet for another console. It answers a search and describes the game that is played here.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF028, network_message_broadcast_reply_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message)), 16u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 64u);
    return Call(ctx, base, broadcast_reply_write, packet, message + 16);
})

// Takes the message "broadcast-reply" out of a packet and checks it. It describes a game in the local network.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF070, network_message_broadcast_reply_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(message, result);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 64u);
    const uint32_t hasDescription = Call(ctx, base, broadcast_reply_read, packet, message + 16);
    if (uint32_t(uint8_t(hasDescription)) != 0)
    {
        // Did the packet end too early?
        if (!IsBroken(packet))
            return 1;
    }
    return 0;
})

// Packs the message "connect-request" into a packet for another console. It asks another console for a lasting connection.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF290, network_message_connect_request_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 4u);
    return packet;
})

// Takes the message "connect-request" out of a packet and checks it. Another console wants a lasting connection.
//   In:  r3 the packet
//        r5 message: filled in here: {the number of the request, +4 four bits}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF2D0, network_message_connect_request_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t request = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message, request);
    const uint32_t bits = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store32(message + 4, bits);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "connect-refuse" into a packet for another console. It says no to a "connect-request", and why.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF360, network_message_connect_refuse_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 3u);
    return packet;
})

// Takes the message "connect-refuse" out of a packet and checks it. The other console doesn't want the connection.
//   In:  r3 the packet
//        r5 message: filled in here: {the number of the request, +4 why not}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF3A0, network_message_connect_refuse_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t request = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message, request);
    const uint32_t reason = Call(ctx, base, bitstream_read_bits, packet, 3u);
    Store32(message + 4, reason);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "connect-establish" into a packet for another console. It says yes to a "connect-request": both numbers of the
// connection are in it.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF430, network_message_connect_establish_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 32u);
    return packet;
})

// Takes the message "connect-establish" out of a packet and checks it. The other console agrees to the connection.
//   In:  r3 the packet
//        r5 message: filled in here: {the number of the request, +4 the number that the other side has given the connection}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF470, network_message_connect_establish_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t request = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message, request);
    const uint32_t answerNumber = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message + 4, answerNumber);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "connect-closed" into a packet for another console. It ends a connection, and says why.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF500, network_message_connect_closed_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 5u);
    return packet;
})

// Takes the message "connect-closed" out of a packet and checks it. The other console has ended the connection.
//   In:  r3 the packet
//        r5 message: filled in here: {the two numbers of the connection, +8 why it was closed}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF550, network_message_connect_closed_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t remoteNumber = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message, remoteNumber);
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message + 4, number);
    const uint32_t reason = Call(ctx, base, bitstream_read_bits, packet, 5u);
    Store32(message + 8, reason);
    // Did the packet end too early?
    // There are 20 reasons
    return IsBroken(packet) || int32_t(reason) < 0 || int32_t(reason) >= 20 ? 0 : 1;
})

// Packs the message "join-request" into a packet for another console. It asks the host to let this console and its players into the
// session. It names the version of the game, who the consoles and players are that want to come together, and what they know about their
// connections.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EF768, network_message_join_request_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kConsoleBytes = 56, kPlayerBytes = 64;
    const auto Bits = [&](uint32_t number, uint32_t bits) { Call(ctx, base, bitstream_write_bits, packet, number, bits); };
    const auto YesOrNo = [&](uint32_t at) { Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(at))); };
    const auto Bytes = [&](uint32_t at, uint32_t count) { Call(ctx, base, bitstream_write_memory, packet, at, count * 8); };
    // The version, and the numbers of the session and of this request
    Bits(Load16(message), 16);
    Bits(Load32(message + 4) & 0xFFFF, 16);
    Bits(Load32(message + 8) & 0xFFFF, 16);
    Bytes(message + 12, 8);
    Bytes(message + 24, 8);
    Bytes(message + 32, 8);
    // The consoles that come along {the address, +36 a number, +40 four numbers, or -1}. A number that is missing takes only one bit
    Bits(Load32(message + 40), 5);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(message + 40)); ++i)
    {
        const uint32_t console = message + 44 + i * kConsoleBytes;
        Bytes(console, 36);
        Bits(Load32(console + 36) & 0xFFFF, 16);
        for (uint32_t at = console + 40; at < console + kConsoleBytes; at += 4)
        {
            const bool isThere = Load32(at) != kNone;
            Call(ctx, base, bitstream_write_bool, packet, isThere ? 1u : 0u);
            if (isThere)
                Bits(Load32(at), 4);
        }
    }
    // The players that come along
    Bits(Load32(message + 940), 5);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(message + 940)); ++i)
    {
        const uint32_t player = message + 944 + i * kPlayerBytes;
        Bytes(player, 8);
        Bytes(player + 8, 8);
        for (uint32_t j = 0; j < 5; ++j)
            YesOrNo(player + 16 + j);
        // The experience, if it is known
        if (Load8(player + 20) != 0)
        {
            Bits(Load32(player + 24), 17);
            Bits(Load32(player + 28) & 0x3FFFF, 18);
            Bits(Load32(player + 32), 6);
        }
        // And the results of the player so far
        YesOrNo(player + 36);
        if (Load8(player + 36) != 0)
        {
            Bits(Load16(player + 38), 16);
            Bits(Load32(player + 40), 32);
            Bits(Load32(player + 44), 32);
            Bits(Load32(player + 48), 6);
            Bits(Load32(player + 52), 17);
            Bits(Load32(player + 56), 17);
            Bits(Load32(player + 60), 17);
        }
    }
    YesOrNo(message + 1968);
    Bits(Load32(message + 1972), 2);
    // The last part belongs to one kind of join only
    if (Load32(message + 1972) != 2)
        return packet;
    Bits(Load32(message + 1976), 10);
    Bits(Load32(message + 1980), 13);
    Bits(Load32(message + 1984), 2);
    if (Load32(message + 1984) == 1)
    {
        Bits(Load32(message + 1988), 6);
        Bits(Load32(message + 1992), 6);
    }
    Call(ctx, base, join_players_write, packet, message + 1996);
    return packet;
})

// Takes the message "join-request" out of a packet and checks it. Another console and its players want to come into the session.
//   In:  r3 the packet
//        r5 message: filled in here: {kind of protocol (2 bytes), +4 newest and +8 oldest version of the program that fits, +12 the session, +24 ..,
//        +32 .., +40 how many consoles, +44 the consoles, 56 bytes each: {address (36 bytes), +36 a number, +40 for each of the four users which
//        player of the request it is, or -1}, +940 how many players, +944 the players, 64 bytes each: {who it is (8 bytes), +8 the account,
//        +16 four bytes with 0 or 1, +20 the experience, +36 the results of a playlist}, +1968 (byte) .., +1972 kind of join, +1976 the rest}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EF9F0, network_message_join_request_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kConsoleBytes = 56, kPlayerBytes = 64, kLastKind = 2, kSign = 0x20000;
    const auto Bits = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, packet, bits); };
    const auto Bytes = [&](uint32_t to, uint32_t count) { Call(ctx, base, bitstream_read_raw, packet, to, count * 8); };
    const auto YesOrNo = [&](uint32_t to) { Store8(to, Call(ctx, base, bitstream_read_bool, packet)); };
    // The versions, the session, and two more numbers of 8 bytes
    Store16(message, Bits(16));
    Store32(message + 4, Signed16(Bits(16)));
    Store32(message + 8, Signed16(Bits(16)));
    Bytes(message + 12, 8);
    Bytes(message + 24, 8);
    Bytes(message + 32, 8);
    // The consoles that come along
    Store32(message + 40, Bits(5));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(message + 40)); ++i)
    {
        const uint32_t console = message + 44 + i * kConsoleBytes;
        Bytes(console, 36);
        Store32(console + 36, Signed16(Bits(16)));
        for (uint32_t at = console + 40; at < console + kConsoleBytes; at += 4)
            Store32(at, True(Call(ctx, base, bitstream_read_bool, packet)) ? Bits(4) : kNone);
    }
    // The players that come along. After one that makes no sense, only the beginning of the others is read
    bool isGood = true;
    Store32(message + 940, Bits(5));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(message + 940)); ++i)
    {
        const uint32_t player = message + 944 + i * kPlayerBytes;
        Bytes(player, 8);
        Bytes(player + 8, 8);
        // Only the second and the third are known: whether the player comes in any case, and whether somebody has invited them
        for (uint32_t j = 0; j < 4; ++j)
            YesOrNo(player + 16 + j);
        if (!isGood)
            continue;
        // The experience, if it is known. The penalty may be below zero: its highest bit is the sign
        YesOrNo(player + 20);
        if (Load8(player + 20) != 0)
        {
            Store32(player + 24, Bits(17));
            const uint32_t penalty = Bits(18);
            Store32(player + 28, (penalty & kSign) != 0 ? penalty | ~(kSign * 2 - 1) : penalty);
            Store32(player + 32, Bits(6));
        }
        // And the results of the player so far
        isGood = True(Call(ctx, base, bitstream_read_playlist_record, packet, player + 36));
    }
    YesOrNo(message + 1968);
    Store32(message + 1972, Bits(2));
    // The last part belongs to one kind of join only
    if (isGood && Load32(message + 1972) == kLastKind)
        isGood = True(Call(ctx, base, join_request_read, packet, message + 1976));
    // Is everything there, and did the packet not end too early?
    return isGood && !IsBroken(packet) ? 1 : 0;
})

// Packs the message "peer-connect" into a packet for another console. It asks a console of the same session for a direct connection,
// without the host in between.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EFCF8, network_message_peer_connect_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message)), 16u);
    Call(ctx, base, bitstream_write_memory, packet, message + 4, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 16, 64u);
    return packet;
})

// Takes the message "peer-connect" out of a packet and checks it. A console of the same session wants a direct connection.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EFD48, network_message_peer_connect_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store16(message, result);
    Call(ctx, base, bitstream_read_raw, packet, message + 4, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 16, 64u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "join-abort" into a packet for another console. It takes back a "join-request".
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EFDF0, network_message_join_abort_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 64u);
    return packet;
})

// Takes the message "join-abort" out of a packet and checks it. The console that wanted to join doesn't want to any more.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EFE30, network_message_join_abort_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 64u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "join-refuse" into a packet for another console. It says no to a "join-request", and why.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EFEC0, network_message_join_refuse_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 5u);
    return packet;
})

// Takes the message "join-refuse" out of a packet and checks it. The host doesn't let this console in.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823EFF00, network_message_join_refuse_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 5u);
    Store32(message + 8, result);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs a message into a packet that holds nothing but the number of the session. Six messages are like that: "leave-session",
// "leave-acknowledge", "session-disband" (the session ends for all), "host-transition", "peer-reestablish" and "peer-establish".
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823EFF90, network_message_session_id_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    return packet;
})

// Takes the message "leave-session" or "leave-acknowledge" out of a packet: a console leaves the session, or hears that it may go.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete
H3_REPLACE_INT(823EFFA0, network_message_leave_session_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "session-boot" into a packet for another console. It tells a console that it is thrown out of the session, and why.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F0010, network_message_session_boot_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 4u);
    return packet;
})

// Takes the message "session-boot" out of a packet and checks it. This console is thrown out of the session.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F0050, network_message_session_boot_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store32(message + 8, result);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Takes the message "host-handoff" or "peer-handoff" out of a packet: another console shall be the host from now on.
//   In:  r3 the packet
//        r5 the message, filled in here: +0 the session, +8 the address of the new host, +44 its number
//   Out: r3 = 1 if the packet was complete
H3_REPLACE_INT(823F00E0, network_message_handoff_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store16(message + 44, result);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 288u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "host-handoff" or "peer-handoff" into a packet: another console shall be the host from now on.
//   In:  r3 the packet
//        r5 the message: +0 the session, +8 the address of the new host, +44 its number
H3_REPLACE_INT(823F0188, network_message_handoff_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, SignedShort(message + 44), 4u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 288u);
    return packet;
})

// Packs the message "host-reestablish" into a packet for another console. A new host tells the others that the session goes on with it.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F01D8, network_message_host_reestablish_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 16, 288u);
    Call(ctx, base, bitstream_write_memory, packet, message + 52, 128u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 68), 1u);
    return packet;
})

// Takes the message "host-reestablish" out of a packet and checks it. The session goes on with a new host.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F0240, network_message_host_reestablish_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 16, 288u);
    Call(ctx, base, bitstream_read_raw, packet, message + 52, 128u);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 1u);
    Store32(message + 68, result);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "host-decline" into a packet for another console. It answers somebody who takes this console for the host: it isn't,
// but it may know who is.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F0300, network_message_host_decline_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 8)));
    // Does this console know the session at all?
    if (Load8(message + 8) == 0)
        return packet;
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 9)));
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 10)));
    // And the address of its host?
    if (Load8(message + 10) == 0)
        return packet;
    Call(ctx, base, bitstream_write_memory, packet, message + 12, 288u);
    return packet;
})

// Takes the message "host-decline" out of a packet and checks it. The console that was asked is not the host; it may say who is.
//   In:  r3 the packet
//        r5 message: filled in here: {the session, +8 (byte) it is known here, +9 (byte) .., +10 (byte) the host is known, +12 its address}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F0370, network_message_host_decline_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t knowsSession = Call(ctx, base, bitstream_read_bool, packet);
    Store8(message + 8, knowsSession);
    // It knows the session
    if (True(knowsSession))
    {
        const uint32_t isMember = Call(ctx, base, bitstream_read_bool, packet);
        Store8(message + 9, isMember);
        const uint32_t knowsHost = Call(ctx, base, bitstream_read_bool, packet);
        Store8(message + 10, knowsHost);
        // And the address of its host
        if (True(knowsHost))
            Call(ctx, base, bitstream_read_raw, packet, message + 12, 288u);
    }
    return IsBroken(packet) ? 0 : 1;
})

// Takes a message out of a packet that holds nothing but the number of the session: "session-disband", "host-transition",
// "peer-reestablish" or "peer-establish".
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete
H3_REPLACE_INT(823F0440, network_message_session_id_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "election" into a packet for another console. The host is gone. Each console sends the others how good its
// connections are, so that they can agree on a new host.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F04B8, network_message_election_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 288u);
    // Its own number of points, and how many others it can reach
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 624), 16u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 44), 5u);
    if (int32_t(Load32(message + 44)) <= 0)
        return packet;
    uint32_t stream = packet;
    // The address and the points of each of them
    for (uint32_t console = 0; int32_t(console) < int32_t(Load32(message + 44)); ++console)
    {
        const uint32_t quality = message + 628 + console * 4;
        const uint32_t address = message + 48 + console * 36;
        Call(ctx, base, bitstream_write_memory, stream, address, 288u);
        Call(ctx, base, bitstream_write_bits, stream, Load32(quality), 16u);
    }
    return stream;
})

// Packs the message "election-refuse" into a packet for another console. It says no to an "election", and why; it can name the console
// that is the host already.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F0658, network_message_election_refuse_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 4u);
    // Is there an address of the host? Then it follows
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 12)));
    if (Load8(message + 12) == 0)
        return packet;
    Call(ctx, base, bitstream_write_memory, packet, message + 13, 288u);
    return packet;
})

// Packs the message "time-synchronize" into a packet for another console. Two consoles set their clocks to each other. The first sends
// its time; the second sends it back with its own.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F0798, network_message_time_synchronize_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 24), 1u);
    // This is the answer: the time of the question, when it arrived here, and the time now
    if (Load32(message + 24) >= 1)
    {
        const uint32_t clock = Call(ctx, base, session_get_shared_time, message);
        Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 32u);
        Call(ctx, base, bitstream_write_bits, packet, Load32(message + 16), 32u);
        Call(ctx, base, bitstream_write_bits, packet, clock, 32u);
        return packet;
    }
    // This is the question
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Call(ctx, base, bitstream_write_bits, packet, now, 32u);
    return packet;
})

// Takes the message "time-synchronize" out of a packet and checks it. Two consoles set their clocks to each other.
//   In:  r3 the packet
//        r5 message: filled in here: {the session, +8 when it was asked, +12 when the answer came back, +16 when the question came to the host,
//        +20 when the host has answered, +24 0 the question, 1 the answer}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F0828, network_message_time_synchronize_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t isAnswer = Call(ctx, base, bitstream_read_bits, packet, 1u);
    Store32(message + 24, isAnswer);
    const uint32_t isGood = IsBroken(packet) || int32_t(isAnswer) < 0 || int32_t(isAnswer) >= 2 ? 0u : 1u;
    if (!True(isGood))
        return isGood;
    // The answer holds three times. With the time now, session_message_time_synchronize works out how far the clocks are apart
    if (isAnswer >= 1)
    {
        const uint32_t askTime = Call(ctx, base, bitstream_read_bits, packet, 32u);
        Store32(message + 8, askTime);
        const uint32_t now = Call(ctx, base, system_milliseconds);
        Store32(message + 12, now);
        const uint32_t hostArrival = Call(ctx, base, bitstream_read_bits, packet, 32u);
        Store32(message + 16, hostArrival);
        const uint32_t hostTime = Call(ctx, base, bitstream_read_bits, packet, 32u);
        Store32(message + 20, hostTime);
        return isGood;
    }
    // The question holds one time; note when it arrived
    const uint32_t askTimeToo = Call(ctx, base, bitstream_read_bits, packet, 32u);
    Store32(message + 8, askTimeToo);
    Store32(message + 12, kNone);
    const uint32_t clock = Call(ctx, base, session_get_shared_time, message);
    Store32(message + 20, kNone);
    Store32(message + 16, clock);
    return isGood;
})

// Empties the times in the message "time-synchronize" before it is used.
//   In:  r5 the message
//   Out: r3 = always 1
H3_REPLACE_INT(823F0948, network_message_time_synchronize_begin, {
    const uint32_t message = ctx.r5.u32;
    Store32(message + 8, kNone);
    Store32(message + 12, kNone);
    Store32(message + 16, kNone);
    Store32(message + 20, kNone);
    return 1;
})

// Packs the message "delegate-leadership" into a packet for another console. It asks the host to make somebody else the leader of the
// group.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F2538, network_message_delegate_leadership_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 288u);
    return packet;
})

// Takes the message "delegate-leadership" out of a packet and checks it. Somebody else shall be the leader of the group.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2578, network_message_delegate_leadership_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 288u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "boot-machine" into a packet for another console. It asks the host to throw a console out of the session.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F2608, network_message_boot_machine_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 4u);
    Call(ctx, base, bitstream_write_memory, packet, message + 12, 288u);
    return packet;
})

// Takes the message "boot-machine" out of a packet and checks it. A console shall be thrown out of the session.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2658, network_message_boot_machine_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 4u);
    Store32(message + 8, result);
    Call(ctx, base, bitstream_read_raw, packet, message + 12, 288u);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "player-add" into a packet for another console. It asks the host to take one more player of this console into the
// session.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F2700, network_message_player_add_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    // For which controller, and who it is
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 2u);
    Call(ctx, base, bitstream_write_memory, packet, message + 12, 64u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 20), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 24), 2u);
    Call(ctx, base, bitstream_write_player_properties, packet, message + 32, 0u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 232), 32u);
    return packet;
})

// Takes the message "player-add" out of a packet and checks it. A console wants to bring in one more player.
//   In:  r3 the packet
//        r5 message: filled in here: {the session, +8 which of the four users, +12 who it is (8 bytes), +20 the user's number, +24 the controller,
//        +32 the look and other properties of the player, +232 the voice settings}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2780, network_message_player_add_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kUsers = 4, kControllers = 4;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Store32(message + 8, Call(ctx, base, bitstream_read_bits, packet, 2u));
    Call(ctx, base, bitstream_read_raw, packet, message + 12, 64u);
    Store32(message + 20, Call(ctx, base, bitstream_read_bits, packet, 32u));
    Store32(message + 24, Call(ctx, base, bitstream_read_bits, packet, 2u));
    // The player's name, look and so on; then the voice settings
    const bool areGood = True(Call(ctx, base, bitstream_read_player_properties, packet, message + 32, 0u));
    Store32(message + 232, Call(ctx, base, bitstream_read_bits, packet, 32u));
    return areGood && !IsBroken(packet) && Load32(message + 8) < kUsers && Load32(message + 24) < kControllers ? 1 : 0;
})

// Packs the message "player-refuse" into a packet for another console. It says no to a "player-add", and why.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F28C8, network_message_player_refuse_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_memory, packet, message + 8, 64u);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 16), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 20), 5u);
    return packet;
})

// Takes the message "player-refuse" out of a packet and checks it. The host doesn't take the player.
//   In:  r3 the packet
//        r5 message: filled in here: {the session, +8 who it is (8 bytes), +16 which of the four users, +20 why not}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2920, network_message_player_refuse_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Call(ctx, base, bitstream_read_raw, packet, message + 8, 64u);
    // Read it from the packet, each number with as many bits as it was written with
    const uint32_t user = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(message + 16, user);
    const uint32_t reason = Call(ctx, base, bitstream_read_bits, packet, 5u);
    Store32(message + 20, reason);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})

// Packs the message "player-remove" into a packet for another console. It takes a player of this console out of the session.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F29D8, network_message_player_remove_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 2u);
    return packet;
})

// Takes the message "player-remove" out of a packet and checks it. A console takes one of its players out of the session.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2A18, network_message_player_remove_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    const uint32_t seat = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(message + 8, seat);
    // Did the packet end too early?
    return IsBroken(packet) || int32_t(seat) < 0 || int32_t(seat) >= 4 ? 0 : 1;
})

// Packs the message "player-properties" into a packet for another console. It tells the host that a player has changed their name, look or
// settings.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F2AC8, network_message_player_properties_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 64u);
    // For which controller, and what is new
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 12), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 16), 2u);
    Call(ctx, base, bitstream_write_player_properties, packet, message + 24, 0u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 224), 32u);
    return packet;
})

// Takes the message "player-properties" out of a packet and checks it. A player has changed their name, look or settings.
//   In:  r3 the packet
//        r5 message: filled in here: {the session, +8 which of the four users, +12 the user's number, +16 the controller, +24 the look and other
//        properties of the player, +224 the voice settings}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2B38, network_message_player_properties_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kUsers = 4, kControllers = 4;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, packet, message, 64u);
    Store32(message + 8, Call(ctx, base, bitstream_read_bits, packet, 2u));
    Store32(message + 12, Call(ctx, base, bitstream_read_bits, packet, 32u));
    Store32(message + 16, Call(ctx, base, bitstream_read_bits, packet, 2u));
    // The player's name, look and so on; then the voice settings
    const bool areGood = True(Call(ctx, base, bitstream_read_player_properties, packet, message + 24, 0u));
    Store32(message + 224, Call(ctx, base, bitstream_read_bits, packet, 32u));
    return areGood && !IsBroken(packet) && Load32(message + 8) < kUsers && Load32(message + 16) < kControllers ? 1 : 0;
})

// Takes the message "parameters-update" out of a packet and checks it. The host sends new values that all consoles of the session share.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F2FB0, network_message_parameters_update_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    return Call(ctx, base, session_parameters_read_update, packet, message);
})

// Takes the message "parameters-request" out of a packet and checks it. A console would like the host to change some of the shared
// values.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F3050, network_message_parameters_request_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    return Call(ctx, base, session_parameters_read_request, packet, message);
})

// Packs the message "view-establishment" into a packet for another console. Two consoles agree step by step that they are ready to send
// each other the state of the game.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3058, network_message_view_establishment_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 3u);
    Call(ctx, base, bitstream_write_bool, packet, (Load32(message + 4) != kNone ? 1u : 0u));
    const uint32_t signature = Load32(message + 4);
    // A number only if there is one
    if (signature != kNone)
        Call(ctx, base, bitstream_write_bits, packet, signature, 32u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message + 8)));
    // The list of all that can be sent, to see that both have the same
    if (Load8(message + 8) == 0)
        return packet;
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 12), 7u);
    const uint32_t wordCount = Load32(message + 12);
    if (int32_t(wordCount) <= 0)
        return packet;
    Call(ctx, base, bitstream_write_memory, packet, message + 16, wordCount << 3);
    return packet;
})

// Takes the message "view-establishment" out of a packet and checks it. Two consoles agree step by step that they are ready to send each
// other the state of the game.
//   In:  r3 the packet
//        r5 message: filled in here: {which step, +4 the number of the attempt or -1, +8 (byte) there is a list, +12 how many bytes, +16 the list}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F30F0, network_message_view_establishment_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSteps = 6, kMostEntries = 60;
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, packet, bits); };
    const auto ReadFlag = [&] { return Call(ctx, base, bitstream_read_bool, packet); };
    Store32(message, Read(3));
    Store32(message + 4, True(ReadFlag()) ? Read(32) : kNone);
    const uint32_t hasList = ReadFlag();
    Store8(message + 8, hasList);
    // The list of all that can be sent, one byte each
    if (True(hasList))
    {
        const uint32_t count = Read(7);
        Store32(message + 12, count);
        if (count != 0 && count <= kMostEntries)
            Call(ctx, base, bitstream_read_raw, packet, message + 16, count * 8);
    }
    // Has something gone wrong, or was more read than there is?
    if (IsBroken(packet))
        return 0;
    // Is it one of the six steps, a number that isn't below zero (or none), and a list that isn't too long?
    const uint32_t step = Load32(message), number = Load32(message + 4);
    if (step >= kSteps || (number != kNone && int32_t(number) < 0))
        return 0;
    return Load8(message + 8) == 0 || Load32(message + 12) <= kMostEntries ? 1 : 0;
})

// Packs the message "player-acknowledge" into a packet for another console. It tells the other console which of its players are in the
// game now.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3278, network_message_player_acknowledge_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 16u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 16u);
    uint32_t stream = packet;
    // Only the players that take part (one bit each) follow
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t playerId = message + 8 + player * 8;
        if ((ShiftBit(player) & Load32(message)) != 0)
            Call(ctx, base, bitstream_write_memory, stream, playerId, 64u);
    }
    return stream;
})

// Takes the message "player-acknowledge" out of a packet and checks it. The other console says which of its players are in the game now.
//   In:  r3 the packet
//        r5 message: filled in here: {one bit for each player that is there, +4 one bit for each that is ready, +8 who they are, 16 x 8 bytes}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F32E8, network_message_player_acknowledge_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t playersThere = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store32(message, playersThere);
    const uint32_t playersReady = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store32(message + 4, playersReady);
    // Only the players that take part (one bit each) follow
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t playerId = message + 8 + player * 8;
        if ((ShiftBit(player) & Load32(message)) != 0)
            Call(ctx, base, bitstream_read_raw, packet, playerId, 64u);
    }
    // Nobody can be ready who isn't there
    if (!IsBroken(packet) && (Load32(message + 4) & ~Load32(message)) == 0)
        return 1;
    return 0;
})

// Packs the message "synchronous-update" into a packet for another console. It holds all that happened in one tick, so that each console
// works out the same game from it.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F33D0, network_message_synchronous_update_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, tick_update_write, packet, message);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(message + 5288)), 3u);
    // From time to time the checksums of the whole game follow, to see whether the consoles still agree
    if (((uint32_t(Load16(message + 5288)) >> 2) & 1) == 0)
        return packet;
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 5292), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 5296), 32u);
    return packet;
})

// Takes the message "synchronous-update" out of a packet and checks it. It holds all that happened in one tick of a game that runs the
// same way on all consoles.
//   In:  r3 the packet
//        r5 message: filled in here: {what happened in this tick, +5288 (2 bytes) bits, bit 2: there are checksums, +5292 and +5296 these}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F3448, network_message_synchronous_update_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isRunning = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    // Only while a game runs that takes such updates
    if (!True(isRunning) && Load8(kLevelIsKept) == 0)
        return 0;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm) && Load32(TlsSlot(ctx, kGame) + 16) == 2 && Load32(TlsSlot(ctx, kGame) + 4) == 0)
        return 0;
    // The actions of the players and what else happened
    const uint32_t isRead = Call(ctx, base, simulation_update_read, packet, message);
    const uint32_t parts = Call(ctx, base, bitstream_read_bits, packet, 3u);
    Store16(message + 5288, uint32_t(uint16_t(parts)));
    // Checksums of the whole game, if there are any
    if (((uint32_t(uint16_t(parts)) >> 2) & 1) != 0)
    {
        const uint32_t checksum = Call(ctx, base, bitstream_read_bits, packet, 32u);
        Store32(message + 5292, checksum);
        const uint32_t secondChecksum = Call(ctx, base, bitstream_read_bits, packet, 32u);
        Store32(message + 5296, secondChecksum);
    }
    const uint32_t isGood = IsBroken(packet) || !True(isRead) ? 0u : 1u;
    // Read, but useless: give back what it has taken
    if (True(isRead) && !True(isGood))
        Call(ctx, base, record_end_both, message);
    return isGood;
})

// Copies the message "synchronous-update". The two lists in it that take memory of their own are left empty in both copies, because only
// one may own them.
//   In:  r4 from: the message
//        r5 to: the copy
H3_REPLACE_INT(823F35D8, network_message_synchronous_update_copy, {
    const uint32_t from = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t areEqual = Call(ctx, base, synchronous_updates_are_equal, from, to);
    // Empty this part
    SetToZero(from + 5232, 28);
    // Empty this part
    SetToZero(to + 5232, 28);
    // Empty this part
    SetToZero(from + 5260, 28);
    // Empty this part
    SetToZero(to + 5260, 28);
    return areEqual;
})

// Gives back the memory of the lists in the message "synchronous-update".
//   In:  r4 the message
//        r3 value: not used
H3_REPLACE_INT(823F3688, network_message_synchronous_update_dispose, {
    const uint32_t value = ctx.r3.u32, message = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t answer = value;
    // The first list
    if (Load8(message + 5232) != 0)
    {
        const uint32_t firstList = message + 5232;
        const uint32_t freed = Call(ctx, base, message_list_empty, firstList);
        Store8(message + 5232, 0);
        answer = freed;
    }
    // The second one
    if (Load8(message + 5260) == 0)
        return answer;
    const uint32_t secondList = message + 5260;
    const uint32_t freedToo = Call(ctx, base, message_list_empty, secondList);
    Store8(message + 5260, 0);
    return freedToo;
})

// Packs the message "synchronous-playback-control" into a packet for another console. It tells the others that the film they watch
// together shall stop, go on, or jump to another place.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F36E0, network_message_synchronous_playback_control_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 1u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4) + 1, 5u);
    // A place in the film only if there is one
    Call(ctx, base, bitstream_write_bool, packet, (Load32(message + 8) != kNone ? 1u : 0u));
    const uint32_t tick = Load32(message + 8);
    if (tick == kNone)
        return packet;
    Call(ctx, base, bitstream_write_bits, packet, tick, 32u);
    return packet;
})

// Takes the message "synchronous-playback-control" out of a packet and checks it. The film that is watched together shall stop, go on,
// or jump to another place.
//   In:  r3 the packet
//        r5 message: filled in here: {0 or 1: what to do, +4 a number or -1, +8 the tick to go to or -1}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F3750, network_message_synchronous_playback_control_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kKinds = 2;
    GuestFrame frame(ctx, base, 32);
    Store32(message, Call(ctx, base, bitstream_read_bits, packet, 1u));
    Store32(message + 4, Call(ctx, base, bitstream_read_bits, packet, 5u) - 1);  // it was sent plus 1, because it can be -1
    Store32(message + 8, True(Call(ctx, base, bitstream_read_bool, packet)) ? Call(ctx, base, bitstream_read_bits, packet, 32u) : kNone);
    return !IsBroken(packet) && Load32(message) < kKinds ? 1 : 0;
})

// Packs the message "synchronous-actions" into a packet for another console. It sends the host what the up to four players of this
// console do with their controllers.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3840, network_message_synchronous_actions_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, Load32(message), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4) + 1, 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 4u);
    // Only the seats where somebody plays (one bit each)
    for (uint32_t seat = 0; seat < 4; ++seat)
    {
        const uint32_t action = message + 12 + seat * 116;
        if ((ShiftBit(seat) & Load32(message + 8)) != 0)
            Call(ctx, base, player_action_write, packet, action);
    }
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 476), 27u);
    return packet;
})

// Takes the message "synchronous-actions" out of a packet and checks it. It holds what the players of another console do with their
// controllers.
//   In:  r3 the packet
//        r5 message: filled in here: {the tick, +4 another tick or -1, +8 one bit for each user who plays, +12 the actions, 4 x 116 bytes,
//        +476 27 bits}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F38D0, network_message_synchronous_actions_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kUsers = 4, kActionsAt = 12, kActionSize = 116;
    GuestFrame frame(ctx, base, 64);
    Store32(message, Call(ctx, base, bitstream_read_bits, packet, 32u));
    Store32(message + 4, Call(ctx, base, bitstream_read_bits, packet, 32u) - 1);  // it was sent plus 1, because it can be -1
    Store32(message + 8, Call(ctx, base, bitstream_read_bits, packet, kUsers));
    // Only for users who play. After one bad action the others aren't read any more
    bool isGood = true;
    for (uint32_t user = 0; user < kUsers; ++user)
        if ((Load32(message + 8) & ShiftBit(user)) != 0)
            isGood = isGood && True(Call(ctx, base, player_action_read, packet, message + kActionsAt + user * kActionSize));
    Store32(message + 476, Call(ctx, base, bitstream_read_bits, packet, 27u));
    // The numbers of the ticks must make sense
    return isGood && !IsBroken(packet) && int32_t(Load32(message)) >= 0 && int32_t(Load32(message + 4)) >= -1 ? 1 : 0;
})

// Tells whether two messages "synchronous-actions" hold the same actions; then the second one need not be sent.
//   In:  r4 one: the first message
//        r5 other: the second one
//   Out: r3 = 1 if they are the same
H3_REPLACE_INT(823F3A30, network_message_synchronous_actions_equal, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    constexpr uint32_t kSeats = 4, kActionBytes = 116;
    GuestFrame frame(ctx, base, 48);
    // {.., +8 a bit for each seat where somebody plays, +12 what each of them does}
    const uint32_t users = Load32(one + 8);
    if (users != Load32(other + 8))
        return 0;
    bool areSame = true;
    for (uint32_t seat = 0; seat < kSeats; ++seat)
        if (const uint32_t action = 12 + seat * kActionBytes; (Load32(one + 8) & ShiftBit(seat)) != 0)
            areSame = areSame && True(Call(ctx, base, player_controls_are_nearly_equal, one + action, other + action));
    return areSame;
})

// Packs the message "synchronous-acknowledge" into a packet for another console. It tells the host up to which tick the updates have
// arrived.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3AD0, network_message_synchronous_acknowledge_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    Call(ctx, base, bitstream_write_bits, packet, Load32(message) + 1, 32u);
    return packet;
})

// Takes the message "synchronous-acknowledge" out of a packet and checks it. A console tells the host up to which tick the updates have
// arrived.
//   In:  r3 the packet
//        r5 the message, filled in here
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F3AE0, network_message_synchronous_acknowledge_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, bitstream_read_bits, packet, 32u);
    const uint32_t tick = result - 1;
    Store32(message, tick);
    // Did the packet end too early?
    return IsBroken(packet) || int32_t(tick) < -1 ? 0 : 1;
})

// Packs the message "synchronous-gamestate" into a packet for another console. The host sends the state of the whole game in pieces to a
// console that comes in later.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3B80, network_message_synchronous_gamestate_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Write it into the packet, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load8(message)), 8u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 8), 13u);
    // The last piece also has the checksum
    if (Load8(message) == 2)
        Call(ctx, base, bitstream_write_bits, packet, Load32(message + 12), 32u);
    const uint32_t size = Load32(message + 8);
    if (int32_t(size) <= 0)
        return packet;
    Call(ctx, base, bitstream_write_memory, packet, message + 16, size << 3);
    return packet;
})

// Packs the message "game-results" into a packet for another console. The host sends everybody how the game ended.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F3F50, network_message_game_results_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_memory, packet, message, 32u);
    Call(ctx, base, bitstream_write_memory, packet, message + 4, 32u);
    Call(ctx, base, match_changes_write, packet, message + 8);
    return packet;
})

// Packs the message "test" into a packet for another console. It is only for trying out the connection.
//   In:  r3 the packet
//        r5 the message
H3_REPLACE_INT(823F4038, network_message_test_write, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(message)));
    Call(ctx, base, bitstream_write_bits, packet, Load32(message + 4), 16u);
    return packet;
})

// Takes the message "test" out of a packet and checks it. It is only for trying out the connection.
//   In:  r3 the packet
//        r5 message: filled in here: {a byte with 0 or 1, +4 a number}
//   Out: r3 = 1 if the packet was complete and everything in it makes sense
H3_REPLACE_INT(823F4078, network_message_test_read, {
    const uint32_t packet = ctx.r3.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isTrue = Call(ctx, base, bitstream_read_bool, packet);
    Store8(message, isTrue);
    const uint32_t number = Call(ctx, base, bitstream_read_bits, packet, 16u);
    Store32(message + 4, number);
    // Did the packet end too early?
    return IsBroken(packet) ? 0 : 1;
})
