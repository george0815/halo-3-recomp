// Voices over the network (which console gets which voice, and who hears whom), requests to join a session, and the states a session
// goes through when consoles leave or the leading one changes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/bit_streams.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820957F0, game_or_lobby_has_teams);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(821FD0C8, sound_play_everywhere);
H3_GAME_FUNCTION(821FE2A8, sound_looping_make_with_effect);
H3_GAME_FUNCTION(821FE310, looping_sound_start);
H3_GAME_FUNCTION(82205BF8, speakers_get_shares);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823A1190, address_get_connection_state);
H3_GAME_FUNCTION(823A15A0, address_get_number);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823BD7A8, simulation_get_players_in_match);
H3_GAME_FUNCTION(823BF538, simulation_find_console);
H3_GAME_FUNCTION(823C0748, voice_players_can_hear);
H3_GAME_FUNCTION(823C0878, voice_play_piece);
H3_GAME_FUNCTION(823C0B70, voice_get_group);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0CC8, network_player_get_player);
H3_GAME_FUNCTION(823C0D58, network_player_get_data);
H3_GAME_FUNCTION(823C99D8, session_remove_console);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CA410, session_all_are_connected);
H3_GAME_FUNCTION(823CD870, session_values_begin);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CFC80, network_session_has_waiting_peer);
H3_GAME_FUNCTION(823D05B8, session_forget_what_was_told);
H3_GAME_FUNCTION(823D0670, session_election_forget_console);
H3_GAME_FUNCTION(823D0910, session_send_join_request);
H3_GAME_FUNCTION(823D1278, session_ask_for_update);
H3_GAME_FUNCTION(823D1400, session_host_is_lost);
H3_GAME_FUNCTION(823D15E8, session_send_to_all);
H3_GAME_FUNCTION(823D7938, simulation_view_has_all_things);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9E28, connection_answer);
H3_GAME_FUNCTION(823DB638, connection_get_address_state);
H3_GAME_FUNCTION(823DD1C0, address_is_set);
H3_GAME_FUNCTION(823E53F8, session_count_ready_consoles);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823F8A50, shared_values_are_there);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(823FE988, system_session_undo_change_of_host);
H3_GAME_FUNCTION(8241E480, voice_piece_add);
H3_GAME_FUNCTION(8241E628, voice_pieces_write_player);
H3_GAME_FUNCTION(8241E888, voice_pieces_receive);
H3_GAME_FUNCTION(8241EAE0, voice_has_pieces_for_console);
H3_GAME_FUNCTION(8241F158, voice_split_consoles);
H3_GAME_FUNCTION(8241F6B0, voice_players_to_machines);
H3_GAME_FUNCTION(82420078, voice_note_talker);
H3_GAME_FUNCTION(82420868, voice_dead_can_hear);
H3_GAME_FUNCTION(82421DB0, voice_get_distance);
H3_GAME_FUNCTION(82421E88, voice_get_way);
H3_GAME_FUNCTION(82422070, voice_set_way_of_talker);
H3_GAME_FUNCTION(824229B0, network_player_is_alive_or_just_died);
H3_GAME_FUNCTION(82422D00, player_get_place_for_voice);
H3_GAME_FUNCTION(82422EA0, search_answer_is_valid);
H3_GAME_FUNCTION(824230E8, skill_range_get_with_room);
H3_GAME_FUNCTION(82423A78, join_players_are_valid);
H3_GAME_FUNCTION(82423B00, search_kind_is_valid);
H3_GAME_FUNCTION(82423BA0, search_kind_read);
H3_GAME_FUNCTION(82423DB8, join_players_read);
H3_GAME_FUNCTION(82424570, session_begin_joined);
H3_GAME_FUNCTION(82424708, session_begin_leading);
H3_GAME_FUNCTION(82424A08, session_begin_new_lead);
H3_GAME_FUNCTION(824260C8, session_choose_quality);
H3_GAME_FUNCTION(8246FF20, user_can_play_online);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82609A18, XNetXnAddrToInAddr);
H3_GAME_FUNCTION(82609A80, XNetConnect);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kNearDistance = 0x82026480;  // 8.0
    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kFarFactor = 0x820589E0;  // 0.01875
    constexpr uint32_t kNearFactor = 0x820589E4;  // 0.10526316
    // the address of the game over the network, +0 the consoles, +4 what is sent to them, +8 the kind of game
    constexpr uint32_t kConnectMilliseconds = 0x828095A0;  // a setting, after how long the connecting is given up
    constexpr uint32_t kJoinMilliseconds = 0x828095A4;  // a setting, after how long the joining is given up
    constexpr uint32_t kLeaveMilliseconds = 0x828095C8;  // a setting, how long to wait for the others when leaving
    constexpr uint32_t kLeaveAtOnceMilliseconds = 0x828095CC;  // a setting, after how long to leave in any case
    constexpr uint32_t kAnswerMilliseconds = 0x828095E0;  // a setting, how long to wait for a console's answer
    constexpr uint32_t kElectionMilliseconds = 0x828095E8;  // a setting, how often to ask the others
    constexpr uint32_t kLobbyUsers = 0x82809F2C;  // for each of them, which user of this console
    constexpr uint32_t kHeardNear = 0x830909F4;
    constexpr uint32_t kVoices2 = 0x83090A34;
    constexpr uint32_t kVoices3 = 0x83090A74;
    constexpr uint32_t kHeardByDead = 0x83090AB4;
    constexpr uint32_t kHeardInLobby = 0x83090AF4;
    constexpr uint32_t kVoices4 = 0x83090B34;
    constexpr uint32_t kVoices5 = 0x83090B74;
    constexpr uint32_t kTalkedAt = 0x83090BB4;  // when each player has talked last
    constexpr uint32_t kTalkers = 0x83090D34;  // who talks, one bit for each

    constexpr uint32_t kPlayerCount = 16, kConsoleCount = 16;
    constexpr uint32_t kVoicePlayerSize = 36;  // of an entry in kVoicePlayers: what is known of a player: {.., -16 their console, .., bits}
    constexpr uint32_t kKeptSize = 432;        // of an entry in kVoicePackets: what is kept of a player's voice until all consoles have it

    // The bits of an entry in kVoicePlayers
    enum VoicePlayerBit : uint32_t
    {
        kIsThere = 1,
        kIsHere = 2,  // at this console
        kMayTalk = 8
    };

    // Has a player this bit? Nobody has any while the voices aren't ready
    bool Is(uint32_t player, VoicePlayerBit bit)
    {
        return Load8(kVoicesAreReady) != 0 && (Load8(kVoicePlayers + player * kVoicePlayerSize) & bit) != 0;
    }

    // Plays a piece of a voice here, if its player may talk and is at another console. kept: what is kept of the player's voice, +12 who it is
    void PlayPiece(PPCContext& ctx, uint8_t* base, uint32_t kept, uint32_t kind, uint32_t sound)
    {
        constexpr uint32_t kSoundSize = 10;
        if (!Is(Load32(kept + 12), kMayTalk) || Is(Load32(kept + 12), kIsHere))
            return;
        Call(ctx, base, voice_note_talker, kVoiceNotes, Load32(kept + 12), uint32_t(Load8(kind)));
        Call(ctx, base, voice_play_piece, Load32(kept + 12), sound, kSoundSize);
    }
}

// Tells whether a player of this console has something to say.
//   In:  r4 player: which one
// (name unconfirmed)
H3_REPLACE_INT(8241DFA0, microphone_is_used, {
    const uint32_t player = ctx.r4.u32;
    if (Load8(kMicrophonesAreReady) == 0)
        return 0;
    const uint32_t isHere = Load8(kVoicesAreReady) != 0 ? (uint32_t(Load8(kVoicePlayers + player * 36)) >> 1) & 1 : 0;
    // Only one of this console
    if (!True(isHere))
        return 0;
    return Load32(kMicrophoneListeners + (player << 2));
})

// Keeps a piece of a player's voice until it is sent to other consoles. If all 16 places are full, the old ones are thrown away.
//   In:  r3 what is kept of this player's voice, see voice_pieces_write_player
//        r5 the sound
//        r6 how many bytes it has
//        r7 for which consoles it is, one bit for each: {those that this console sends it to, +2 those that get it from them}, 2 bytes each
//        r8 where its kind is (1 byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241E480, voice_piece_add, {
    constexpr uint32_t kPieces = 16, kPieceSize = 18, kMostPieces = 16, kWaiting = 304, kWaitingSize = 8;
    const uint32_t kept = ctx.r3.u32, sound = ctx.r5.u32, size = ctx.r6.u32, consoles = ctx.r7.u32, kind = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(kept) == 0)
        return kept;
    // Full: begin anew
    if (int32_t(Load32(kept + 4) + 1) >= int32_t(kMostPieces))
    {
        Store32(kept + 4, 0);
        Store16(kept + 8, 0);
        Call(ctx, base, memory_fill, kept + kPieces, 0u, kMostPieces * kPieceSize);
        Call(ctx, base, memory_fill, kept + kWaiting, 0u, kConsoleCount * kWaitingSize);
    }
    const uint32_t piece = kept + kPieces + Load32(kept + 4) * kPieceSize, waiting = Load16(consoles);
    Store16(piece + 6, waiting);
    // Each console that is to get it has one piece more to wait for
    for (uint32_t console = 0; console < kConsoleCount; ++console)
    {
        if ((waiting & ShiftBit(console)) == 0)
            continue;
        const uint32_t itsCount = kept + kWaiting + console * kWaitingSize;
        Store32(itsCount, Load32(itsCount) + 1);
        Store32(itsCount + 4, Load32(itsCount + 4) + size);
    }
    // For whom it is, what kind it is, and the sound itself
    const uint32_t passedOnTo = Load16(consoles + 2);
    Store16(piece, Load16(consoles));
    Store16(piece + 2, passedOnTo);
    Store8(piece + 4, Load8(kind));
    const uint32_t result = Call(ctx, base, memory_copy, piece + 8, sound, size);
    Store16(kept + 8, waiting | Load16(kept + 8));
    Store32(kept + 4, Load32(kept + 4) + 1);
    return result;
})

// Takes the pieces of a player's voice from a packet: plays them here, and sends them on if this console does that for the others.
//   In:  r3 what is kept of this player's voice, see voice_pieces_write_player: {.., +12 the player, ..}
//        r4 the packet: {the player, +1 how many pieces (1 to 16), then the pieces}
//        r5 how many bytes there are
//        r6 1 if each piece says for which consoles it is (1 byte)
//   Out: r3 = how many bytes were read, or -1
// (name unconfirmed)
H3_REPLACE_INT(8241E888, voice_pieces_receive, {
    constexpr uint32_t kHead = 2, kSoundSize = 10, kMostPieces = 16;
    const uint32_t kept = ctx.r3.u32, packet = ctx.r4.u32, size = ctx.r5.u32;
    const bool saysForWhom = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 144);
    if (const uint32_t count = Load8(packet + 1); count < 1 || count > kMostPieces)
        return kNone;
    // A piece: {what kind, +1 for which consoles (2 bytes, only if it says so), the sound}
    const uint32_t pieceSize = (saysForWhom ? 3 : 1) + kSoundSize;
    uint32_t read = kHead, i = 0;
    do
    {
        // The packet is too short: it can't be right
        if (int32_t(size - read) <= 0)
            return kNone;
        const uint32_t piece = packet + read, sound = piece + pieceSize - kSoundSize;
        if (!saysForWhom)
            PlayPiece(ctx, base, kept, piece, sound);
        else
        {
            const uint32_t ownConsole = Call(ctx, base, voice_get_group);
            const uint32_t consoles = Load16(piece + 1);
            if (ownConsole == kNone || consoles == 0)
                return kNone;
            if ((consoles & ShiftBit(ownConsole)) != 0)
                PlayPiece(ctx, base, kept, piece, sound);
            // It is for others, too: find out which of them this console can reach itself, and keep the piece for them
            if (const uint32_t others = consoles & ~ShiftBit(ownConsole); others != 0)
            {
                const uint32_t ways = frame.Address(0);
                Store32(ways, 0);
                Call(ctx, base, voice_split_consoles, kVoiceRouterIsReady, others, ways);
                Call(ctx, base, voice_piece_add, kept, 0u, sound, kSoundSize, ways, piece);
            }
        }
        read += pieceSize;
    } while (int32_t(++i) < int32_t(Load8(packet + 1)));
    return read;
})

// Tells whether a piece of a voice waits for a certain console.
//   In:  r4 console: which console
// (name unconfirmed)
H3_REPLACE_INT(8241EAE0, voice_has_pieces_for_console, {
    const uint32_t console = ctx.r4.u32;
    if (Load8(kVoicePacketsAreReady) == 0)
        return 0;
    // Each of the 16 players has a queue: {whether something waits in it, .., +8 (2 bytes) for which consoles, one bit for each, ..}
    constexpr uint32_t kPlayers = 16, kQueueSize = 432, kConsoles = 8;
    for (uint32_t player = 0; player < kPlayers; ++player)
    {
        const uint32_t queue = vars::kVoicePackets + player * kQueueSize;
        if (Load8(queue) != 0 && (Load16(queue + kConsoles) & ShiftBit(console)) != 0)
            return 1;
    }
    return 0;
})

// Writes all pieces of voices for a certain console into a packet, as many as fit.
//   In:  r4 the console
//        r5 the packet: {(byte) 1 if that console sends them on to the others, +1 how many players, then for each player: who it is, how
//          many pieces, and the pieces}
//        r6 how much room it has
//   Out: r3 = how many bytes were written
// (name unconfirmed)
H3_REPLACE_INT(8241EE88, voice_pieces_write, {
    constexpr uint32_t kHead = 2, kPlayerHead = 2;
    const uint32_t console = ctx.r4.u32, packet = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    if (Load8(kVoicePacketsAreReady) == 0 || !True(Call(ctx, base, voice_has_pieces_for_console, kVoicePacketsAreReady, console)))
        return 0;
    // One console sends the voices on. For that one each piece also says for whom it is
    const uint32_t sendsOn = Load8(kVoicesAreReady) != 0 ? Load32(vars::kVoices) : 0;
    const bool isPassedOn = console == sendsOn;
    Store8(packet, isPassedOn ? Load8(packet) | 1 : Load8(packet) & ~1u);
    uint32_t at = packet + kHead, room = size - kHead, players = 0;
    for (uint32_t player = 0; player < kPlayerCount; ++player)
    {
        // Has this player said something that the console doesn't have yet?
        const uint32_t kept = vars::kVoicePackets + player * kKeptSize;
        if (Load8(kept) == 0 || (Load16(kept + 8) & ShiftBit(console)) == 0 || room < kPlayerHead)
            continue;
        const uint32_t written = Call(ctx, base, voice_pieces_write_player, kept, at, at + kPlayerHead, room, console, isPassedOn ? 1u : 0u);
        if (int32_t(written) <= 0)
            break;
        at += written;
        room -= written;
        ++players;
    }
    Store8(packet + 1, players);
    return players != 0 ? size - room : 0;
})

// Takes a packet with voices from another console.
//   In:  r4 the packet: {(byte) 1 if this console is to send them on, +1 how many players, then the pieces of each}
//        r5 how many bytes it has
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241EFE8, voice_packet_take, {
    constexpr uint32_t kHead = 2;
    const uint32_t packet = ctx.r4.u32, size = ctx.r5.u32;
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(kVoicePacketsAreReady) == 0)
        return result;
    // Only one console sends the voices on. Is it this one?
    const uint32_t saysForWhom = Load8(packet) & 1;
    if (saysForWhom != 0)
        if (const uint32_t own = Load32(kVoiceOwnConsole); Load8(kVoicesAreReady) == 0 || own == kNone || own != Load32(vars::kVoices))
            return result;
    // How many players speak in this packet
    const uint32_t players = Load8(packet + 1);
    if (players < 1 || players > kPlayerCount)
        return result;
    // Then for each of them: who it is, how many pieces of sound, and the pieces
    uint32_t at = packet + kHead, left = size - kHead, i = 0;
    do
    {
        const uint32_t player = Load8(at), pieces = Load8(at + 1);
        if (player >= kPlayerCount)
            return result;
        // (With a wrong number of pieces the original looks at the same two bytes again)
        if (pieces < 1 || pieces > 16)
            continue;
        const uint32_t read = Call(ctx, base, voice_pieces_receive, vars::kVoicePackets + player * kKeptSize, at, left, saysForWhom);
        if (int32_t(read) <= 0)
            return read;
        at += read;
        left -= read;
        result = read;
    } while (int32_t(++i) < int32_t(Load8(packet + 1)));
    return result;
})

// Finds out to which consoles a voice must go so that certain players hear it.
//   In:  r3 not used
//        r4 the players, one bit for each
//        r5 consoles: the consoles go here, one bit for each, and which of them send it on
// (name unconfirmed)
H3_REPLACE_INT(8241F0F0, voice_get_consoles_for_players, {
    const uint32_t unused = ctx.r3.u32, players = ctx.r4.u32, consoles = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store16(consoles + 2, 0);
    const uint32_t isReady = Load8(kVoiceRouterIsReady);
    Store16(consoles, 0);
    if (isReady == 0 || players == 0)
        return unused;
    // On which consoles do they play? Then: which of those does this console reach itself?
    const uint32_t machines = Call(ctx, base, voice_players_to_machines, kVoiceRouterIsReady, players);
    return machines != 0 ? Call(ctx, base, voice_split_consoles, kVoiceRouterIsReady, machines, consoles) : 0;
})

// Chooses consoles out of a list, up to a certain number, and takes them off the list.
//   In:  r3 consolesAt: the list, one bit for each console
//        r4 possible: which ones are possible at all
//        r5 chosenAt: the chosen ones go here, one bit for each
//        r6 leftAt: how many may still be chosen
//        r7 hasSender: 1 if one of them must send the voice on to the rest
//        r8 self: a console that must not be chosen then
//        r9 needsSenderAt: 1 goes here if the last place must stay free for that one
// (name unconfirmed)
H3_REPLACE_INT(8241F430, voice_choose_consoles, {
    const uint32_t consolesAt = ctx.r3.u32, possible = ctx.r4.u32, chosenAt = ctx.r5.u32, leftAt = ctx.r6.u32, hasSender = ctx.r7.u32;
    const uint32_t self = ctx.r8.u32, needsSenderAt = ctx.r9.u32;
    constexpr uint32_t kConsoles = 16;
    for (uint32_t console = 0; console < kConsoles; ++console)
    {
        // Is this one on the list, is it possible, and may one more be chosen?
        const uint32_t waiting = Load32(consolesAt), bit = ShiftBit(console);
        if ((bit & waiting & possible) == 0)
            continue;
        const uint32_t left = Load32(leftAt);
        if (int32_t(left) <= 0 || (True(hasSender) && self == console))
            continue;
        // The last free place is for this console only if no other one waits. Else it is kept for the one that sends the voice on
        if (left == 1 && True(hasSender))
        {
            const uint32_t isKept = Load8(needsSenderAt) != 0 || bit != waiting ? 1 : 0;
            Store8(needsSenderAt, isKept);
            if (True(isKept))
                break;
        }
        // Choose it: one place fewer, and off the list
        const uint32_t chosen = Load16(chosenAt);
        Store32(leftAt, left - 1);
        Store16(chosenAt, chosen | bit);
        Store32(consolesAt, waiting & ~bit);
    }
    return consolesAt;
})

// Finds the consoles of certain players; those of this console don't count.
//   In:  r4 the players, one bit for each
//   Out: r3 = the consoles, one bit for each
// (name unconfirmed)
H3_REPLACE_INT(8241F6B0, voice_players_to_machines, {
    const uint32_t players = ctx.r4.u32;
    uint32_t consoles = 0;
    for (uint32_t player = 0; player < kPlayerCount; ++player)
        if ((players & ShiftBit(player)) != 0 && Is(player, kIsThere) && !Is(player, kIsHere))
            consoles |= ShiftBit(Load32(kVoicePlayers + player * kVoicePlayerSize - 16));
    return consoles;
})

// Empties everything that is known about who hears whom.
// (name unconfirmed)
H3_REPLACE_INT(8241F8E0, voices_initialize, {
    // Eleven lists with a number for each of the 16 players
    SetToZero(kHeardNear, 64);
    // Empty 64 bytes
    SetToZero(kVoices2, 64);
    // The third list
    SetToZero(kVoices3, 64);
    // Empty 64 bytes
    SetToZero(kVoices4, 64);
    // The fifth
    SetToZero(kVoices5, 64);
    // Empty 64 bytes
    SetToZero(kVoiceTalkTimes, 64);
    // Empty 64 bytes
    SetToZero(kVoiceHeardTimes, 64);
    // When each of them has talked last
    SetToZero(kTalkedAt, 64);
    // This one begins with -1, "nobody"
    FillWords(kVoiceStopTimes, kNone, 16);
    // Empty 64 bytes
    SetToZero(kVoiceDeathTimes, 64);
    // Empty 64 bytes
    SetToZero(kVoiceRefusals, 64);
    // Nobody talks at the moment
    Store32(kTalkers, 0);
    Store32(kVoiceTalkers, 0);
    Store8(kVoiceNotes, 1);
    return ctx.r3.u32;
})

// A player at another console has said something: finds out for each player of this console whether and how they hear it.
//   In:  r4 who talks
//        r5 1 if they talk to their team, else to all who are near
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82420078, voice_note_talker, {
    enum Way : uint32_t { kNotAtAll = 0, kAsTeam = 1, kByNearness = 3 };  // what 2 means isn't known
    constexpr uint32_t kWaySize = 12;
    const uint32_t talker = ctx.r4.u32;
    const bool isForTeam = (ctx.r5.u32 & 1) != 0;
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    // Not without a game, and not while a film is played
    if (Load8(kVoiceNotes) == 0 || Load8(kVoicesAreReady) == 0)
        return result;
    if (const int32_t rules = int32_t(Load32(kVoiceRules)); rules < 1 || rules > 2)
        return result;
    result = Call(ctx, base, game_is_playback);
    if (True(result))
        return result;
    const bool talkerTakesPart = True(Call(ctx, base, network_player_is_flagged, talker));
    // For each player: {who listens, +4 in which way they hear it, +8 from how far away}
    const uint32_t ways = frame.Address(0);
    Store32(ways, 0);
    Call(ctx, base, memory_fill, ways + 4, 0u, kPlayerCount * kWaySize - 4);
    for (uint32_t listener = 0; listener < kPlayerCount; ++listener)
    {
        const uint32_t entry = ways + listener * kWaySize;
        uint32_t way = kNotAtAll;
        if (Is(listener, kIsHere) && True(Call(ctx, base, network_player_is_flagged, listener)) && talkerTakesPart)
        {
            // Players of the same team hear each other everywhere, others only when they are near
            const uint32_t nearOnes = Load8(kVoiceNotes) != 0 ? Load32(kHeardNear + listener * 4) : 0;
            uint32_t wish = (nearOnes & ShiftBit(talker)) != 0 ? kByNearness : kNotAtAll;
            if (isForTeam && (!True(Call(ctx, base, game_or_lobby_has_teams)) || True(Call(ctx, base, voice_players_can_hear, listener, talker))))
                wish = kAsTeam;
            way = Call(ctx, base, voice_get_way, kVoiceNotes, listener, talker, wish);
            // Note when their team has heard them last
            if (wish == kAsTeam && True(Call(ctx, base, network_player_is_alive_or_just_died, talker)))
                Store32(kTalkedAt + talker * 4, Now(ctx, base));
            if (way == kByNearness)
            {
                Call(ctx, base, voice_get_distance, kVoiceNotes, listener, talker);
                StoreFloat(entry + 8, ctx.f1.f64);
            }
            if (way != kNotAtAll)
                Store32(kTalkers, Load32(kTalkers) | ShiftBit(talker));
        }
        Store32(entry + 4, way);
        Store32(entry, listener);
    }
    // Hand all of it to the system that plays the voices
    return Call(ctx, base, voice_set_way_of_talker, kVoiceNotes, talker, ways, kPlayerCount);
})

// Does nothing.
H3_REPLACE_INT(82420E74, voice_do_nothing, {
    return ctx.r3.u32;
})

// Plays a sound for one player of this console only, such as the voice that says that they have the lead.
//   In:  r3 player: which of the 16 players of the lobby
//        r4 the sound
//        r5 isLooping: 1 if it goes on until it is stopped
//   Out: r3 = the number of the sound, or -1
// (name unconfirmed)
H3_REPLACE_INT(82420E78, player_play_sound, {
    const uint32_t player = ctx.r3.u32, sound = ctx.r4.u32, isLooping = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kIsHere = 2, kUsesHeadset = 8;  // bits of a player
    constexpr uint32_t kFirstHeadset = 245;            // the name "controller_0_headset". The names for the other three controllers follow
    const uint32_t offset = player * 36;
    if (Load8(kVoicesAreReady) == 0 || (Load8(kVoicePlayers + offset) & kIsHere) == 0)
        return kNone;
    // Only for a user who isn't muted and may play over the internet
    const uint32_t user = Load32(kLobbyUsers + offset);
    if (user == kNone || Load32(kVoiceUserIsMuted + user * 20) != 0 || !True(Call(ctx, base, user_can_play_online, user)))
        return kNone;
    if ((Load8(kVoicePlayers + offset) & kUsesHeadset) != 0)
    {
        // Only in the headset of this player
        const uint32_t headset = kFirstHeadset + (user < 3 ? user : 3);
        if (True(isLooping))
        {
            ctx.f1.f64 = Real(kOne);
            return Call(ctx, base, sound_looping_make_with_effect, sound, kNone, 0u, headset);
        }
        const uint32_t request = frame.Address(0);
        StoreFloat(request + 8, Real(kOne));
        Store32(request + 4, sound);
        Store32(request, headset);
        Store32(request + 12, 0);
        return Call(ctx, base, sound_play_everywhere, request);
    }
    // Or for everybody at this console
    ctx.f1.f64 = Real(kOne);
    return True(isLooping) ? Call(ctx, base, looping_sound_start, sound, kNone) : Call(ctx, base, sound_play_without_place, sound);
})

// Works out how far two players are away from each other.
//   In:  r4 one: the first one: the body of this player may also be dead
//        r5 other: the second one: must be alive
//   Out: f1 = the distance, or -1 if one of them isn't in the level
// (name unconfirmed)
H3_REPLACE_DOUBLE(82421DB0, voice_get_distance, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t onePlace = frame.Address(0), otherPlace = frame.Address(16);
    SetToZero(onePlace, 12);
    SetToZero(otherPlace, 12);
    // Where are both?
    if (!True(Call(ctx, base, player_get_place_for_voice, one, onePlace, 1u)) || !True(Call(ctx, base, player_get_place_for_voice, other, otherPlace,
        0u)))
        return Real(kMinusOne);
    // The distance: the root of the sum of the squares
    const auto Difference = [&](uint32_t axis) { return Single(Real(otherPlace + axis) - Real(onePlace + axis)); };
    const double x = Difference(0), y = Difference(4), z = Difference(8);
    return Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
})

// Works out how loud a voice from a certain place is in each of the speakers.
//   In:  r4 player: the player who hears it
//        r5 position: from where it comes
//        r6 shares: gets six numbers from 0 to 1: front left, front right, middle, the one for low sounds, back left, back right
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(82422770, voice_get_speaker_shares, {
    const uint32_t player = ctx.r4.u32, position = ctx.r5.u32, shares = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kCameras = 172, kCameraSize = 80, kIsInUse = 10, kMatrix = 12, kSpeakers = 5;
    constexpr uint32_t kOrder[kSpeakers] = {0, 4, 16, 20, 8};  // where the shares of the five speakers go
    const double one = Real(kOne), zero = Real(kZero);
    // As loud as possible at first, but nothing for the low sounds
    for (const uint32_t at : {0u, 4u, 8u, 16u, 20u})
        StoreFloat(shares + at, one);
    StoreFloat(shares + 12, zero);
    const uint32_t user = Call(ctx, base, network_player_get_player, player);
    if (user == kNone)
        return kNone;
    // Go through the controllers of this player; only one at this console has a camera
    const uint32_t cameras = Load32(kSoundSystem) + kCameras;
    for (uint32_t controller = Call(ctx, base, player_next_user_get, user, kNone); controller != kNone; controller = Call(ctx, base,
        player_next_user_get, user, controller))
    {
        const uint32_t camera = cameras + controller * kCameraSize;
        if (camera == 0 || Load8(camera + kIsInUse) == 0)
            continue;
        // The place as this camera sees it
        const uint32_t direction = frame.Address(0), parts = frame.Address(16);
        SetToZero(direction, 12);
        Call(ctx, base, matrix4x3_inverse_transform_point, camera + kMatrix, position, direction);
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        const double distance = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
        // The farther away, the quieter; and from 8 units on even more so
        double quieter = Single(distance * Real(kNearFactor));
        if (distance > Real(kNearDistance))
            quieter = Single(Single(distance - Real(kNearDistance)) * Real(kFarFactor) + quieter);
        const double loudness = Single(one - quieter);
        // How much does each of the speakers get? Always between 0 and 1
        Call(ctx, base, vector3d_normalize, direction);
        Call(ctx, base, speakers_get_shares, direction, parts, 0u, kSpeakers);
        for (uint32_t i = 0; i < kSpeakers; ++i)
        {
            const double share = Single(loudness * Real(parts + i * 4));
            StoreFloat(shares + kOrder[i], !(share > zero) ? zero : share < one ? share : one);
        }
    }
    return kNone;
})

// Tells which players somebody hears when it doesn't depend on nearness: in the lobby, or as a dead one.
//   In:  r4 the player
//   Out: r3 = one bit for each player whom they hear
// (name unconfirmed)
H3_REPLACE_INT(82422AF8, voice_get_heard_by_lobby_player, {
    constexpr uint32_t kCampaign = 1, kMultiplayer = 2;
    const uint32_t player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Known = [&](uint32_t list) { return Load8(kVoiceNotes) != 0 ? Load32(list + player * 4) : 0; };
    // In the lobby and in the campaign it was worked out before
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    if (!isRunning)
        return Known(kHeardInLobby);
    if (const uint32_t mode = Load32(game + 16); mode != kMultiplayer)
        return mode == kCampaign ? Known(kHeardByDead) : 0;
    // In a match between players: whom do the players of this console hear?
    uint32_t heard = 0;
    for (uint32_t listener = 0; listener < kPlayerCount; ++listener)
    {
        if (!Is(listener, kIsHere) || !True(Call(ctx, base, network_player_is_flagged, listener)) || !Is(listener, kMayTalk))
            continue;
        for (uint32_t talker = 0; talker < kPlayerCount; ++talker)
        {
            if (!Is(talker, kIsThere) || Is(talker, kIsHere) || !True(Call(ctx, base, network_player_is_flagged, talker)))
                continue;
            // The dead may hear each other
            const bool canHear = True(Call(ctx, base, voice_dead_can_hear, kVoiceNotes, listener, talker));
            heard = canHear ? heard | ShiftBit(talker) : heard & ~ShiftBit(talker);
        }
    }
    return heard;
})

// Tells where a player's voice comes from.
//   In:  r3 player: which one
//        r4 position: the place goes here
//        r5 alsoDead: 1 if the place of their dead body will do
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82422D00, player_get_place_for_voice, {
    const uint32_t player = ctx.r3.u32, position = ctx.r4.u32, alsoDead = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kBody = 40, kDeadBody = 44;
    if (!True(Call(ctx, base, network_player_is_flagged, player)))
        return 0;
    // The match's own record of this player
    const uint32_t data = Call(ctx, base, network_player_get_data, player);
    if (data == 0)
        return 0;
    uint32_t body = Load32(data + kBody);
    // A dead player has only the body that was left behind
    if (body == kNone && True(alsoDead))
        body = Load32(data + kDeadBody);
    if (body == kNone)
        return 0;
    Call(ctx, base, object_get_aim_target_position, body, position);
    return 1;
})

// Fills in the answer to a console that wants to join: how fast the line is, and what the session can offer.
//   In:  r3 session: what is offered, 196 bytes
//        r4 milliseconds: how long the way there and back takes
//        r5 kind: 1 if the lines are to be compared
//        r6 reply: the answer, filled in here
// (name unconfirmed)
H3_REPLACE_INT(82422D88, join_answer_fill, {
    const uint32_t session = ctx.r3.u32, milliseconds = ctx.r4.u32, kind = ctx.r5.u32, reply = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(reply, 0);
    const uint32_t copied = Call(ctx, base, memory_copy, reply + 16, session, 196u);
    uint32_t millisecondsShort = 0;
    // Not more than 8191
    if (int32_t(milliseconds) > 0)
        millisecondsShort = int32_t(milliseconds) >= 8191 ? 8191 : milliseconds;
    Store32(reply, millisecondsShort);
    Store32(reply + 4, kind);
    uint32_t answer = copied;
    // What the line can carry
    if (kind == 1)
        return Call(ctx, base, skill_range_get_with_room, session, Load32(kSearchFirstSkillTo), reply + 8, reply + 12);
    return answer;
})

// Fills in the description of a session for the search: how fast the line is, and what the session can offer.
//   In:  r3 session: what is offered, 196 bytes
//        r4 milliseconds: how long the way there and back takes
//        r5 kind: 1 if the lines are to be compared
//        r6 reply: the description, filled in here
// (name unconfirmed)
H3_REPLACE_INT(82422E10, found_game_description_fill, {
    const uint32_t session = ctx.r3.u32, milliseconds = ctx.r4.u32, kind = ctx.r5.u32, reply = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(reply, 0);
    Store32(reply + 4, 1000);
    const uint32_t copied = Call(ctx, base, memory_copy, reply + 20, session, 196u);
    uint32_t millisecondsShort = 0;
    // Not more than 1023
    if (int32_t(milliseconds) > 0)
        millisecondsShort = int32_t(milliseconds) >= 1023 ? 1023 : milliseconds;
    Store32(reply, millisecondsShort);
    Store32(reply + 8, kind);
    uint32_t answer = copied;
    // What the line can carry
    if (kind == 1)
        return Call(ctx, base, skill_range_get_with_room, session, Load32(kSearchFirstSkillTo), reply + 12, reply + 16);
    return answer;
})

// Tells whether what came in from another console about a session is possible.
//   In:  r3 reply: +4 the kind of search, +16 the players
H3_REPLACE_INT(82422EA0, search_answer_is_valid, {
    const uint32_t reply = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t areGood = Call(ctx, base, join_players_are_valid, reply + 16);
    // The players first, then the kind of search
    if (uint32_t(uint8_t(areGood)) != 0)
    {
        const uint32_t isGood = Call(ctx, base, search_kind_is_valid, reply + 4);
        if (True(isGood))
            return 1;
    }
    return 0;
})

// Reads from a packet what another console says about a session.
//   In:  r3 the packet
//        r4 reply: filled in here: +0 the milliseconds, +4 the kind of search, +16 the players
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82422F08, search_answer_read, {
    const uint32_t packet = ctx.r3.u32, reply = ctx.r4.u32;
    constexpr uint32_t kTimeBits = 13;
    GuestFrame frame(ctx, base, 32);
    const bool isGood = True(Call(ctx, base, search_kind_read, packet, reply + 4)) && True(Call(ctx, base, join_players_read, packet, reply + 16));
    Store32(reply, Call(ctx, base, bitstream_read_bits, packet, kTimeBits));
    // Did all of it arrive, and is it possible?
    return isGood && !h3::native::cseries::bit_streams::IsBroken(packet) && True(Call(ctx, base, search_answer_is_valid, reply)) ? 1 : 0;
})

// Reads from a packet what a console says that wants to join.
//   In:  r3 the packet
//        r4 request: filled in here: +0 and +4 the speed of its line, +8 the kind of search, +20 the players
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82422FF8, join_request_read, {
    const uint32_t packet = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kKind = 8, kPlayers = 20;
    // Read it from the packet, each number with as many bits as it was written with
    Store32(request, Call(ctx, base, bitstream_read_bits, packet, 10u));
    Store32(request + 4, Call(ctx, base, bitstream_read_bits, packet, 13u));
    if (!True(Call(ctx, base, search_kind_read, packet, request + kKind)) || !True(Call(ctx, base, join_players_read, packet, request + kPlayers)))
        return 0;
    // Is it possible, too? Another console can send anything
    return True(Call(ctx, base, join_players_are_valid, request + kPlayers)) && True(Call(ctx, base, search_kind_is_valid, request + kKind)) ? 1 : 0;
})

// Tells whether what a console says about its players is possible.
//   In:  r3 players: +4 how many (1 to 16), +140, +144 and +148 ranks (1 to 50), +156 the language (0 to 13)
//   Out: r3 = 1 if it is
H3_REPLACE_INT(82423A78, join_players_are_valid, {
    const uint32_t players = ctx.r3.u32;
    const auto IsBetween = [&](uint32_t at, int32_t least, int32_t most) {
        const int32_t number = int32_t(Load32(players + at));
        return number >= least && number <= most;
    };
    // How many players, then their skills, and the language
    return IsBetween(4, 1, 16) && IsBetween(140, 1, 50) && IsBetween(144, 1, 50) && IsBetween(148, 1, 50) && IsBetween(156, 0, 13) ? 1 : 0;
})

// Reads from a packet how two consoles are to be compared.
//   In:  r3 the packet
//        r4 kind: filled in here: +0 the kind, +4 and +8 two numbers if it is 1
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82423BA0, search_kind_read, {
    const uint32_t packet = ctx.r3.u32, kind = ctx.r4.u32;
    constexpr uint32_t kHasNumbers = 1;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kindRead = Call(ctx, base, bitstream_read_bits, packet, 2u);
    Store32(kind, kindRead);
    if (kindRead == kHasNumbers)
    {
        Store32(kind + 4, Call(ctx, base, bitstream_read_bits, packet, 6u));
        Store32(kind + 8, Call(ctx, base, bitstream_read_bits, packet, 6u));
    }
    // Did all of it arrive, and is it possible?
    return !h3::native::cseries::bit_streams::IsBroken(packet) && True(Call(ctx, base, search_kind_is_valid, kind)) ? 1 : 0;
})

// Writes into a packet what a console says about its players when it wants to join.
//   In:  r3 the packet
//        r4 players: +0 the playlist, +4 how many players, +8 which of them are there, +12 rank and team of each, then limits and wishes
// (name unconfirmed)
H3_REPLACE_INT(82423C70, join_players_write, {
    const uint32_t packet = ctx.r3.u32, players = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load16(players)), 16u);
    Call(ctx, base, bitstream_write_bool, packet, uint32_t(Load8(players + 2)));
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 4) - 1, 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 8), 16u);
    // Rank and team of each player who is there
    for (uint32_t number = 0; number < 16; ++number)
    {
        const uint32_t player = players + 12 + number * 8;
        if ((ShiftBit(number & 0x1F) & (Load32(((uint32_t(int32_t(number) >> 5) + 2) << 2) + players))) != 0)
        {
            // Each number takes only as many bits as it needs
            Call(ctx, base, bitstream_write_bits, packet, Load32(player), 5u);
            Call(ctx, base, bitstream_write_bits, packet, Load32(player + 4), 4u);
        }
    }
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 140), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 144), 6u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 148), 6u);
    Call(ctx, base, bitstream_write_memory, packet, players + 152, 32u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 156), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 160), 16u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 164), 16u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 168), 5u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 172), 2u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 176), 3u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 180), 7u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 184), 4u);
    Call(ctx, base, bitstream_write_bits, packet, Load32(players + 188), 2u);
    Call(ctx, base, bitstream_write_bits, packet, uint32_t(Load8(players + 192)), 4u);
    return packet;
})

// Puts a session into another state, with the values that belong to it.
//   In:  r3 the session: +424440 its state, +424448 the values of the state
//        r4 state: the new state
//        r5 size: how many bytes the values have
//        r6 the values, or 0
// (name unconfirmed)
H3_REPLACE_INT(824241A0, session_set_state, {
    const uint32_t session = ctx.r3.u32, state = ctx.r4.u32, size = ctx.r5.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t valuesTo = session + 0x67A00;
    // Begin with everything 0
    Call(ctx, base, memory_fill, valuesTo, 0u, 2264u);
    uint32_t answer = valuesTo;
    // The new values, or all 0
    if (values != 0)
        answer = Call(ctx, base, memory_copy, valuesTo, values, size);
    Store32(session + 424440, state);
    return answer;
})

// Puts a session into state 4: this console has joined.
//   In:  r3 the session: +424440 its state, +424448 the values of the state
// (name unconfirmed)
H3_REPLACE_INT(82424570, session_begin_joined, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isHeld = Load8(kClockIsHeld);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    uint32_t now = 0;
    if (isHeld == 0)
        now = Call(ctx, base, system_milliseconds);
    else
        now = Load32(kHeldTime);
    Store32(frame.Address(4), now);
    // One more change of state
    Store32(session + 426712, Load32(session + 426712) + 1);
    Store32(session + 20224, 0);
    Store32(session + 20228, 0);
    Store32(session + 426716, kNone);
    Store32(session + 426720, kNone);
    const uint32_t valuesTo = session + 0x67A00;
    Call(ctx, base, memory_fill, valuesTo, 0u, 2264u);
    // The values of this state: since when
    CopyBytes(valuesTo, frame.Address(0), 8);
    Store32(session + 424440, 4);
    return Call(ctx, base, session_ask_for_update, session);
})

// Puts a session into state 5: this console leaves.
//   In:  r3 the session: +424440 its state, +424448 the values of the state
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82424648, session_begin_leaving, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kState = 424440, kValues = 424448, kJoined = 4, kLeaving = 5;
    // The values of this state: {how long something was put off, since when it leaves, -1}
    const uint32_t values = frame.Address(0);
    Store32(values, 0);
    Store32(values + 4, Now(ctx, base));
    Store32(values + 8, kNone);
    // The first one stays as it was while the console took part
    if (Load32(session + kState) == kJoined)
        Store32(values, Load32(session + kValues));
    Call(ctx, base, memory_fill, session + kValues, 0u, 2264u);
    const uint32_t copied = Call(ctx, base, memory_copy, session + kValues, values, 12u);
    Store32(session + kState, kLeaving);
    return copied;
})

// Puts a session into state 6: this console leads it.
//   In:  r3 the session: +48 the leading console, +19092 this one, +424440 its state
// (name unconfirmed)
H3_REPLACE_INT(82424708, session_begin_leading, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isHost = Call(ctx, base, session_is_host, session);
    // It wasn't leading before
    if (!True(isHost) && Load32(session + 424440) != 0)
    {
        Call(ctx, base, session_forget_what_was_told, session, 1u);
        Store32(session + 48, Load32(session + 19092));
    }
    const uint32_t valuesTo = session + 0x67A00;
    Call(ctx, base, memory_fill, valuesTo, 0u, 2264u);
    Store32(session + 424440, 6);
    return valuesTo;
})

// Puts a session into state 8: the host gives the lead to another console, because it leaves or because another one would be better.
//   In:  r3 the session: +20 its kind, +32 its members, +48 the leading console, +68 who is there, +19092 this console
//        r4 console: which one shall be the new host, or -1 if any will do
//        r5 isLeaving: 1 if this console leaves, so that it can't be the host any more
//        r6 isUrgent: 1 if there is no time to wait
//        r7 fifth: a yes or no that is kept with the state
// (name unconfirmed)
H3_REPLACE_INT(82424790, session_begin_handoff, {
    const uint32_t session = ctx.r3.u32, console = ctx.r4.u32, isLeaving = ctx.r5.u32, isUrgent = ctx.r6.u32, fifth = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t members = session + 32;
    const uint32_t machine = Call(ctx, base, bit_vector16_first_set, members);
    if (machine != kNone)
    {
        uint32_t machineNow = machine;
        // Send away the ones that aren't joined fully so far
        do
        {
            const uint32_t nextMachine = Call(ctx, base, bit_vector16_next_set, members, machineNow);
            if (Load32(session + 19092) != machineNow && Load32(session + 48) != machineNow
                && (ShiftBit(machineNow & 0x1F) & (Load32(((uint32_t(int32_t(machineNow) >> 5) + 17) << 2) + session))) != 0
                && Load32(machineNow * 280 + session + 108) != 8)
                Call(ctx, base, session_remove_console, members, machineNow);
            machineNow = nextMachine;
        } while (machineNow != kNone);
    }
    const uint32_t count = Call(ctx, base, session_count_ready_consoles, members);
    // Nobody else is there: just go
    if (int32_t(count) <= 1)
    {
        uint32_t answer = count;
        if (True(isLeaving))
            answer = Call(ctx, base, session_leave, session, 1u);
        return answer;
    }
    uint32_t endReason = kNone;
    if ((Load32(session + 20476) & 1) != 0)
    {
        const uint32_t endReasonAt = (Load32(session + 20476) & 1) != 0 ? session + 0x5000 : 0;
        endReason = Load32(endReasonAt);
    }
    uint32_t kind = 0;
    // How must the lead be handed over?
    if (Load32(session + 20) == 2)
        kind = 1;
    else
    {
        const uint32_t isRunning = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
            && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
        if (!True(isRunning) || Load32(TlsSlot(ctx, kGame) + 16) != 3 || True(isUrgent))
            kind = endReason == 0 || endReason == 4 ? 3 : 2;
    }
    // What the next state needs to know, 48 bytes: empty at first
    SetToZero(frame.Address(0), 48);
    Store8(frame.Address(0), isLeaving);
    Store32(frame.Address(24), kNone);
    // What time is it?
    const uint32_t now = Now(ctx, base);
    // When it began, whether it is urgent, and for which reason
    Store32(frame.Address(20), now);
    Store8(frame.Address(28), isUrgent);
    Store8(frame.Address(29), fifth);
    Store32(frame.Address(8), kind);
    // Which consoles it is about: one, or all of them
    const uint32_t machines = console == kNone ? Load32(session + 68) : ShiftBit(console);
    Store32(frame.Address(4), machines);
    if (True(isLeaving))
        Store32(frame.Address(4), machines & ~ShiftBit(Load32(session + 19092)));
    // State 8, with its values
    const uint32_t valuesTo = session + 0x67A00;
    Call(ctx, base, memory_fill, valuesTo, 0u, 2264u);
    const uint32_t copied = Call(ctx, base, memory_copy, valuesTo, frame.Address(0), 48u);
    Store32(session + 424440, 8);
    return copied;
})

// Lets this console take over the lead of a session (its state 9). All others have to join anew.
//   In:  r3 the session: {.., +8 the connections, .., +32 its members, +40 their version, .., +48 the leading console, .., +19092 this
//          console, .., +19100 for each console, 12 bytes: {(byte) 1 if it was answered, +4 its connection}, .., +424440 its state,
//          .., +426736 the system's own session}
//        r4 1 if the others have chosen this console (1 byte)
//        r5 which consoles aren't expected to come along, one bit for each
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82424A08, session_begin_new_lead, {
    constexpr uint32_t kNewLead = 9, kValuesOfState = 0x67A00, kValuesSize = 2264, kSharedValues = 0x4F08;
    constexpr uint32_t kConsoleSize = 280, kConnectionSize = 4328, kAsks = 1, kIsChangingHost = 1 << 3;
    const uint32_t session = ctx.r3.u32, isElected = ctx.r4.u32, missing = ctx.r5.u32, members = session + 32;
    GuestFrame frame(ctx, base, 128);
    const auto ThisConsole = [&] { return Load32(session + 19092); };
    const uint32_t oldLeader = Load32(session + 48);
    bool mustBeginValues = false;
    if (oldLeader != ThisConsole())
    {
        // It was still joining: from now on it is a session of its own
        if (Load32(session + 40) == kNone)
            Store32(session + 40, 1);
        // Without all the shared values the match can't go on
        if (!True(Call(ctx, base, shared_values_are_there, session + kSharedValues)))
        {
            Store32(session + 424428, Load32(session + 424428) | 1);
            mustBeginValues = true;
        }
        Store32(session + 48, ThisConsole());
    }
    // The new state and its values: {1, +4 (byte) 0, +5 (byte) was it chosen, +8 who led before, +12 since when, +16 who is missing, +20 and +24
    // this console as a bit, +28 0}
    const uint32_t state = frame.Address(16);
    SetToZero(state, 32);
    Store32(state, 1);
    Store8(state + 5, isElected);
    Store32(state + 8, oldLeader);
    Store32(state + 12, Now(ctx, base));
    Store32(state + 16, missing);
    Store32(state + 20, ShiftBit(ThisConsole()));
    Store32(state + 24, ShiftBit(ThisConsole()));
    Call(ctx, base, memory_fill, session + kValuesOfState, 0u, kValuesSize);
    Call(ctx, base, memory_copy, session + kValuesOfState, state, 32u);
    Store32(session + 424440, kNewLead);
    if (mustBeginValues)
        Call(ctx, base, session_values_begin, session);

    // All others must join anew
    for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone; console = Call(ctx, base, bit_vector16_next_set,
        members, console))
    {
        if (console == ThisConsole())
            continue;
        Store32(session + 108 + console * kConsoleSize, 1);
        Store32(session + 40, Load32(session + 40) + 1);
        Store32(session + 19096, Load32(session + 19096) + 1);
        Store32(session + 116 + console * kConsoleSize, Now(ctx, base));
    }
    Call(ctx, base, session_forget_what_was_told, session, 1u);
    // Answer those that ask already
    if (int32_t(Load32(session + 64)) > 1)
        for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone; console = Call(ctx, base, bit_vector16_next_set,
            members, console))
        {
            const uint32_t link = session + 19100 + console * 12, connection = Load32(link + 4);
            if (connection == kNone)
                continue;
            Store8(link, 1);
            const uint32_t connections = Load32(session + 8);
            if (Load32(connections + 2728 + connection * kConnectionSize) == kAsks)
                Call(ctx, base, connection_answer, connections, 0u, connection);
        }
    // The console's own session: forget a change of host that had begun
    const uint32_t systemSession = Load32(session + 426736), flags = frame.Address(0);
    Call(ctx, base, system_session_get_flags, flags, systemSession);
    if ((Load16(flags) & kIsChangingHost) != 0)
        return Call(ctx, base, system_session_undo_change_of_host, systemSession);
    return flags;
})

// Looks after a session that this console wants to join: connecting, then joining, and giving up after a while.
//   In:  r3 the session: {.., +8 the connections, .., +40 the version of its members, or -1, .., +48 the leading console, .., +19092 this
//          console, .., +424448 where the leading one is, .., +426688 when it began, +426692 when the last answer came, or -1, +426696
//          since when there is a connection, .., +426736 the system's own session, +426740 why it failed}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82425188, session_update_while_joining, {
    constexpr uint32_t kIsConnected = 2, kCouldNotConnect = 2, kCouldNotJoin = 3, kIsLetIn = 6;
    constexpr uint32_t kSharedValues = 0x4F08, kMyNumberMessage = 22, kIdSize = 8;
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t lastAnswer = Load32(session + 426692), since = lastAnswer != kNone ? lastAnswer : Load32(session + 426688);
    const int32_t waited = int32_t(Now(ctx, base) - since);
    // Gives up after some time; until then it asks again
    const auto GoOnAsking = [&](uint32_t mostTime, uint32_t problem) {
        if (waited <= int32_t(Load32(mostTime)))
            return Call(ctx, base, session_send_join_request, session);
        Store32(session + 426740, problem);
        return Call(ctx, base, session_leave, session, 0u);
    };
    if (Call(ctx, base, connection_get_address_state, Load32(session + 8), Load32(session + 424448)) != kIsConnected)
        return GoOnAsking(kConnectMilliseconds, kCouldNotConnect);
    if (Load32(session + 426696) == 0)
        Store32(session + 426696, Now(ctx, base));

    // It has joined when it knows the members, was let in by the leading console, and has all values that the session shares
    const auto IsLetIn = [&] { return int32_t(Load32(session + 108 + Load32(session + 19092) * 280)) >= int32_t(kIsLetIn); };
    if (Load32(session + 40) == kNone || !IsLetIn() || !True(Call(ctx, base, shared_values_are_there, session + kSharedValues)))
        return GoOnAsking(kJoinMilliseconds, kCouldNotJoin);
    Call(ctx, base, session_begin_joined, session);
    // Tell the leading console the number of the system's own session
    const uint32_t id = frame.Address(0);
    Store32(id, 0);
    Store32(id + 4, 0);
    const uint32_t result = Call(ctx, base, system_session_get_id, Load32(session + 426736), id);
    const uint32_t channel = Load32(session + 19104 + Load32(session + 48) * 12);
    if (channel == kNone)
        return result;
    return Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), channel, 0u, kMyNumberMessage, kIdSize, id);
})

// Looks after a session in state 8, in which the host gives the lead to another console: waits until one can take over, chooses the best,
// tells all others, and then hands it over. The host does so when it leaves, or when another one has a better connection.
//   In:  r3 the session: +32 its members, +48 the host, +68 which consoles are there, +19092 this console
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82425390, session_update_handoff, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kMembers = 32, kHost = 48, kWhoIsThere = 68, kConsoleSize = 280, kAddress = 40, kCanReach = 248, kNewHost = 19088,
        kSelf = 19092;
    // The values of state 8
    constexpr uint32_t kIsLeaving = 0, kCandidates = 4, kPurpose = 8, kIsReady = 12, kBegan = 20, kChosen = 24, kIsTold = 30, kToldAt = 32,
        kHasHeard = 36, kIsHandedOver = 40, kHandedOverAt = 44;
    enum Message : uint32_t { kHostHandoff = 16, kHostTransition = 18 };
    constexpr uint32_t kIsLost = 1;  // the state of a connection
    const uint32_t members = session + kMembers, state = session + 424448;
    const auto ConnectionOf = [&](uint32_t console) { return Load32((console + 1592) * 12 + session); };
    if (Load8(state + kIsReady) == 0)
    {
        // Can one of the other consoles reach all that are there?
        const auto OneReachesAll = [&] {
            const uint32_t all = Load32(session + kWhoIsThere);
            uint32_t console = Call(ctx, base, bit_vector16_first_set, members);
            const uint32_t host = Load32(session + kHost);
            while (console != kNone && (console == host || Load16(console * kConsoleSize + members + kCanReach) != all))
                console = Call(ctx, base, bit_vector16_next_set, members, console);
            return console != kNone;
        };
        // Best if all are connected with each other. While a match runs, and the host wants to go, one good console is enough
        const auto IsReady = [&] {
            if (!True(Call(ctx, base, network_session_has_waiting_peer, session)) && True(Call(ctx, base, session_all_are_connected, members)))
                return true;
            if (!True(Call(ctx, base, network_session_has_waiting_peer, session)) && Load32(state + kPurpose) == 0 && Load8(state + kIsLeaving) != 0
                && OneReachesAll())
                return true;
            // It has waited long enough
            const uint32_t began = Load32(state + kBegan);
            return int32_t(Now(ctx, base) - began) > int32_t(Load32(kLeaveMilliseconds));
        };
        if (IsReady())
            Store8(state + kIsReady, 1);
    }
    // Which of the others shall lead the session from now on?
    bool isOver = false;
    if (Load8(state + kIsReady) != 0 && Load32(state + kChosen) == kNone)
    {
        if (Load32(state + kCandidates) == 0)
            isOver = true;
        else
        {
            const uint32_t isLeaving = Load8(state + kIsLeaving);
            if (isLeaving != 0)
                Store32(state + kCandidates, Load32(state + kCandidates) & ~ShiftBit(Load32(session + kSelf)));
            // The one with the best connection. (The last two arguments are on the stack)
            const uint32_t candidates = Load32(state + kCandidates), purpose = Load32(state + kPurpose);
            Store8(frame.Address(15), 1);
            Store32(frame.Address(4), 0);
            const uint32_t quality = Call(ctx, base, session_choose_quality, frame.Address(16), session, purpose, 0u, isLeaving, 1u, kNone,
                ~candidates);
            const uint32_t best = uint32_t(int32_t(Load32(quality)) >> 27);
            if (best == Load32(session + kSelf))
                isOver = true;
            else if (best != kNone)
            {
                Store32(state + kChosen, best);
                Store32(state + kCandidates, Load32(state + kCandidates) & ~ShiftBit(best));
            }
        }
    }
    const uint32_t chosen = Load32(state + kChosen);
    if (chosen == kNone)
    {
        // There is nobody so far: wait, but not for ever
        const uint32_t began = Load32(state + kBegan);
        if (int32_t(Now(ctx, base) - began) >= int32_t(Load32(kLeaveAtOnceMilliseconds)))
            isOver = true;
    }
    else
    {
        if (Load8(state + kIsTold) == 0)
        {
            // Tell all of them who it is: {the number of the session, 8 bytes, +8 the address of the new host, +44 which console it is}
            constexpr uint32_t kMessageSize = 46;
            const uint32_t message = frame.Address(32);
            SetToZero(message, kMessageSize);
            Call(ctx, base, system_session_get_id, Load32(session + 426736), message);
            Store16(message + 44, chosen);
            Call(ctx, base, memory_copy, message + 8, members + chosen * kConsoleSize + kAddress, 36u);
            Call(ctx, base, session_send_to_all, session, 0u, kHostHandoff, kMessageSize, message);
            Store8(state + kIsTold, 1);
            Store32(state + kToldAt, Now(ctx, base));
            // This console itself doesn't have to answer, and those whose connection is lost can't
            Store32(state + kHasHeard, ShiftBit(Load32(session + kSelf)));
            for (uint32_t console = Call(ctx, base, bit_vector16_first_set, members); console != kNone; console = Call(ctx, base,
                bit_vector16_next_set, members, console))
                if (const uint32_t connection = ConnectionOf(console); connection != kNone && Load32(connection * 4328 + Load32(session + 8)
                    + 2728) == kIsLost)
                    Store32(state + kHasHeard, ShiftBit(console) | Load32(state + kHasHeard));
        }
        if (Load8(state + kIsTold) != 0 && Load8(state + kIsHandedOver) == 0)
        {
            const uint32_t toldAt = Load32(state + kToldAt), now = Now(ctx, base), haveHeard = Load32(state + kHasHeard);
            bool canBegin = haveHeard == Load32(session + kWhoIsThere);
            if (!canBegin && int32_t(now - toldAt) >= int32_t(Load32(kDropRepeat)))
            {
                // Too late: go on without the rest. If the chosen one itself hasn't answered, choose again
                const uint32_t newHost = Load32(state + kChosen);
                canBegin = (ShiftBit(newHost) & haveHeard) != 0;
                if (!canBegin)
                    Call(ctx, base, session_election_forget_console, session, newHost);
            }
            if (canBegin)
            {
                // Tell the new one that it can begin
                const uint32_t id = frame.Address(24);
                Store64(id, 0);
                Call(ctx, base, system_session_get_id, Load32(session + 426736), id);
                const uint32_t connection = ConnectionOf(Load32(state + kChosen));
                if (connection != kNone)
                    Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, 0u, kHostTransition, 8u, id);
                Store8(state + kIsHandedOver, 1);
                Store32(state + kHandedOverAt, Now(ctx, base));
                Store32(session + kNewHost, Load32(state + kChosen));
            }
        }
        if (Load8(state + kIsHandedOver) != 0)
        {
            // It was told, but it doesn't take over: choose again
            const uint32_t since = Load32(state + kHandedOverAt);
            if (int32_t(Now(ctx, base) - since) >= int32_t(Load32(kDropLimit)))
                Call(ctx, base, session_election_forget_console, session, Load32(state + kChosen));
        }
    }
    if (isOver)
    {
        // No other console can do it: this one stays the host, or ends the session if it wants to go
        const uint32_t isLeaving = Load8(state + kIsLeaving);
        Call(ctx, base, session_begin_leading, session);
        if (isLeaving != 0)
            Call(ctx, base, session_leave, session, 1u);
    }
    return ctx.r3.u32;
})

// Looks after a session in state 10, an election: the host is gone, and the consoles tell each other whom they can reach. The one that
// reaches most of them takes over the lead.
//   In:  r3 the session: +4 how it sends single packets, +8 the connections, +32 its members, +48 the host that is gone
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82425B40, session_update_election, {
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 912);
    constexpr uint32_t kMembers = 32, kHost = 48, kSystemNumber = 426736;
    // The values of state 10. What is sent to the others begins at +12. Each console has a place in the list of the election
    constexpr uint32_t kBegan = 0, kAskedAt = 4, kSelf = 8, kToSend = 12, kCount = 48, kAddresses = 52, kHostIsGone = 628, kReaches = 632,
        kHasAnswered = 696, kIsGivenUp = 700, kAnsweredAt = 704;
    constexpr uint32_t kSentSize = 684, kElectionMessage = 23, kConnectionWorks = 7;
    const uint32_t state = session + 424448, members = session + kMembers;
    // Those who haven't answered for a while are given up
    for (uint32_t i = 0, bit = 1; int32_t(i) < int32_t(Load32(state + kCount)); ++i, bit <<= 1)
    {
        if (i == Load32(state + kSelf) || (Load32(state + kIsGivenUp) & bit) != 0)
            continue;
        const uint32_t answeredAt = Load32(state + kAnsweredAt + i * 4);
        if (int32_t(Now(ctx, base) - answeredAt) < int32_t(Load32(kAnswerMilliseconds)))
            continue;
        Store32(state + kIsGivenUp, Load32(state + kIsGivenUp) | bit);
        Store32(state + kReaches + i * 4, 0);
    }
    // This console can tell that the old host is gone if it had a connection with it that doesn't work any more
    const uint32_t connection = Load32(Load32(session + kHost) * 12 + members + 19072);
    if (connection != kNone && Load32(connection * 4328 + Load32(session + 8) + 2728) != kConnectionWorks)
        Store32(state + kHostIsGone, ShiftBit(Load32(state + kSelf)) | Load32(state + kHostIsGone));
    // Tell the others from time to time what this console knows
    const uint32_t askedAt = Load32(state + kAskedAt);
    if (int32_t(Now(ctx, base) - askedAt) >= int32_t(Load32(kElectionMilliseconds)))
    {
        const uint32_t message = frame.Address(112);
        Call(ctx, base, memory_fill, message, 0u, kSentSize + 8);
        const uint32_t systemSession = Load32(session + kSystemNumber);
        Call(ctx, base, system_session_get_id, systemSession, message);
        Call(ctx, base, memory_copy, message + 8, state + kToSend, kSentSize);
        const uint32_t number = frame.Address(0), rawNumber = frame.Address(4), address = frame.Address(16), idOfSession = frame.Address(48);
        // The id of the session is needed to find out the numbers of the other consoles in the network
        if (True(Call(ctx, base, system_session_get_description, systemSession, 0u, idOfSession, number)))
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(state + kCount)); ++i)
            {
                if (i == Load32(state + kSelf) || Call(ctx, base, XNetXnAddrToInAddr, state + kAddresses + i * 36, idOfSession, rawNumber) != 0)
                    continue;
                // The address: {the number, .., +16 (2 bytes) the port, +18 (2 bytes) how many bytes the number has}
                const uint32_t raw = Load32(rawNumber);
                Store16(address + 18, 4);
                Store16(address + 16, 1000);
                Store32(address, raw);
                if (!True(Call(ctx, base, address_is_set, address)))
                    continue;
                enum Protection : uint32_t { kNotBegun = 0, kBegins = 1, kIsProtected = 2, kIsBroken = 3 };
                const uint32_t protection = Call(ctx, base, address_get_connection_state, address);
                if (protection == kIsProtected)
                    Call(ctx, base, view_add_message, Load32(session + 4), address, kElectionMessage, kSentSize + 8, message);
                // Without a protected connection: begin with one, so that it works the next time
                else if ((protection == kNotBegun || protection == kIsBroken) && True(Call(ctx, base, address_get_number, address, number)))
                    Call(ctx, base, XNetConnect, Load32(number));
            }
        Store32(state + kAskedAt, Now(ctx, base));
    }
    // Nobody was found for a long time: the session is lost
    const uint32_t began = Load32(state + kBegan);
    if (int32_t(Now(ctx, base) - began) >= int32_t(Load32(kElectionLimit)))
        return Call(ctx, base, session_host_is_lost, session);
    // Wait until each one has answered or was given up
    const uint32_t count = Load32(state + kCount);
    if ((Load32(state + kIsGivenUp) | Load32(state + kHasAnswered)) != ShiftBit(count) - 1)
        return ctx.r3.u32;
    // Who reaches the most? Of two that reach as many, the first one wins, so all consoles come to the same result
    uint32_t winner = kNone;
    int32_t most = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const int32_t reached = std::popcount(Load32(state + kReaches + i * 4)); reached > most)
        {
            winner = i;
            most = reached;
        }
    const uint32_t self = Load32(state + kSelf);
    if (winner != self)
        return ctx.r3.u32;
    // It is this console. Which of the members can it reach?
    const uint32_t reaches = Load32(state + kReaches + self * 4);
    uint32_t present = 0;
    for (uint32_t i = 0, bit = 1; int32_t(i) < int32_t(Load32(state + kCount)); ++i, bit <<= 1)
        if ((reaches & bit) != 0)
            if (const uint32_t console = Call(ctx, base, session_find_console_by_secure_address, members, state + kAddresses + i * 36);
                console != kNone)
                present |= ShiftBit(console);
    return Call(ctx, base, session_begin_new_lead, session, 1u, ~present);
})

// Tells whether the players whose consoles have a good connection belong to more than one group (a "party" that searches together).
//   In:  r3 the session: {.., +32 its members}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82426B58, session_has_several_groups, {
    constexpr uint32_t kIsGood = 0x100000, kPlayersOfConsole = 4;
    const uint32_t session = ctx.r3.u32, members = session + 32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t rules = (Load32(session + 420784) & 1) != 0 ? session + 0x66BB4 : 0;
    // The best console that wasn't looked at yet: {the upper five bits its number, or -1, .., a bit for a good connection, ..}
    const uint32_t found = frame.Address(16);
    const auto NextConsole = [&](uint32_t seen, uint32_t alsoBad) {
        Store8(frame.Address(15), alsoBad);
        Store32(frame.Address(4), 0);
        return Load32(Call(ctx, base, session_choose_quality, found, session, 1u, 0u, 0u, 0u, kNone, seen));
    };
    const auto NumberOf = [](uint32_t console) { return uint32_t(int32_t(console) >> 27); };
    const auto PlayerOf = [&](uint32_t console, uint32_t i) { return Load32(members + 300 + NumberOf(console) * 280 + i * 4); };
    const auto GroupOf = [&](uint32_t player) { return Load32(members + 4792 + player * 312); };
    // (The original asks once without looking at the answer)
    NextConsole(0, 1);

    // The first console with a good connection
    uint32_t seen = 0, first = 0;
    do
    {
        first = NextConsole(seen, 0);
        if (NumberOf(first) == kNone)
            return 0;
        seen |= ShiftBit(NumberOf(first));
    } while ((first & kIsGood) == 0);
    if (Load8(rules + 28) == 0)
        return 1;
    // The group of its first player
    uint32_t group = kNone;
    for (uint32_t i = 0; i < kPlayersOfConsole; ++i)
        if (const uint32_t player = PlayerOf(first, i); player != kNone)
        {
            group = GroupOf(player);
            break;
        }
    // Is there a player of another group at one of the others?
    while (true)
    {
        const uint32_t console = NextConsole(seen, 0);
        if (NumberOf(console) == kNone)
            return 0;
        seen |= ShiftBit(NumberOf(console));
        if ((console & kIsGood) == 0)
            continue;
        for (uint32_t i = 0; i < kPlayersOfConsole; ++i)
            if (const uint32_t player = PlayerOf(console, i); player != kNone && GroupOf(player) != group)
                return 1;
    }
})

// Tells whether a console has joined the running match and is ready for everything that is sent.
//   In:  r3 members: the members of the session, 280 bytes for each console
//        r4 machine: which one
// (name unconfirmed)
H3_REPLACE_INT(82426D40, session_machine_is_in_match, {
    const uint32_t members = ctx.r3.u32, machine = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isRunning = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    if (!True(isRunning) || Load32(TlsSlot(ctx, kGame) + 16) == 3)
        return 0;
    const uint32_t game = Load32(kSimulationWorld);
    const uint32_t gameKind = Load32(game + 8);
    if (gameKind != 7 && gameKind != 8)
        return 0;
    // Look it up by its address
    CopyBytes(frame.Address(0), machine * 280 + members + 82, 6);
    const uint32_t console = Call(ctx, base, simulation_find_console, game, frame.Address(0));
    if (console == 0)
        return 0;
    const uint32_t state = Load32(console + 48);
    // State 5: it takes part. State 4: is it nearly there?
    if (state == 5)
        return 1;
    if (state != 4)
        return 0;
    const uint32_t isReady = Call(ctx, base, simulation_view_has_all_things, console);
    if (!True(isReady))
        return 0;
    const uint32_t needed = Call(ctx, base, simulation_get_players_in_match, game);
    if ((Load32(console + 128) & needed) != needed)
        return 0;
    return 1;
})
