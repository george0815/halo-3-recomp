// The search for a match (the players that were found, the vote, the end), the list of all kinds of messages between the consoles, and
// big shared values that are sent in pieces.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/network_clock.h"
#include "cseries/bit_streams.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208F2B0, network_get_last_error);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(820934A8, wanted_file_set_version);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(8211AAC8, record_end_both);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82245320, match_statistics_take_from_host);
H3_GAME_FUNCTION(822467B8, match_statistics_apply_changes);
H3_GAME_FUNCTION(8239FCE0, simulation_find_view_for_channel);
H3_GAME_FUNCTION(823A0350, network_session_begin_end);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A2EC8, session_setting_set);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823BDB40, simulation_receive_update);
H3_GAME_FUNCTION(823BDC90, simulation_step_receive);
H3_GAME_FUNCTION(823C7550, broadcast_reply_write);
H3_GAME_FUNCTION(823C96C8, session_set_places);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823CB3F0, session_members_apply_update);
H3_GAME_FUNCTION(823CBC88, session_all_consoles_have_flag);
H3_GAME_FUNCTION(823CC8B0, session_peers_are_established);
H3_GAME_FUNCTION(823CFB98, session_forget_group);
H3_GAME_FUNCTION(823D0300, session_connection_is_to_host);
H3_GAME_FUNCTION(823D1400, session_host_is_lost);
H3_GAME_FUNCTION(823D33C8, network_answer_measuring_get_counts);
H3_GAME_FUNCTION(823D75E0, simulation_view_receive_state);
H3_GAME_FUNCTION(823D79C8, view_take_player_acknowledge);
H3_GAME_FUNCTION(823D7B48, simulation_view_receive_state_piece);
H3_GAME_FUNCTION(823D7D60, simulation_view_receive_player_actions);
H3_GAME_FUNCTION(823D8418, simulation_view_end_sending_state);
H3_GAME_FUNCTION(823D8D20, session_get_id_text);
H3_GAME_FUNCTION(823DD348, playlist_get_most_players);
H3_GAME_FUNCTION(823DEDD0, search_progress_set);
H3_GAME_FUNCTION(823E1140, random_number_choice_set);
H3_GAME_FUNCTION(823EB3D0, session_find_first_real_user);
H3_GAME_FUNCTION(823EBD18, matchmaking_give_match_up);
H3_GAME_FUNCTION(823EC868, results_get_countdown);
H3_GAME_FUNCTION(823EC908, results_find_group_of_console);
H3_GAME_FUNCTION(823ED500, shared_two_numbers_set_second);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(823EEBB8, message_read);
H3_GAME_FUNCTION(823F4108, network_message_handle_without_connection);
H3_GAME_FUNCTION(823F55F8, session_handle_leave);
H3_GAME_FUNCTION(823F5680, network_message_handle_election);
H3_GAME_FUNCTION(823F5770, session_handle_shared_value_wishes);
H3_GAME_FUNCTION(823F5848, channel_handle_connect_establish);
H3_GAME_FUNCTION(823F8C08, session_parameters_take_update);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(824139E0, shared_playlists_set_all);
H3_GAME_FUNCTION(82414010, shared_playlist_set_all);
H3_GAME_FUNCTION(82414DB8, shared_rematch_set_all);
H3_GAME_FUNCTION(82415E18, kept_messages_add);
H3_GAME_FUNCTION(82424A08, session_begin_new_lead);
H3_GAME_FUNCTION(824260C8, session_choose_quality);
H3_GAME_FUNCTION(8243CDB8, gathering_state_fill);
H3_GAME_FUNCTION(8243CEB8, matchmaking_describe_group);
H3_GAME_FUNCTION(82441E18, socket_make);
H3_GAME_FUNCTION(82441EA8, socket_make_non_blocking);
H3_GAME_FUNCTION(82441F68, socket_close);
H3_GAME_FUNCTION(82442520, socket_open);
H3_GAME_FUNCTION(824425F8, address_to_system);
H3_GAME_FUNCTION(82442A18, session_message_is_over);
H3_GAME_FUNCTION(82442AF0, session_message_thrown_out);
H3_GAME_FUNCTION(82442BD8, session_message_new_leader_chosen);
H3_GAME_FUNCTION(82442D40, session_message_leader_accepted);
H3_GAME_FUNCTION(82442E58, session_message_new_leader);
H3_GAME_FUNCTION(82443110, session_message_connection_refused);
H3_GAME_FUNCTION(82443220, session_message_member_is_there);
H3_GAME_FUNCTION(82443310, session_message_new_leader_refused);
H3_GAME_FUNCTION(824434C0, session_take_election);
H3_GAME_FUNCTION(82443C88, session_message_election_refused);
H3_GAME_FUNCTION(82443DC8, session_message_console_facts);
H3_GAME_FUNCTION(82443ED0, session_message_pass_group_lead);
H3_GAME_FUNCTION(82443FC0, session_message_throw_out);
H3_GAME_FUNCTION(824440D0, session_message_player_add);
H3_GAME_FUNCTION(82444260, session_message_player_refused);
H3_GAME_FUNCTION(82444340, session_message_remove_player);
H3_GAME_FUNCTION(82444428, session_message_player_facts);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590950, game_rand);
H3_GAME_FUNCTION(82609A70, XNetXnAddrToMachineId);
H3_GAME_FUNCTION(82609C70, network_setsockopt);
H3_GAME_FUNCTION(82609C90, network_bind);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kSecondsToVote = 0x82808A28;  // how long the players can vote against a match
    constexpr uint32_t kSecondsAfterVeto = 0x82808A30;  // how long the next match is shown after a vote against the first one
    constexpr uint32_t kSecondsToBegin = 0x82808A34;  // how long it takes until the match begins
    constexpr uint32_t kSecondsWithoutVeto = 0x82808A38;  // how long a match is shown that nobody can vote against
    constexpr uint32_t kMessage = 0x831AB038;  // the message that has come

    // Whole seconds from one time in milliseconds to another one
    uint32_t SecondsBetween(uint32_t from, uint32_t to) { return uint32_t(int32_t(to - from) / 1000); }
    // Seconds that are left are never shown as less than 0
    uint32_t NotBelowZero(uint32_t seconds) { return int32_t(seconds) >= 0 ? seconds : 0; }

    // One kind of message between the consoles. The game has a list of 46 kinds, 36 bytes each
    struct MessageKind
    {
        uint32_t number;
        uint32_t name;                      // the text with its name
        uint32_t settings;                  // 2: it has no contents
        uint32_t leastBytes, mostBytes;     // a message of another size is not accepted
        uint32_t write, read;               // the functions that put it into a packet, and take it out of one
        uint32_t compare = 0, dispose = 0;  // .. that compare two of them, and give back the memory of one (or 0)
    };
    void WriteMessageKind(uint32_t kinds, const MessageKind& kind)
    {
        const uint32_t entry = kinds + kind.number * 36;
        Store8(entry, 1);
        Store32(entry + 4, kind.name);
        Store32(entry + 8, kind.settings);
        Store32(entry + 12, kind.leastBytes);
        Store32(entry + 16, kind.mostBytes);
        Store32(entry + 20, kind.write);
        Store32(entry + 24, kind.read);
        Store32(entry + 28, kind.compare);
        Store32(entry + 32, kind.dispose);
    }

    // One kind of value that all members of a session share. The game has a list of them, 32 bytes each. A value is there twice: as the
    // leader has set it, and as a member wishes to have it. In this game both are always written, read and stored in the same way
    struct SharedValueKind
    {
        uint32_t number;
        uint32_t name;
        uint32_t write, read;
        uint32_t bytes;
    };
    void WriteSharedValueKind(uint32_t kinds, const SharedValueKind& kind)
    {
        const uint32_t entry = kinds + kind.number * 32;
        Store8(entry, 1);
        Store32(entry + 4, kind.name);
        for (const uint32_t place : {entry + 8, entry + 20})
        {
            Store32(place, kind.write);
            Store32(place + 4, kind.read);
            Store32(place + 8, kind.bytes);
        }
    }

    // A value that is too big for one message (the rules, the changed map, the description of a film). It is packed and sent in pieces of
    // 128 bytes. The value stands in its place twice: as the leader has set it, and as a member wishes to have it. Then follows what is
    // needed for the pieces:
    //   {+0 for each of the 16 consoles the last piece that was sent to it, +64 the last piece of a wish that was sent,
    //    +68 the last piece that has come, +72 the last piece of a wish that has come, +76 the packed bytes, +most how many they are,
    //    their checksum, the number of pieces, and then the packed bytes of the wish and the same three numbers again}
    struct BigValue
    {
        uint32_t value;                                      // where the value begins
        uint32_t size;                                       // its size in bytes, not packed
        uint32_t most;                                       // how many bytes it may have when it is packed
        PPCFunc* clear;                                      // sets it to its usual state (0: not needed here)
        uint32_t Wish() const { return value + size; }       // the value that is wished for
        uint32_t Pieces() const { return value + 2 * size; }
        uint32_t Packed(bool isWish) const { return Pieces() + 76 + (isWish ? most + 12 : 0); }
        uint32_t LastTaken(bool isWish) const { return Pieces() + (isWish ? 72 : 68); }
        uint32_t MostPieces() const { return Packed(true) + most + 12; }
    };
    constexpr uint32_t kPieceSize = 128;  // how many bytes of a big value go into one message

    // Packs the value or the wish, and notes how many bytes and pieces that makes and their checksum. Returns the checksum, or nothing if it
    // doesn't fit
    std::optional<uint32_t> PackIntoPieces(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t sharedValue, const BigValue& big,
        bool isWish)
    {
        const uint32_t stream = frame.Address(0);
        const uint32_t packed = sharedValue + big.Packed(isWish);
        const uint32_t byteCountAt = packed + big.most, checksumAt = byteCountAt + 4, pieceCountAt = byteCountAt + 8;
        // A stream of bits that writes to the place for the packed bytes
        Store32(stream + 8, big.most);
        Store32(stream + 12, 1);
        Store32(stream, packed);
        Store32(stream + 4, packed + big.most);
        Call(ctx, base, bitstream_reset, stream, 0u);
        const uint32_t functions = Load32(sharedValue), next = Load32(stream);
        Store32(stream + 12, 1);
        Store32(stream + 16, 1);
        const uint32_t write = Load32(functions + (isWish ? 72 : 64));
        Store32(stream + 24, 0);
        Store32(stream + 28, 0);
        Store32(stream + 52, 0);
        Store8(stream + 20, 0);
        Store32(stream + 44, next);
        Store32(stream + 48, 0);
        Store32(stream + 32, 0);
        Store32(stream + 36, 0);
        Store32(stream + 40, 0);
        Store32(stream + 152, 0);
        Store32(stream + 156, 0);
        // Each kind of value has a function that writes it
        CallIndirect(ctx, base, write, sharedValue, stream, sharedValue + (isWish ? big.Wish() : big.value), 0u, 0u, 0u, 0u, next);
        Call(ctx, base, bitstream_write_finish, stream);
        // Did it fit?
        const uint32_t bitsWritten = Load32(stream + 24);
        if (Load8(stream + 20) != 0 || int32_t(bitsWritten) > int32_t(Load32(stream + 8) << 3))
            return std::nullopt;
        // Whole bytes, and whole pieces
        const uint32_t byteCount = uint32_t(int32_t(Load32(stream + 40) + bitsWritten + 7) / 8);
        const uint32_t wholePieces = uint32_t(int32_t(byteCount) / int32_t(kPieceSize));
        Store32(byteCountAt, byteCount);
        Store32(pieceCountAt, byteCount != wholePieces * kPieceSize ? wholePieces + 1 : wholePieces);
        Store32(checksumAt, kNone);
        const uint32_t checksum = Call(ctx, base, crc_checksum_buffer, kNone, packed, byteCount);
        Store32(checksumAt, checksum);
        return checksum;
    }
    // Nothing is packed: no bytes, no pieces, no checksum
    void ForgetPieces(uint32_t sharedValue, const BigValue& big, bool isWish)
    {
        const uint32_t byteCountAt = sharedValue + big.Packed(isWish) + big.most;
        Store32(byteCountAt, kNone);
        Store32(byteCountAt + 8, kNone);
        Store32(byteCountAt + 4, kNone);
    }

    // Takes one piece: {its number, +4 the bytes, +132 how many pieces there are, +136 how many bytes, +140 their checksum}. When all are
    // there, the value is unpacked into the function's own part of the stack (+160) and copied. Returns 0 if something was wrong with it.
    uint32_t TakePiece(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t sharedValue, uint32_t piece, const BigValue& big,
        bool isWish)
    {
        const uint32_t packed = sharedValue + big.Packed(isWish), lastTakenAt = sharedValue + big.LastTaken(isWish);
        const uint32_t byteCountAt = packed + big.most, checksumAt = byteCountAt + 4, pieceCountAt = byteCountAt + 8;
        const uint32_t number = Load32(piece);
        // The first one tells how many there are; the others must come in their order
        if (number == 0)
        {
            const uint32_t pieceCount = Load32(piece + 132), byteCount = Load32(piece + 136);
            if (int32_t(pieceCount) <= 0 || int32_t(pieceCount) > int32_t(Load32(sharedValue + big.MostPieces())) || int32_t(byteCount) <= 0)
                return 0;
            // (The original doesn't ask this for a wish)
            if (!isWish && byteCount > big.most)
                return 0;
            Store32(pieceCountAt, pieceCount);
            Store32(byteCountAt, byteCount);
            Store32(checksumAt, Load32(piece + 140));
        }
        else if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(pieceCountAt)) || number != Load32(lastTakenAt) + 1)
        {
            return 0;
        }
        // Put its bytes behind the others; the last piece may be shorter
        const bool isLast = number == Load32(pieceCountAt) - 1;
        const uint32_t byteCount = isLast ? Load32(byteCountAt) - number * kPieceSize : kPieceSize;
        Call(ctx, base, memory_copy, packed + number * kPieceSize, piece + 4, byteCount);
        const uint32_t pieceCount = Load32(pieceCountAt);
        Store32(lastTakenAt, Load32(piece));
        if (Load32(piece) != pieceCount - 1)
            return 1;
        // All are there: is the checksum right?
        if (Call(ctx, base, crc_checksum_buffer, kNone, packed, Load32(byteCountAt)) != Load32(checksumAt))
            return 0;
        // Unpack it; each kind of value has a function that reads it
        const uint32_t stream = frame.Address(0), unpacked = frame.Address(160);
        Call(ctx, base, bitstream_initialize, stream, packed, Load32(byteCountAt));
        Call(ctx, base, *big.clear, unpacked + 8);
        Call(ctx, base, memory_fill, unpacked, 0u, big.size);
        Call(ctx, base, bitstream_reset, stream, 3u);
        const uint32_t isRead = CallIndirect(ctx, base, Load32(Load32(sharedValue) + (isWish ? 76 : 68)), sharedValue, stream, unpacked);
        if (!True(isRead))
            return isRead;
        const uint32_t value = sharedValue + big.value;
        if (!isWish)
        {
            Call(ctx, base, memory_copy, value, unpacked, big.size);
            return isRead;
        }
        // The leader has got the wish of a member. Is it something new? Then it is the value from now on ..
        Store32(stream + 16, 5);
        uint32_t same = 0;
        while (same < big.size && Load8(value + same) == Load8(unpacked + same))
            ++same;
        if (same < big.size || (Load32(sharedValue + 40) & 1) == 0)
        {
            Call(ctx, base, memory_copy, value, unpacked, big.size);
            Store32(sharedValue + 40, Load32(sharedValue + 40) | 1);
            // .. and none of the 16 consoles has it yet
            for (uint32_t console = 0; console < 16; ++console)
                Store8(sharedValue + 24 + console, 0);
            CallMethod(ctx, base, sharedValue, 0);
        }
        return isRead;
    }
    // Something was wrong with a piece: begins from anew
    void ForgetTakenPieces(uint32_t sharedValue, const BigValue& big, bool isWish)
    {
        ForgetPieces(sharedValue, big, isWish);
        Store32(sharedValue + big.LastTaken(isWish), kNone);
    }

    // The values that are sent in this way
    constexpr BigValue kRulesValue = { 44, 616, 6144, nullptr };
    constexpr BigValue kChangedMapValue = { 48, 0xE098, 0x7000, &map_variant_construct };
    constexpr BigValue kFilmSettingsValue = { 48, 0xF818, 0x8800, &game_description_clear };

    // Collects the players of a list that aren't in another one: {+0 bits: 1 the entry is used, 2 the player has a kept place, 4 may play
    // online, .., +8 the player's number}, 16 entries of 16 bytes. What is written about them stands in the system's session: +1328 the
    // numbers, +1456 who may play online, +1472 whose place is a kept one, +1488 how many. Returns whether there are any
    bool CollectMissing(uint32_t session, uint32_t list, uint32_t otherList, bool placeMustFit)
    {
        constexpr uint32_t kPlayers16 = 16, kEntryBytes = 16;
        enum : uint32_t { kIsUsed = 1, kIsKept = 2 };
        const uint32_t countAt = session + 1488;
        for (uint32_t i = 0; i < kPlayers16; ++i)
        {
            const uint32_t entry = list + i * kEntryBytes, bits = Load16(entry);
            if ((bits & kIsUsed) == 0)
                continue;
            bool isThere = false;
            for (uint32_t j = 0; j < kPlayers16 && !isThere; ++j)
            {
                const uint32_t other = otherList + j * kEntryBytes, otherBits = Load16(other);
                isThere = (otherBits & kIsUsed) != 0 && Load64(other + 8) == Load64(entry + 8)
                    && (!placeMustFit || ((bits ^ otherBits) & kIsKept) == 0);
            }
            if (isThere)
                continue;
            const uint32_t count = Load32(countAt);
            Store64(session + 1328 + count * 8, Load64(entry + 8));
            Store8(session + 1456 + count, (bits >> 2) & 1);
            if (!placeMustFit)
                Store8(session + 1472 + count, (bits >> 1) & 1);
            Store32(countAt, count + 1);
        }
        return int32_t(Load32(countAt)) > 0;
    }

}

// Gives the group that was found all it needs for the match: the way of playing, the maps, the number of players, and random numbers.
//   In:  r3 matchmaking: {.., +12 the life cycle of the session: {.., +80 the own group's session, +88 the session of the group that was found}}
H3_REPLACE_INT(823E4780, matchmaking_set_up_match, {
    const uint32_t matchmaking = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t lifeCycle = Load32(matchmaking + 12);
    const uint32_t foundSession = Load32(lifeCycle + 88);
    const uint32_t ownSession = Load32(lifeCycle + 80);
    // The session's mode (8): a match is put together
    Call(ctx, base, session_parameter_set_number, foundSession + 0x4F08, 8u);
    const uint32_t ownPlaylist = (Load32(ownSession + 420784) & 1) != 0 ? ownSession + 0x66BB4 : 0;
    // The own group's choice is the choice of all
    Call(ctx, base, shared_playlist_set_all, foundSession + 0x66B88, ownPlaylist);
    // The list of all playlists, and what the search preferred
    const uint32_t ownPlaylists = (Load32(ownSession + 416384) & 1) != 0 ? ownSession + 0x65A84 : 0;
    Call(ctx, base, shared_playlists_set_all, foundSession + 0x65A58, ownPlaylists);
    const uint32_t ownPreference = (Load32(ownSession + 421028) & 1) != 0 ? ownSession + 0x66CA8 : 0;
    Call(ctx, base, session_part_set_number, foundSession + 0x66C7C, ownPreference);
    // Which version of the network messages they use
    Store32(frame.Address(8), 2);
    Call(ctx, base, session_part_set_number, foundSession + 0x7924, frame.Address(8));
    // How many may play
    const uint32_t mostPlayers = Call(ctx, base, playlist_get_most_players, Load32(kOnlineSettings));
    Call(ctx, base, shared_two_numbers_set_second, foundSession + 0x4F4C, mostPlayers);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    // The number of the match
    Call(ctx, base, random_bytes_make, 8u, frame.Address(8));
    Call(ctx, base, random_number_choice_set, foundSession + 0x7848, frame.Address(8));
    const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
    const uint32_t timeOfDay = Call(ctx, base, time_get_seconds, 0u);
    // The number that all chances of the match come from
    const uint32_t ticksOfProcessor = Call(ctx, base, game_rand);
    Store32(frame.Address(8), (ticksOfProcessor ^ timeOfDay) ^ milliseconds);
    Call(ctx, base, session_part_set_number, foundSession + 0x7888, frame.Address(8));
    // The match doesn't end yet
    Store8(frame.Address(0), 0);
    Call(ctx, base, session_setting_set, foundSession + 0x7A84, frame.Address(0));
    // The number that all consoles sign the match with, is that of the system's session (or else what stands there by chance)
    const uint32_t systemSession = Load32(foundSession + 426736);
    if (systemSession != kNone)
        Store64(frame.Address(8), Load64(kSystemSessionDoneNumber + systemSession * 1592));
    return Call(ctx, base, random_number_choice_set, foundSession + 0x65A18, frame.Address(8));
})

// Tells the group how the search goes on: how many seconds are left, and how many consoles have answered.
//   In:  r3 matchmaking
// (name unconfirmed)
H3_REPLACE_INT(823E6D70, matchmaking_choosing_tell_progress, {
    const uint32_t matchmaking = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kToldBytes = 32, kLooksForPlayers = 2;
    constexpr uint32_t kMostTold = 255;  // the count that is told stays below that, and begins again at 0 then
    const uint32_t session = Load32(Load32(matchmaking + 12) + 88), playlist = Load32(kOnlineSettings);
    const uint32_t counts = frame.Address(16), told = frame.Address(48), description = frame.Address(80);
    // What will be told: {the state, +4 the seconds that are left, +8 .. in all, +12 how many consoles have answered, ..}
    SetToZero(told, kToldBytes);
    Store32(told, kLooksForPlayers);
    // How many consoles have answered until now
    const uint32_t progress = session + 0x66CDC;
    uint32_t answered = (Load32(session + 421080) & 1) != 0 && Load32(progress) == kLooksForPlayers ? Load32(progress + 12) : 0;
    // Once a second: add the consoles that have answered since the last time
    if (int32_t(SecondsBetween(Load32(matchmaking + 248), Now(ctx, base))) >= 1)
    {
        if (True(Call(ctx, base, system_session_get_description, Load32(session + 426736), 0u, description, 0u))
            && True(Call(ctx, base, network_answer_measuring_get_counts, description, counts)))
        {
            const uint32_t countBefore = Load32(matchmaking + 252), countNow = Load32(counts + 16);
            Store32(matchmaking + 252, countNow);
            answered = (countNow - countBefore + answered) % kMostTold;
        }
        Store32(matchmaking + 248, Now(ctx, base));
    }
    // How many seconds are left
    const uint32_t secondsAllowed = Load32(playlist + 204), secondsPassed = SecondsBetween(Load32(matchmaking + 44), Now(ctx, base));
    Store32(told + 12, answered);
    Store32(told + 4, NotBelowZero(secondsAllowed - secondsPassed));
    Store32(told + 8, secondsAllowed);
    // All members hear of it
    return Call(ctx, base, search_progress_set, session + 0x66CB0, told);
})

// Tells whether the search may end: everybody is there, or it has lasted long enough.
//   In:  r3 matchmaking
//   Out: r3 = 1 if so
H3_REPLACE_INT(823E7218, matchmaking_choosing_is_over, {
    const uint32_t matchmaking = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1072);
    const uint32_t playlist = Load32(kOnlineSettings);
    // Everybody is there: as many players as this playlist can have
    Call(ctx, base, matchmaking_describe_group, Load32(Load32(matchmaking + 12) + 88), frame.Address(16));
    const uint32_t mostPlayers = Call(ctx, base, playlist_get_most_players, playlist);
    if (Load32(frame.Address(20)) == mostPlayers)
        return 1;
    // Or the time has run out: since the last one has come, or in all
    const uint32_t secondsForOneMore = Load32(playlist + 200), secondsAtMost = Load32(playlist + 204);
    const uint32_t lastPlayerTime = Load32(matchmaking + 48);
    const uint32_t leftForOneMore = NotBelowZero(secondsForOneMore - SecondsBetween(lastPlayerTime, Now(ctx, base)));
    const uint32_t beginTime = Load32(matchmaking + 44);
    const uint32_t leftAtMost = NotBelowZero(secondsAtMost - SecondsBetween(beginTime, Now(ctx, base)));
    return leftForOneMore == 0 || leftAtMost == 0 ? 1 : 0;
})

// Tells whether the players that were found are the same as before, with the same team mates.
//   In:  r3 matchmaking: +56 how many there were, +64 who they were, 24 bytes each
//   Out: r3 = 1 if nobody is new
// (name unconfirmed)
H3_REPLACE_INT(823E86C0, matchmaking_teams_are_unchanged, {
    const uint32_t matchmaking = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t foundSession = Load32(Load32(matchmaking + 12) + 88), members = foundSession + 32;
    const uint32_t playlistRules = (Load32(foundSession + 420784) & 1) != 0 ? foundSession + 0x66BB4 : 0;
    // In a playlist with teams even the number of players must be the same
    if (Load8(playlistRules + 3) != 0 && Load32(foundSession + 4552) != Load32(matchmaking + 56))
        return 0;

    // Tells whether a player was there before: {the number of the console, .., +16 the player's own number}
    const auto WasThere = [&](uint32_t playerAt) {
        const uint32_t console = Load32(playerAt), consoleNumberAt = frame.Address(8);
        Store32(consoleNumberAt, 0);
        Store32(consoleNumberAt + 4, 0);
        // The console's number comes from its address in the network
        if (!True(Call(ctx, base, console_is_online)) || Call(ctx, base, XNetXnAddrToMachineId, console * 280 + members + 40,
            consoleNumberAt) != 0) return false;
        const uint32_t countBefore = Load32(matchmaking + 56);
        for (uint32_t number = 0; int32_t(number) < int32_t(countBefore); ++number)
        {
            const uint32_t known = matchmaking + 64 + number * 24;
            if (Load64(known) == Load64(consoleNumberAt) && Load64(known + 16) == Load64(playerAt + 84))
                return true;
        }
        return false;
    };

    uint32_t newOnes = 0;
    for (uint32_t player = 0; player < 16; ++player)
    {
        // Is there a player on this place?
        if ((Load32(members + 4524) & ShiftBit(player)) == 0)
            continue;
        const uint32_t playerAt = foundSession + 4572 + player * 312;
        // Without teams guests don't count: they play wherever the one plays who has brought them. (The first 16 bits of a player's
        // number: 9 for somebody who is known online, and two bits, 0xC0, that say that this is a guest)
        const uint32_t kindOfPlayer = Load16(playerAt + 84);
        if (Load8(playlistRules + 3) == 0 && (kindOfPlayer & 0xF) == 9 && (kindOfPlayer & 0xC0) != 0)
            continue;
        if (!WasThere(playerAt))
            newOnes |= ShiftBit(player);
    }
    return newOnes == 0 ? 1 : 0;
})

// Tells whether all players of this console that are in the match are still signed in as the same persons.
//   In:  r3 matchmaking
//   Out: r3 = 1 if so
H3_REPLACE_INT(823E8D30, matchmaking_own_players_are_signed_in, {
    constexpr uint32_t kPlayerBytes = 312, kUserBytes = 4056;
    const uint32_t matchmaking = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t foundSession = Load32(Load32(matchmaking + 12) + 88), members = foundSession + 32;
    const uint32_t ownConsole = Load32(foundSession + 19092);
    // Go through all players of the match, but look only at those of this console
    uint32_t ownPlayerCount = 0;
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set_4524,
        members, i))
    {
        const uint32_t player = members + i * kPlayerBytes;
        if (Load32(player + 4540) != ownConsole)
            continue;
        // Is somebody signed in at the player's controller, and has the account the same number as in the match?
        const uint32_t user = kUserFiles + 16 + Load32(player + 4556) * kUserBytes;
        if ((Load8(user) & 1) == 0 || Load64(user + 8) != Load64(player + 4624))
            return 0;
        ++ownPlayerCount;
    }
    return int32_t(ownPlayerCount) > 0 ? 1 : 0;
})

// Counts who doesn't like the match that was chosen, while the vote is open: if more than half don't, the next one is taken.
//   In:  r3 matchmaking
//        r4 vote: +0 the state, +8 the seconds left, +12 the votes, +16 the players, +20 which match
H3_REPLACE_INT(823E9CD0, voting_update_while_open, {
    const uint32_t vote = ctx.r4.u32, matchmaking = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t lifeCycle = Load32(matchmaking + 12), foundSession = Load32(lifeCycle + 88), members = foundSession + 32;
    const uint32_t isHost = Call(ctx, base, session_is_host, foundSession);
    if (!True(isHost))
        return isHost;
    // How many players there are, and how many of them don't like the match
    const uint32_t playerCount = Load32(foundSession + 4552);
    Store32(vote + 12, 0);
    Store32(vote + 16, playerCount);
    for (uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members); player != kNone; player = Call(ctx, base,
        bit_vector16_next_set_4524, members, player))
    {
        if (Load8(player * 312 + members + 4636) != 0)
            Store32(vote + 12, Load32(vote + 12) + 1);
    }
    // How long the vote still lasts. One second more is shown, so that "0" comes only when it is over
    const uint32_t beginTime = Load32(matchmaking + 48);
    const uint32_t now = Now(ctx, base);
    const uint32_t left = NotBelowZero(Load32(kSecondsToVote) - SecondsBetween(beginTime, now) + 1);
    Store32(vote + 8, left);
    if (left != 0)
        return now;

    // The time is over. More than half don't like it: the next of the four matches is taken
    if (int32_t(Load32(vote + 12)) > int32_t(Load32(vote + 16)) / 2)
    {
        const uint32_t matches = (Load32(foundSession + 419828) & 1) != 0 ? foundSession + 0x667F8 : 0;
        const uint32_t matchNumber = Load32(vote + 20);
        // What they didn't like is kept
        Store8(lifeCycle + 143, 1);
        const uint32_t copied = Call(ctx, base, memory_copy, lifeCycle + 152, matchNumber * 108 + matches, 108u);
        const uint32_t nextMatch = matchNumber + 1;
        // There is no other one
        if (int32_t(nextMatch) >= 4)
        {
            const uint32_t givenUp = Call(ctx, base, matchmaking_give_match_up, matchmaking);
            Store32(vote, 2);
            return givenUp;
        }
        Store32(vote + 20, nextMatch);
        Store8(matchmaking + 40, uint32_t(Load8(matchmaking + 40)) | 1);
        Store32(vote, 2);
        return copied;
    }
    // It is taken; the seconds until it begins count from now on
    const uint32_t agreedTime = Now(ctx, base);
    Store32(matchmaking + 48, agreedTime);
    Store32(vote, 4);
    return agreedTime;
})

// Counts the seconds after a vote, until the match begins or the next vote.
//   In:  r3 matchmaking
//        r4 vote: +0 the state, +8 the seconds left
H3_REPLACE_INT(823E9EC0, voting_update_after, {
    enum : uint32_t { kIsRefused = 3, kIsTaken = 4, kIsLoaded = 5 };  // states of the vote
    constexpr uint32_t kMatchBegins = 3;
    const uint32_t vote = ctx.r4.u32, matchmaking = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t session = Load32(Load32(matchmaking + 12) + 88);
    // Only the leader counts; the others hear of it
    if (!True(Call(ctx, base, session_is_host, session)))
        return ctx.r3.u32;
    // Shows how many of the seconds of a setting are left since the last step. One more is shown, so that 0 comes only when it is over.
    // (The original compares two numbers on the stack, the seconds and a 0, and takes the greater one)
    const auto ShowSecondsLeft = [&](uint32_t settingAt, uint32_t leftAt, uint32_t zeroAt) {
        const uint32_t since = Load32(matchmaking + 48), now = Now(ctx, base);
        const uint32_t left = Load32(settingAt) - SecondsBetween(since, now) + 1;
        Store32(zeroAt, 0);
        Store32(leftAt, left);
        Store32(vote + 8, NotBelowZero(left));
    };
    switch (Load32(vote))
    {
    case kIsRefused: ShowSecondsLeft(kSecondsAfterVeto, frame.Address(0), frame.Address(4)); break;
    case kIsTaken: ShowSecondsLeft(kSecondsWithoutVeto, frame.Address(0), frame.Address(4)); break;
    case kIsLoaded: ShowSecondsLeft(kSecondsToBegin, frame.Address(4), frame.Address(0)); break;
    }
    // The time is over: the session goes on
    if (Load32(vote + 8) == 0)
        Call(ctx, base, session_parameter_set_number, session + 0x4F08, kMatchBegins);
    return ctx.r3.u32;
})

// Takes one of the matches the players could vote on, and begins to read its rules and its map from the files of the playlist.
//   In:  r3 matchmaking
//        r4 matchNumber: which one, 0 to 3
H3_REPLACE_INT(823EA068, voting_choose_match, {
    constexpr uint32_t kTextBin = 0x82045320, kTextMapVariantsBin = 0x82045334;
    const uint32_t matchmaking = ctx.r3.u32, matchNumber = ctx.r4.u32;
    GuestFrame frame(ctx, base, 608);
    const uint32_t foundSession = Load32(Load32(matchmaking + 12) + 88);
    // The playlist of the session: its number leads to its folder. And the matches that the players could vote on
    const uint32_t playlist = (Load32(foundSession + 420784) & 1) != 0 ? foundSession + 0x66BB4 : 0;
    const uint32_t matches = (Load32(foundSession + 419828) & 1) != 0 ? foundSession + 0x667F8 : 0;
    // Is there such a match?
    if (int32_t(matchNumber) >= 0 && matchNumber < 4)
    {
        const uint32_t playlistNumber = Load16(playlist);
        Store8(frame.Address(0), 0);
        Store32(frame.Address(256), 0);
        Store32(frame.Address(260), 0);
        Store32(frame.Address(268), 0);
        Store32(frame.Address(264), 600);
        // The file with the rules
        Call(ctx, base, storage_format_path, frame.Address(0));
        const uint32_t matchOffset = matchNumber * 108;
        const uint32_t match = matchOffset + matches;
        Call(ctx, base, text_print_more_256, frame.Address(0), kTextBin, playlistNumber, match + 4, 10u);
        Store32(frame.Address(268), 0);
        Store32(frame.Address(260), 1);
        Call(ctx, base, wanted_file_set, kRulesFile, frame.Address(0));
        // Which version it must be
        Call(ctx, base, wanted_file_set_version, kRulesFile, match + 36);
        Call(ctx, base, wanted_file_step, kRulesFile);
        Store8(kRulesFileIsGood, 0);
        Store8(kRulesFileIsRead, 0);
        // The same for the file with the changed map
        const uint32_t playlistNumber2 = Load16(playlist);
        Store8(frame.Address(272), 0);
        Store32(frame.Address(528), 0);
        Store32(frame.Address(532), 0);
        Store32(frame.Address(536), 600);
        Store32(frame.Address(540), 0);
        Call(ctx, base, storage_format_path, frame.Address(272));
        Call(ctx, base, text_print_more_256, frame.Address(272), kTextMapVariantsBin, playlistNumber2, match + 56, 12u);
        Store32(frame.Address(532), 1);
        Store32(frame.Address(540), 0);
        Call(ctx, base, wanted_file_set, kMapFile, frame.Address(272));
        Call(ctx, base, wanted_file_set_version, kMapFile, match + 88);
        const uint32_t isRead = Call(ctx, base, wanted_file_step, kMapFile);
        Store8(kMapFileIsGood, 0);
        Store8(kMapFileIsRead, 0);
        // What was read before doesn't count any more (the bits 1, 8 and 16); 2: the files are being read
        const uint32_t flags = Load8(matchmaking + 40);
        Store8(matchmaking + 40, flags & 0xF7);
        Store8(matchmaking + 40, flags & 0xE7);
        Store8(matchmaking + 40, flags & 0xE6);
        Store8(matchmaking + 40, (flags & 0xE6) | 2);
        return isRead;
    }
    // No match is left
    // So the search is given up (mode 10), and nobody else gets in
    Call(ctx, base, session_set_places, foundSession + 32, 0u, 0u, 0u);
    return Call(ctx, base, session_parameter_set_number, foundSession + 0x4F08, 10u);
})

// The group that was found leaves a match: notes how long it has lasted, and the menu comes.
//   In:  r3 lifeCycleState: +48 the number of the match
//        r4 nextState
H3_REPLACE_INT(823EAB30, life_cycle_in_online_match_exit, {
    const uint32_t lifeCycleState = ctx.r3.u32, nextState = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t lifeCycle = Load32(lifeCycleState + 12);
    const uint32_t ownSession = Load32(lifeCycle + 80);
    // Who may join is as usual again
    if (Load8(kLifeCycle) != 0)
    {
        const uint32_t session = Load32(kThirdSession);
        if (Load32(session + 424440) != 0)
            Store8(session + 426753, 0);
    }
    const uint32_t isMatchRunning = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    // It is this match that still runs: ends it
    if (True(isMatchRunning) && (Load64(TlsSlot(ctx, kGame) + 24)) == (Load64(lifeCycleState + 48)))
        Call(ctx, base, network_session_begin_end, 1u);
    const uint32_t isHost = Call(ctx, base, session_is_host, ownSession);
    uint32_t last = isHost;
    // What the next search must know: how many seconds the match has lasted, and who is in the group
    if (True(isHost))
    {
        const uint32_t beginTime = Load32(lifeCycleState + 44);
        Store32(lifeCycle + 284, SecondsBetween(beginTime, Now(ctx, base)));
        last = Call(ctx, base, gathering_state_fill, lifeCycle + 128);
    }
    if (Load32(nextState + 8) != 16 && Load8(kStaysInMatch) == 0)
        return Call(ctx, base, main_request_menu);
    return last;
})

// Puts together what the page after a match shows: how long until the next one, who stays together, and what the playlist is called.
//   In:  r3 results
//        r4 description: goes here: {the kind of page (5), +4 the name of the playlist, +68 how many are in the own group, +72 .. in all,
//           +76 whether there are teams, +80 the seconds, +88 whether groups may stay together, +92 .. +100 bits for the players, ..}
// (name unconfirmed)
H3_REPLACE_INT(823EB490, results_describe_state, {
    const uint32_t description = ctx.r4.u32, results = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t lifeCycle = Load32(results + 12), session = Load32(lifeCycle + 88), members = session + 32;
    // Is everything known? The playlist, its names, and how far the search is
    if ((Load32(session + 420784) & 1) == 0 || (Load32(session + 416384) & 1) == 0 || (Load32(session + 421080) & 1) == 0)
        return results;
    const uint32_t ownSession = Load32(lifeCycle + 80);
    const uint32_t playlistRules = session + 0x66BB4, playlists = session + 0x65A84, progress = session + 0x66CDC;
    // 5: the page after a match
    if (Load32(progress) != 5)
        return results;

    // The group (team) that a player was found with; without teams all are in group 0
    const auto GroupOf = [&](uint32_t foundSession, uint32_t player) {
        const uint32_t rules = (Load32(foundSession + 420784) & 1) != 0 ? foundSession + 0x66BB4 : 0;
        return Load8(rules + 3) != 0 ? Load32(player * 312 + foundSession + 4824) : 0;
    };
    const uint32_t ownGroup = Call(ctx, base, results_find_group_of_console, results, Load32(session + 19092));
    Store32(description, 5);
    Store32(description + 80, Load32(progress + 4));
    Store32(description + 84, Load32(progress + 8));
    Store8(description + 104, (uint32_t(Load16(results + 40)) >> 6) & 1);
    Store8(description + 88, Load8(playlistRules + 5));

    // Count the players of each group
    const uint32_t groupCounts = frame.Address(0);
    for (uint32_t group = 0; group < 16; ++group)
        Store32(groupCounts + group * 4, 0);
    const uint32_t firstPlayer = Call(ctx, base, bit_vector16_first_set_4524, members), foundSession = Load32(Load32(results + 12) + 88);
    for (uint32_t player = firstPlayer; player != kNone; player = Call(ctx, base, bit_vector16_next_set_4524, members, player))
    {
        const uint32_t group = GroupOf(foundSession, player);
        if (group != kNone)
            Store32(groupCounts + group * 4, Load32(groupCounts + group * 4) + 1);
    }

    // May they stay together? The playlist must allow it, there must be room, and somebody else must be in the group
    const uint32_t ownCount = Load32(ownSession + 4552);
    const bool isRoom = Load8(playlistRules + 5) != 0 && int32_t(ownCount) < int32_t(Load32(playlistRules + 36));
    const bool mayStay = ownGroup != kNone && isRoom && int32_t(Load32(groupCounts + ownGroup * 4)) > int32_t(ownCount);
    Store8(description + 89, mayStay ? 1 : 0);
    // Bits for players: +92 one for each console that shows this page, +96 those of them who want to stay, +100 all who would stay
    Store32(description + 92, 0);
    Store32(description + 96, 0);
    Store32(description + 100, 0);
    if (mayStay)
    {
        for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone; member = Call(ctx, base,
            bit_vector16_next_set, members, member))
        {
            if (((Load32(member * 280 + members + 276) >> 15) & 1) == 0)
                continue;
            // The player who stands for this console
            const uint32_t player = Call(ctx, base, session_find_first_real_user, members, member);
            if (player == kNone || GroupOf(Load32(Load32(results + 12) + 88), player) != ownGroup)
                continue;
            const uint32_t playerBit = ShiftBit(player);
            Store32(description + 92, playerBit | Load32(description + 92));
            const uint32_t wantsToStay = Load32(description + 96);
            Store32(description + 96, Load8(player * 312 + members + 4637) != 0 ? playerBit | wantsToStay : wantsToStay & ~playerBit);
        }
        // Everybody at the same console stays, too
        const auto ConsoleNumberOf = [&](uint32_t player) { return Load64((Load32(player * 312 + members + 4540) + 1) * 280 + members); };
        uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members);
        const uint32_t whoStays = Load32(description + 96);
        for (; player != kNone; player = Call(ctx, base, bit_vector16_next_set_4524, members, player))
        {
            if ((ShiftBit(player) & whoStays) == 0)
                continue;
            const uint64_t consoleNumber = ConsoleNumberOf(player);
            Store32(description + 100, ShiftBit(player) | Load32(description + 100));
            for (uint32_t other = Call(ctx, base, bit_vector16_first_set_4524, members); other != kNone;
                 other = Call(ctx, base, bit_vector16_next_set_4524, members, other))
            {
                if (other != player && ConsoleNumberOf(other) == consoleNumber)
                    Store32(description + 100, ShiftBit(other) | Load32(description + 100));
            }
        }
    }

    // What the playlist is called: look for its number in the list
    uint32_t answer = kNone;
    const uint32_t playlistCount = Load32(playlists + 160);
    for (uint32_t index = 0; int32_t(index) < int32_t(playlistCount); ++index)
    {
        const uint32_t entry = playlists + 164 + index * 48;
        if (Load16(entry) == Load16(playlistRules))
        {
            answer = entry + 16;
            Call(ctx, base, utf8_string_to_wide, answer, description + 4, 32u);
            break;
        }
    }
    Store8(description + 76, Load8(playlistRules + 3));
    Store8(description + 77, Load8(playlistRules + 6));
    Store32(description + 68, Load32(ownSession + 4552));
    Store32(description + 72, Load32(session + 4552));
    // (Only left over)
    return answer;
})

// What the leader does after a match: counts the seconds until all go apart, finds out which groups want to stay together for one more
// match, and who would lead each of them.
//   In:  r3 results: {.., +12 the life cycle, .., +40 bits, +44 when the last second was taken away}
// (name unconfirmed)
H3_REPLACE_INT(823EBD68, results_update_leader, {
    enum : uint32_t { kCountsFaster = 2, kIsReady = 11, kHasValue = 1, kStepAfterMatch = 5 };
    constexpr uint32_t kGroups = 16, kGroupBytes = 72, kRematchBytes = 1156;
    const uint32_t results = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1376);
    const uint32_t session = Load32(Load32(results + 12) + 88), members = session + 32;
    // {+0 (byte) whether the seconds run, +4 how many are left}
    const uint32_t countdown = frame.Address(16), secondsAt = countdown + 4;
    Call(ctx, base, results_get_countdown, results, countdown);
    // Everybody is ready: the seconds go faster
    if (True(Call(ctx, base, session_all_consoles_have_flag, members, 0u, kIsReady)))
    {
        if ((Load16(results + 40) & kCountsFaster) == 0)
        {
            Store32(results + 44, Now(ctx, base));
            Store16(results + 40, Load16(results + 40) | kCountsFaster);
        }
        const uint32_t secondsGone = SecondsBetween(Load32(results + 44), Now(ctx, base));
        // A second has passed: take it away once more
        if (int32_t(secondsGone) > 0)
        {
            Store32(secondsAt, NotBelowZero(Load32(secondsAt) - secondsGone));
            Store32(results + 44, Now(ctx, base));
        }
        Store8(countdown, 1);
    }
    // Which groups want to stay together for one more match?
    if (True(Call(ctx, base, session_peers_are_established, members)))
    {
        // For each of the 16 groups a bit for each console that wants to stay with it
        const uint32_t consolesOfGroups = frame.Address(32);
        for (uint32_t group = 0; group < kGroups; ++group)
            Store32(consolesOfGroups + group * 4, 0);
        for (uint32_t member = Call(ctx, base, bit_vector16_first_set, members); member != kNone;
             member = Call(ctx, base, bit_vector16_next_set, members, member))
        {
            if (((Load32(member * 280 + members + 276) >> 12) & 1) == 0)
                continue;
            const uint32_t group = Call(ctx, base, results_find_group_of_console, results, member);
            if (group != kNone)
                Store32(consolesOfGroups + group * 4, ShiftBit(member) | Load32(consolesOfGroups + group * 4));
        }
        // The shared value "matchmaking-rematch-data" is made anew: {one bit for each group that stays, +4 the groups, 72 bytes each:
        // {the console that leads it, +4 its consoles, +8 (byte) 1 if +9 is known, +9 how its new session is reached, 60 bytes}}
        const uint32_t rematch = frame.Address(96);
        const uint32_t rematchBefore = (Load32(session + 421356) & kHasValue) != 0 ? session + 0x66DF0 : rematch;
        Call(ctx, base, memory_fill, rematch, 0u, kRematchBytes);
        for (uint32_t i = 0; i < kGroups; ++i)
        {
            // One console alone has nobody to stay with
            const uint32_t consoles = Load32(consolesOfGroups + i * 4), consoleCount = uint32_t(std::popcount(consoles));
            if (consoleCount <= 1)
                continue;
            // Which of them is the best to lead? All others of the session are left out. (Two more arguments are on the stack)
            const uint32_t otherConsoles = Load32(session + 68) ^ consoles;
            Store8(frame.Address(15), 0);
            Store32(frame.Address(4), 0);
            const uint32_t quality = Call(ctx, base, session_choose_quality, frame.Address(24), session, 0u, 0u, 0u, 0u, consoleCount,
                otherConsoles);
            // Its number stands in the first 5 bits
            const uint32_t bestConsole = uint32_t(int32_t(Load32(quality)) >> 27);
            if (bestConsole == kNone)
                continue;
            const uint32_t entry = rematch + 4 + i * kGroupBytes, entryBefore = rematchBefore + 4 + i * kGroupBytes;
            Store32(entry, bestConsole);
            Store32(entry + 4, consoles);
            // The same one as before: keep what is known about the new session
            if (bestConsole == Load32(entryBefore) && Load8(entryBefore + 8) != 0)
            {
                Store8(entry + 8, 1);
                Call(ctx, base, memory_copy, entry + 9, entryBefore + 9, 60u);
            }
            Store32(rematch, Load32(rematch) | ShiftBit(i));
        }
        Call(ctx, base, shared_rematch_set_all, session + 0x66DC4, rematch);
    }
    // All members hear of the seconds that are left: {5 after a match, +4 the countdown, .. nothing}
    const uint32_t progress = frame.Address(32), lifeCycle = Load32(results + 12);
    SetToZero(progress, 32);
    Store32(progress, kStepAfterMatch);
    Store64(progress + 4, Load64(countdown));
    return Call(ctx, base, search_progress_set, Load32(lifeCycle + 88) + 0x66CB0, progress);
})

// Packs the answer to a console that looks for games in the network.
//   In:  r3 answer: what the other console wants to know about this game
//        r5 memory: it goes here, 1020 bytes
//   Out: r3 = how many bytes, or 0
H3_REPLACE_INT(823ECC50, broadcast_reply_pack, {
    const uint32_t answer = ctx.r3.u32, memory = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    // A stream of bits that writes into the memory
    Store32(frame.Address(0), memory);
    Store32(frame.Address(4), memory + 1020);
    Store32(frame.Address(12), 1);
    Store32(frame.Address(8), 1020);
    // The writer
    Call(ctx, base, bitstream_reset, frame.Address(0), 0u);
    const uint32_t memoryNow = Load32(frame.Address(0));
    Store32(frame.Address(12), 1);
    Store32(frame.Address(16), 1);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(52), 0);
    Store8(frame.Address(20), 0);
    Store32(frame.Address(44), memoryNow);
    Store32(frame.Address(48), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(152), 0);
    Store32(frame.Address(156), 0);
    // The answer itself
    Call(ctx, base, broadcast_reply_write, frame.Address(0), answer);
    // Write the last bits, too. It counts only if all had room; the size is in whole bytes
    Call(ctx, base, bitstream_write_finish, frame.Address(0));
    const uint32_t bitsWritten = Load32(frame.Address(24));
    if (!(int32_t(bitsWritten) > int32_t(Load32(frame.Address(8)) << 3)))
        return uint32_t(int32_t(Load32(frame.Address(40)) + bitsWritten + 7) / 8);
    return 0;
})

// Unpacks how the session works in the network, and tests whether each number is in its limits.
//   In:  r3 reader
//        r4 values: goes here, 100 bytes
//   Out: r3 = 1 if they are good
// (name unconfirmed)
H3_REPLACE_INT(823ED2A0, session_value_rules_of_network_read, {
    const uint32_t values = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Read = [&](uint32_t offset, uint32_t bits) { Store32(values + offset, Call(ctx, base, bitstream_read_bits, stream, bits)); };
    const auto ReadMemory = [&](uint32_t offset, uint32_t bits) { Call(ctx, base, bitstream_read_raw, stream, values + offset, bits); };
    Read(0, 3);
    Read(4, 1);
    Read(8, 1);
    Read(12, 1);
    Read(24, 1);
    // The number of the session (64 bits), its key (128 bits) and the address of the console (288 bits)
    ReadMemory(28, 64);
    ReadMemory(36, 128);
    ReadMemory(52, 288);
    Read(88, 2);
    ReadMemory(16, 64);
    Read(92, 5);
    Store8(values + 96, Call(ctx, base, bitstream_read_bool, stream));

    // Is each number in its limits, and was there enough to read?
    const auto IsBelow = [&](uint32_t offset, uint32_t limit) { return Load32(values + offset) < limit; };
    const bool isInLimits = IsBelow(0, 7) && IsBelow(4, 2) && IsBelow(8, 2) && IsBelow(92, 20) && IsBelow(24, 2) && IsBelow(88, 3);
    return isInLimits && !IsBroken(stream) ? 1 : 0;
})

// Unpacks what a session is doing: the number, the state and when it began.
//   In:  r3 reader
//        r4 sessionMode: goes here, 12 bytes
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823ED860, session_value_session_mode_read, {
    const uint32_t reader = ctx.r3.u32, sessionMode = ctx.r4.u32;
    constexpr int32_t kModes = 13;  // 0 is none
    GuestFrame frame(ctx, base, 32);
    Store32(sessionMode, Call(ctx, base, bitstream_read_bits, reader, 32u));
    Store32(sessionMode + 4, Call(ctx, base, bitstream_read_bits, reader, 5u));
    Store32(sessionMode + 8, Call(ctx, base, bitstream_read_bits, reader, 32u));
    if (IsBroken(reader))
        return 0;
    const int32_t number = int32_t(Load32(sessionMode)), mode = int32_t(Load32(sessionMode + 4));
    return mode > 0 && mode < kModes && number >= 0 ? 1 : 0;
})

// Opens a port of the network for this console.
//   In:  r3 kindOfPort
//        r4 portNumber
//        r5 mayBroadcast
//        r6 socketAt: the connection goes here
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(823EDD28, network_port_open, {
    const uint32_t socketAt = ctx.r6.u32, mayBroadcast = ctx.r5.u32, portNumber = ctx.r4.u32, kindOfPort = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t socket = Call(ctx, base, socket_make, kindOfPort);
    if (socket == 0)
        return 0;
    const auto MayUseNetwork = [&] { return Load8(kNetworkCanBeUsed) != 0 && Load8(kNetworkHasBegun) != 0; };
    const uint32_t sizeAt = frame.Address(0), address = frame.Address(16), systemAddress = frame.Address(48);

    // Bind it to the port: address 0 stands for this console, 4 is the size of an address
    Store16(address + 16, portNumber);
    Store16(address + 18, 4);
    Store32(address, 0);
    bool isGood = false;
    if (MayUseNetwork() && True(Call(ctx, base, address_to_system, address, sizeAt, systemAddress))
        && True(Call(ctx, base, socket_open, socket, address)))
    {
        const uint32_t error = Call(ctx, base, network_bind, Load32(socket), systemAddress, Load32(sizeAt));
        isGood = error == 0;
        if (!isGood)
            Call(ctx, base, network_get_last_error);
    }
    // The game must never wait for it
    if (isGood)
        isGood = True(Call(ctx, base, socket_make_non_blocking, socket));
    // It may send to all consoles in the network at once: the system's setting 32 (of the group 0xFFFF) with the value 1
    if (isGood && True(mayBroadcast))
    {
        isGood = false;
        Store32(sizeAt, 1);
        if (MayUseNetwork() && Load32(socket) != kNone)
        {
            const uint32_t error = Call(ctx, base, network_setsockopt, Load32(socket), 0xFFFFu, 32u, sizeAt, 4u);
            isGood = error == 0;
            if (!isGood)
                Call(ctx, base, network_get_last_error);
        }
    }
    if (isGood)
    {
        Store32(socketAt, socket);
        return 1;
    }
    // Something didn't work: close it again, and give back its memory
    Call(ctx, base, socket_close, socket);
    const uint32_t library = Call(ctx, base, library_global_get);
    Call(ctx, base, RtlFreeHeap, library, 0u, socket);
    return 0;
})

// Closes the two ports of the network.
//   In:  r3 ports: {.., +12 (byte) they are open, .., +16 the two sockets}
H3_REPLACE_INT(823EDFC8, network_ports_close, {
    const uint32_t ports = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // +16 the two sockets. Close each one that is open, and give back its memory
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t socketAt = ports + 16 + i * 4, socket = Load32(socketAt);
        if (socket == 0)
            continue;
        Call(ctx, base, socket_close, socket);
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, socket);
        Store32(socketAt, 0);
    }
    Store8(ports + 12, 0);
    return ctx.r3.u32;
})

// Makes a number of bytes smaller, so that it fits into a packet of the network and into whole blocks of 8 bytes.
//   In:  r3 isUnsecured: 1 without the console's own protection
//        r4 headerSize: how many bytes the head of the packet takes
//        r5 sizeAt: the number stands here, and is changed here
//   Out: r3 = 1 if something fits
// (name unconfirmed)
H3_REPLACE_INT(823EE0B8, packet_limit_size, {
    // A packet of the network has 1264 bytes at most; the console's own protection takes 2 of them and the head
    constexpr int32_t kMostBytes = 1264, kMostProtected = 1262, kBlock = 8;
    const uint32_t sizeAt = ctx.r5.u32, headerSize = ctx.r4.u32;
    const bool isUnsecured = True(ctx.r3.u32);
    const auto WholeBlocks = [](int32_t bytes) { return bytes / kBlock * kBlock; };
    const int32_t most = isUnsecured ? kMostBytes : WholeBlocks(kMostProtected - int32_t(headerSize));
    if (most < 0)
        return 0;
    // What doesn't fill a whole block has to wait for the next packet (less than one block goes alone)
    if (const int32_t size = int32_t(Load32(sizeAt)); size > kBlock)
        Store32(sizeAt, WholeBlocks(size));
    if (int32_t(Load32(sizeAt)) > most)
        Store32(sizeAt, most);
    return 1;
})

// Tells how many bytes a packet really needs in the network, with all that goes around it. The game counts with it how much a connection
// carries.
//   In:  r4 packet: {which kind of socket, .., +28 how many bytes, .., +1568 how many bytes the head has}
//   Out: r3 = how many bytes
H3_REPLACE_INT(823EE6A8, packet_get_size_on_wire, {
    // What goes around each packet in the network: 44 bytes, and one more for all kinds but the first
    constexpr uint32_t kFirstKind = 1, kAround = 44;
    const uint32_t packet = ctx.r4.u32, size = Load32(packet + 28);
    // The contents are sent in whole blocks of 8 bytes
    const uint32_t rest = size - uint32_t(int32_t(size) / 8 * 8);
    const uint32_t bytes = int32_t(rest) > 0 ? size - rest + 8 : size;
    return Load32(packet + 1568) + kAround + (Load32(packet) == kFirstKind ? 0 : 1) + bytes;
})

// Takes a packet that came without a connection: reads one message after the other, and does what each says.
//   In:  r3 messageGate: {.., +12 the kinds of messages, +16 who does what they say}
//        r4 address: from where it came
//        r5 reader: the packet
//   Out: r3 = 1 if the packet was good
H3_REPLACE_INT(823EE788, message_gate_take_packet, {
    constexpr uint32_t kIsRead = 5;
    const uint32_t reader = ctx.r5.u32, address = ctx.r4.u32, messageGate = ctx.r3.u32;
    GuestFrame frame(ctx, base, 65600);
    const uint32_t sizeAt = frame.Address(0), kindAt = frame.Address(4), message = frame.Address(16);
    Call(ctx, base, bitstream_reset, reader, 3u);
    // Is it broken, or shorter than it should be?
    if (IsBroken(reader))
        return 0;
    // A bit in front of each message says that there is one more
    uint32_t isGood = 1;
    while (True(Call(ctx, base, bitstream_read_bool, reader)))
    {
        Store32(sizeAt, 0);
        isGood = Call(ctx, base, message_read, Load32(messageGate + 12), reader, kindAt, sizeAt, message);
        if (!True(isGood))
            return isGood;
        // Do what it says
        if (const uint32_t handler = Load32(messageGate + 16); handler != 0)
            Call(ctx, base, network_message_handle_without_connection, handler, address, Load32(kindAt), Load32(sizeAt), message);
    }
    Store32(reader + 16, kIsRead);
    return isGood;
})

// Puts the messages without a connection on the list of all kinds of messages: the question whether somebody is there, and the search
// for games.
//   In:  r3 first: only kept
H3_REPLACE_INT(823EF138, network_message_types_register_out_of_band, {
    constexpr uint32_t kTextPing = 0x82043D70, kTextPong = 0x82045C78, kTextBroadcastSearch = 0x82045C80, kTextBroadcastReply = 0x82045C94,
        kNetworkMessagePingWrite = 0x823EED60, kNetworkMessagePingRead = 0x823EEDA8, kNetworkMessagePongWrite = 0x823EEE48,
        kNetworkMessagePongRead = 0x823EEE98, kNetworkMessageBroadcastSearchWrite = 0x823EEF58,
        kNetworkMessageBroadcastSearchRead = 0x823EEF98, kNetworkMessageBroadcastReplyWrite = 0x823EF028,
        kNetworkMessageBroadcastReplyRead = 0x823EF070;
    // Number, name, settings, smallest and biggest size, the functions that write and read it, .. compare it, .. free it
    constexpr MessageKind kKinds[] = {
        // Is somebody there? And the answer
        {0, kTextPing, 0, 12, 12, kNetworkMessagePingWrite, kNetworkMessagePingRead},
        {1, kTextPong, 0, 12, 12, kNetworkMessagePongWrite, kNetworkMessagePongRead},
        // Who plays something in this network? And the answer
        {2, kTextBroadcastSearch, 0, 16, 16, kNetworkMessageBroadcastSearchWrite, kNetworkMessageBroadcastSearchRead},
        {3, kTextBroadcastReply, 0, 5080, 5080, kNetworkMessageBroadcastReplyWrite, kNetworkMessageBroadcastReplyRead},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkMessageTypes);
    for (const MessageKind& kind : kKinds)
        WriteMessageKind(kinds, kind);
    // (Only left over)
    return kNetworkMessagePongWrite;
})

// Puts the messages that open and close a connection on the list of all kinds of messages.
//   In:  r3 first: only kept
H3_REPLACE_INT(823EF610, network_message_types_register_connect, {
    constexpr uint32_t kTextConnectRequest = 0x82045CA4, kTextConnectRefuse = 0x82045CB4, kTextConnectEstablish = 0x82045CC4,
        kTextConnectClosed = 0x82045CD8, kNetworkMessageConnectRequestWrite = 0x823EF290, kNetworkMessageConnectRequestRead = 0x823EF2D0,
        kNetworkMessageConnectRefuseWrite = 0x823EF360, kNetworkMessageConnectRefuseRead = 0x823EF3A0,
        kNetworkMessageConnectEstablishWrite = 0x823EF430, kNetworkMessageConnectEstablishRead = 0x823EF470,
        kNetworkMessageConnectClosedWrite = 0x823EF500, kNetworkMessageConnectClosedRead = 0x823EF550;
    // Number, name, settings, smallest and biggest size, the functions that write and read it, .. compare it, .. free it
    constexpr MessageKind kKinds[] = {
        // Open a connection, refuse it, say that it stands, close it
        {4, kTextConnectRequest, 0, 8, 8, kNetworkMessageConnectRequestWrite, kNetworkMessageConnectRequestRead},
        {5, kTextConnectRefuse, 0, 8, 8, kNetworkMessageConnectRefuseWrite, kNetworkMessageConnectRefuseRead},
        {6, kTextConnectEstablish, 0, 8, 8, kNetworkMessageConnectEstablishWrite, kNetworkMessageConnectEstablishRead},
        {7, kTextConnectClosed, 0, 12, 12, kNetworkMessageConnectClosedWrite, kNetworkMessageConnectClosedRead},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkMessageTypes);
    for (const MessageKind& kind : kKinds)
        WriteMessageKind(kinds, kind);
    // (Only left over)
    return kTextConnectRefuse;
})

// Unpacks a message in which a console wants to become the host: which consoles it can reach, and how good the connection to each is.
//   In:  r3 reader
//        r5 message: goes here, 692 bytes
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823F0548, network_message_election_read, {
    const uint32_t reader = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kMostConsoles = 16, kAddressSize = 36, kCount = 44, kAddresses = 48, kOwnQuality = 624, kQualities = 628;
    GuestFrame frame(ctx, base, 64);
    // The session, and who sends this
    Call(ctx, base, bitstream_read_raw, reader, message, 64u);
    Call(ctx, base, bitstream_read_raw, reader, message + 8, kAddressSize * 8);
    Store32(message + kOwnQuality, Call(ctx, base, bitstream_read_bits, reader, 16u));
    const uint32_t count = Call(ctx, base, bitstream_read_bits, reader, 5u);
    Store32(message + kCount, count);
    if (count > kMostConsoles)
        return 0;
    // The consoles that it can reach: their addresses, and how good the connection to each is
    for (uint32_t console = 0; console < Load32(message + kCount); ++console)
    {
        Call(ctx, base, bitstream_read_raw, reader, message + kAddresses + console * kAddressSize, kAddressSize * 8);
        Store32(message + kQualities + console * 4, Call(ctx, base, bitstream_read_bits, reader, 16u));
    }
    return IsBroken(reader) ? 0 : 1;
})

// Unpacks a message in which a console doesn't accept another one as the host: why, and who is it then.
//   In:  r3 reader
//        r5 message: goes here, 52 bytes
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823F06B8, network_message_election_refuse_read, {
    const uint32_t reader = ctx.r3.u32, message = ctx.r5.u32;
    constexpr uint32_t kLastReason = 10, kAddressBits = 36 * 8;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, bitstream_read_raw, reader, message, 64u);
    Store32(message + 8, Call(ctx, base, bitstream_read_bits, reader, 4u));
    // The address of the console that is the host, if it is known
    const uint32_t hasAddress = Call(ctx, base, bitstream_read_bool, reader);
    Store8(message + 12, hasAddress);
    if (True(hasAddress))
        Call(ctx, base, bitstream_read_raw, reader, message + 13, kAddressBits);
    // The reasons are 1 to 10
    return !IsBroken(reader) && Load32(message + 8) >= 1 && Load32(message + 8) <= kLastReason ? 1 : 0;
})

// Puts the messages of a session on the list of all kinds of messages: joining, leaving, the end, a new host and the common time.
//   In:  r3 first: only kept
H3_REPLACE_INT(823F0968, network_message_types_register_session_protocol, {
    constexpr uint32_t kTextJoinRequest = 0x82045CE8, kTextPeerConnect = 0x82045CF8, kTextJoinAbort = 0x82045D08,
        kTextJoinRefuse = 0x82045D14, kTextLeaveSession = 0x82045D20, kTextLeaveAcknowledge = 0x82045D30, kTextSessionDisband = 0x82045D44,
        kTextSessionBoot = 0x82045D54, kTextHostHandoff = 0x82045D64, kTextPeerHandoff = 0x82045D74, kTextHostTransition = 0x82045D84,
        kTextHostReestablish = 0x82045D94, kTextHostDecline = 0x82045DA8, kTextPeerReestablish = 0x82045DB8,
        kTextPeerEstablish = 0x82045DCC, kTextElection = 0x82045DDC, kTextElectionRefuse = 0x82045DE8, kTextTimeSynchronize = 0x82045DF8,
        kNetworkMessageJoinRequestWrite = 0x823EF768, kNetworkMessageJoinRequestRead = 0x823EF9F0,
        kNetworkMessagePeerConnectWrite = 0x823EFCF8, kNetworkMessagePeerConnectRead = 0x823EFD48,
        kNetworkMessageJoinAbortWrite = 0x823EFDF0, kNetworkMessageJoinAbortRead = 0x823EFE30, kNetworkMessageJoinRefuseWrite = 0x823EFEC0,
        kNetworkMessageJoinRefuseRead = 0x823EFF00, kNetworkMessageSessionIdWrite = 0x823EFF90,
        kNetworkMessageLeaveSessionRead = 0x823EFFA0, kNetworkMessageSessionBootWrite = 0x823F0010,
        kNetworkMessageSessionBootRead = 0x823F0050, kNetworkMessageHandoffRead = 0x823F00E0, kNetworkMessageHandoffWrite = 0x823F0188,
        kNetworkMessageHostReestablishWrite = 0x823F01D8, kNetworkMessageHostReestablishRead = 0x823F0240,
        kNetworkMessageHostDeclineWrite = 0x823F0300, kNetworkMessageHostDeclineRead = 0x823F0370,
        kNetworkMessageSessionIdRead = 0x823F0440, kNetworkMessageElectionWrite = 0x823F04B8, kNetworkMessageElectionRead = 0x823F0548,
        kNetworkMessageElectionRefuseWrite = 0x823F0658, kNetworkMessageElectionRefuseRead = 0x823F06B8,
        kNetworkMessageTimeSynchronizeWrite = 0x823F0798, kNetworkMessageTimeSynchronizeRead = 0x823F0828,
        kNetworkMessageTimeSynchronizeBegin = 0x823F0948, kStubEmpty = 0x825BEC98;
    // Number, name, settings, smallest and biggest size, the functions that write and read it, .. compare it, .. free it
    constexpr MessageKind kKinds[] = {
        // A console asks to be let in, gets to know another member, changes its mind; or it is refused
        {8, kTextJoinRequest, 0, 2192, 2192, kNetworkMessageJoinRequestWrite, kNetworkMessageJoinRequestRead},
        {9, kTextPeerConnect, 0, 24, 24, kNetworkMessagePeerConnectWrite, kNetworkMessagePeerConnectRead},
        {10, kTextJoinAbort, 0, 16, 16, kNetworkMessageJoinAbortWrite, kNetworkMessageJoinAbortRead},
        {11, kTextJoinRefuse, 0, 12, 12, kNetworkMessageJoinRefuseWrite, kNetworkMessageJoinRefuseRead},
        // Somebody leaves, and the leader says that it has heard that; the session is closed; somebody is sent away
        {12, kTextLeaveSession, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageLeaveSessionRead},
        {13, kTextLeaveAcknowledge, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageLeaveSessionRead},
        {14, kTextSessionDisband, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageSessionIdRead},
        {15, kTextSessionBoot, 0, 12, 12, kNetworkMessageSessionBootWrite, kNetworkMessageSessionBootRead},
        // Another console becomes the leader
        {16, kTextHostHandoff, 0, 46, 46, kNetworkMessageHandoffWrite, kNetworkMessageHandoffRead},
        {17, kTextPeerHandoff, 0, 46, 46, kNetworkMessageHandoffWrite, kNetworkMessageHandoffRead},
        {18, kTextHostTransition, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageSessionIdRead},
        // The leader has gone, and a new one has to be found
        {19, kTextHostReestablish, 0, 72, 72, kNetworkMessageHostReestablishWrite, kNetworkMessageHostReestablishRead},
        {20, kTextHostDecline, 0, 48, 48, kNetworkMessageHostDeclineWrite, kNetworkMessageHostDeclineRead},
        {21, kTextPeerReestablish, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageSessionIdRead},
        {22, kTextPeerEstablish, 0, 8, 8, kNetworkMessageSessionIdWrite, kNetworkMessageSessionIdRead},
        {23, kTextElection, 0, 692, 692, kNetworkMessageElectionWrite, kNetworkMessageElectionRead},
        {24, kTextElectionRefuse, 0, 52, 52, kNetworkMessageElectionRefuseWrite, kNetworkMessageElectionRefuseRead},
        // The clock that all consoles share
        {25, kTextTimeSynchronize, 0, 28, 28, kNetworkMessageTimeSynchronizeWrite, kNetworkMessageTimeSynchronizeRead,
            kNetworkMessageTimeSynchronizeBegin, kStubEmpty},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkMessageTypes);
    for (const MessageKind& kind : kKinds)
        WriteMessageKind(kinds, kind);
    // (Only left over)
    return kNetworkMessageTimeSynchronizeRead;
})

// Packs what a console tells about itself: its name, its connection, which maps it has, and how fast it is.
//   In:  r3 writer
//        r5 message: 240 bytes
H3_REPLACE_INT(823F1F08, network_message_peer_properties_write, {
    const uint32_t message = ctx.r5.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteMemory = [&](uint32_t from, uint32_t bits) { Call(ctx, base, bitstream_write_memory, stream, from, bits); };
    const auto WriteYesNo = [&](uint32_t value) { Call(ctx, base, bitstream_write_bool, stream, value); };
    // A text of wide letters, up to and with the zero at its end. The stream also counts (+48) how many bits texts may take: all of their
    // letters, or a single one for an empty text
    const auto WriteText = [&](uint32_t text, uint32_t most) {
        Store32(stream + 48, (Load16(text) != 0 ? most : 1) * 16 + Load32(stream + 48));
        for (uint32_t index = 0; index < most; ++index)
        {
            const uint32_t letter = Load16(text + index * 2);
            Write(letter, 16);
            if (letter == 0)
                break;
        }
    };

    // Its number and its address in the network
    WriteMemory(message, 64);
    WriteMemory(message + 8, 288);
    // Its name, and the name of the session that it would open
    WriteText(message + 48, 16);
    WriteText(message + 80, 32);
    // Which maps it has, and numbers about its connection
    WriteYesNo(Load8(message + 176));
    Write(Load32(message + 168), 16);
    Write(Load32(message + 172), 6);
    Write(Load32(message + 148), 32);
    Write(Load32(message + 152), 3);
    Write(Load32(message + 156), 7);
    Write(Load32(message + 144), 32);
    WriteMemory(message + 160, 64);
    WriteMemory(message + 180, 32);
    WriteMemory(message + 184, 32);
    WriteYesNo(Load8(message + 188));
    // Smaller numbers
    Write(Load32(message + 196), 7);
    Write(Load32(message + 200), 7);
    Write(Load32(message + 204), 7);
    Write(Load32(message + 192), 2);
    Write(Load16(message + 208), 16);
    Write(Load16(message + 210), 16);
    Write(Load32(message + 212), 11);
    Write(Load32(message + 216), 11);
    Write(Load32(message + 220), 11);
    Write(Load32(message + 224), 4);
    Write(Load32(message + 228), 8);
    Write(Load32(message + 232), 8);
    Write(Load32(message + 236), 17);
    return stream;
})

// Puts the messages about the members of a session on the list of all kinds of messages: who is in it, new players, and players that
// must go.
//   In:  r3 first: only kept
H3_REPLACE_INT(823F2C70, network_message_types_register_session_membership, {
    constexpr uint32_t kTextMembershipUpdate = 0x82045E0C, kTextPeerProperties = 0x82045E40, kTextDelegateLeadership = 0x82045E50,
        kTextBootMachine = 0x82045E64, kTextPlayerAdd = 0x82045E74, kTextPlayerRefuse = 0x82045E80, kTextPlayerRemove = 0x82045E90,
        kTextPlayerProperties = 0x82045EA0, kNetworkMessageMembershipUpdateWrite = 0x823F0EA8,
        kNetworkMessageMembershipUpdateRead = 0x823F14D8, kNetworkMessagePeerPropertiesWrite = 0x823F1F08,
        kNetworkMessagePeerPropertiesRead = 0x823F21A8, kNetworkMessageDelegateLeadershipWrite = 0x823F2538,
        kNetworkMessageDelegateLeadershipRead = 0x823F2578, kNetworkMessageBootMachineWrite = 0x823F2608,
        kNetworkMessageBootMachineRead = 0x823F2658, kNetworkMessagePlayerAddWrite = 0x823F2700, kNetworkMessagePlayerAddRead = 0x823F2780,
        kNetworkMessagePlayerRefuseWrite = 0x823F28C8, kNetworkMessagePlayerRefuseRead = 0x823F2920,
        kNetworkMessagePlayerRemoveWrite = 0x823F29D8, kNetworkMessagePlayerRemoveRead = 0x823F2A18,
        kNetworkMessagePlayerPropertiesWrite = 0x823F2AC8, kNetworkMessagePlayerPropertiesRead = 0x823F2B38;
    // Number, name, settings, smallest and biggest size, the functions that write and read it, .. compare it, .. free it
    constexpr MessageKind kKinds[] = {
        // Who is in the session, and facts about a console
        {26, kTextMembershipUpdate, 0, 10184, 10184, kNetworkMessageMembershipUpdateWrite, kNetworkMessageMembershipUpdateRead},
        {27, kTextPeerProperties, 0, 240, 240, kNetworkMessagePeerPropertiesWrite, kNetworkMessagePeerPropertiesRead},
        // Another one is to lead the group; a console is thrown out
        {28, kTextDelegateLeadership, 0, 44, 44, kNetworkMessageDelegateLeadershipWrite, kNetworkMessageDelegateLeadershipRead},
        {29, kTextBootMachine, 0, 48, 48, kNetworkMessageBootMachineWrite, kNetworkMessageBootMachineRead},
        // One more player, a player who may not come in, one who goes, and facts about a player
        {30, kTextPlayerAdd, 0, 240, 240, kNetworkMessagePlayerAddWrite, kNetworkMessagePlayerAddRead},
        {31, kTextPlayerRefuse, 0, 24, 24, kNetworkMessagePlayerRefuseWrite, kNetworkMessagePlayerRefuseRead},
        {32, kTextPlayerRemove, 0, 12, 12, kNetworkMessagePlayerRemoveWrite, kNetworkMessagePlayerRemoveRead},
        {33, kTextPlayerProperties, 0, 232, 232, kNetworkMessagePlayerPropertiesWrite, kNetworkMessagePlayerPropertiesRead},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkMessageTypes);
    for (const MessageKind& kind : kKinds)
        WriteMessageKind(kinds, kind);
    // (Only left over)
    return kNetworkMessagePlayerRefuseWrite;
})

// Unpacks a piece of the saved state of a match.
//   In:  r3 reader: the packet
//        r4 messageSize: how many bytes the message has
//        r5 message: goes here: {which kind of piece (byte), +4 its place, +8 how many bytes, +12 the check sum, +16 the bytes}
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(823F3C08, network_message_synchronous_gamestate_read, {
    const uint32_t reader = ctx.r3.u32, messageSize = ctx.r4.u32, message = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kLastPiece = 2, kHeadBytes = 16;
    constexpr int32_t kMostBytes = 65536;
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, reader, bits); };
    // Has something gone wrong, or was more read than there is?
    Store8(message, Read(8));
    Store32(message + 4, Read(32));
    Store32(message + 8, Read(13));
    // The last one comes with a checksum
    if (Load8(message) == kLastPiece)
        Store32(message + 12, Read(32));
    // Can the size be right? It must be just as much as the message has behind its first 16 bytes
    const int32_t size = int32_t(Load32(message + 8));
    if (IsBroken(reader) || size < 0 || size > kMostBytes || messageSize != uint32_t(size) + kHeadBytes)
        return 0;
    if (size == 0)
        return 1;
    Call(ctx, base, bitstream_read_raw, reader, message + kHeadBytes, uint32_t(size) << 3);
    return IsBroken(reader) ? 0 : 1;
})

// Puts the messages of a match that all consoles play in step on the list of all kinds of messages: what the players do, and the saved
// state.
//   In:  r3 first: only kept
H3_REPLACE_INT(823F3D70, network_message_types_register_simulation_synchronous, {
    constexpr uint32_t kTextSynchronousUpdate = 0x82045F04, kTextSynchronousPlaybackControl = 0x82045F18,
        kTextSynchronousActions = 0x82045F38, kTextSynchronousAcknowledge = 0x82045F4C, kTextSynchronousGamestate = 0x82045F64,
        kTextSynchronousClientReady = 0x82045F7C, kNetworkMessageSynchronousUpdateWrite = 0x823F33D0,
        kNetworkMessageSynchronousUpdateRead = 0x823F3448, kNetworkMessageSynchronousUpdateCopy = 0x823F35D8,
        kNetworkMessageSynchronousUpdateDispose = 0x823F3688, kNetworkMessageSynchronousPlaybackControlWrite = 0x823F36E0,
        kNetworkMessageSynchronousPlaybackControlRead = 0x823F3750, kNetworkMessageSynchronousActionsWrite = 0x823F3840,
        kNetworkMessageSynchronousActionsRead = 0x823F38D0, kNetworkMessageSynchronousActionsEqual = 0x823F3A30,
        kNetworkMessageSynchronousAcknowledgeWrite = 0x823F3AD0, kNetworkMessageSynchronousAcknowledgeRead = 0x823F3AE0,
        kNetworkMessageSynchronousGamestateWrite = 0x823F3B80, kNetworkMessageSynchronousGamestateRead = 0x823F3C08,
        kStubEmpty = 0x825BEC98;
    // Number, name, settings, smallest and biggest size, the functions that write and read it, .. compare it, .. free it
    constexpr MessageKind kKinds[] = {
        // What all players do in the next step (the leader sends it to everybody), and the control of a film that is watched together
        {38, kTextSynchronousUpdate, 0, 5300, 5300, kNetworkMessageSynchronousUpdateWrite, kNetworkMessageSynchronousUpdateRead,
            kNetworkMessageSynchronousUpdateCopy, kNetworkMessageSynchronousUpdateDispose},
        {39, kTextSynchronousPlaybackControl, 0, 12, 12, kNetworkMessageSynchronousPlaybackControlWrite,
            kNetworkMessageSynchronousPlaybackControlRead},
        // What the players of one console do, and how far it has come
        {40, kTextSynchronousActions, 0, 480, 480, kNetworkMessageSynchronousActionsWrite, kNetworkMessageSynchronousActionsRead,
            kNetworkMessageSynchronousActionsEqual, kStubEmpty},
        {41, kTextSynchronousAcknowledge, 0, 4, 4, kNetworkMessageSynchronousAcknowledgeWrite, kNetworkMessageSynchronousAcknowledgeRead},
        // The saved state of a match that already runs, in pieces of up to 64 KB; and that a console is ready
        {42, kTextSynchronousGamestate, 1, 16, 65536, kNetworkMessageSynchronousGamestateWrite, kNetworkMessageSynchronousGamestateRead},
        {44, kTextSynchronousClientReady, 2, 0, 0, 0, 0},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkMessageTypes);
    for (const MessageKind& kind : kKinds)
        WriteMessageKind(kinds, kind);
    // (Only left over)
    return 0x10000;
})

// Does what a message that came over a connection says: finds the session or the match that it belongs to, and calls what is there for its
// kind. The kinds are the ones of the lists above (network_message_types_register_..).
//   In:  r3 handler: +20 the sessions of this console
//        r4 channel: the connection: +2572 its state (5: it stands), +2600 the address of the other console
//        r5 kindOfMessage: 0 to 45
//        r6 messageSize: in bytes
//   Out: r3 = what the last function has answered (nobody needs it)
H3_REPLACE_INT(823F45C0, network_message_handle, {
    // The message itself stands at kMessage
    constexpr uint32_t kWord1 = kMessage + 4, kWord2 = kMessage + 8, kWord3 = kMessage + 12, kWord4 = kMessage + 16,
        kActionsLastWord = 0x831AB214, kUpdateSecondPart = 0x831AC4E0;
    const uint32_t messageSize = ctx.r6.u32, kindOfMessage = ctx.r5.u32, channel = ctx.r4.u32, handler = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);

    // Most messages only count over a connection that stands
    const bool isConnected = Load32(channel + 2572) == 5;
    // The address of the console that has sent it
    const auto Sender = [&] {
        Copy(frame.Address(0), channel + 2600, 20);
        return frame.Address(0);
    };
    // The session that is meant (a message about a session begins with the session's number), or 0
    const auto Session = [&] { return Call(ctx, base, sessions_find_by_id, Load32(handler + 20), kMessage); };
    // For the host of a session: calls the function if this console is the host of the session
    const auto ToHost = [&](PPCFunc* function) {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isHost = Call(ctx, base, session_is_host, session);
        return True(isHost) ? Call(ctx, base, function, session, channel, kMessage) : isHost;
    };
    // What this console knows about the other one in the running match, or 0. +4 says what the two are to each other:
    // 1 the other one is the host and all consoles play in step, 2 this one is the host in such a match, 3 the other one is the host and
    // sends what has changed, 4 this one is the host in such a match
    const auto View = [&] { return Call(ctx, base, simulation_find_view_for_channel, channel); };

    // The other side agrees to the connection
    if (kindOfMessage == 6)
        return Call(ctx, base, channel_handle_connect_establish, channel, kMessage);
    // The console is ready to play: it needs no more pieces of the saved state
    if (kindOfMessage == 44)
    {
        const uint32_t view = View();
        if (view != 0 && Load32(view + 4) == 2 && Load32(view + 156) != kNone)
            return Call(ctx, base, simulation_view_end_sending_state, view);
        return view;
    }
    if (!isConnected)
        return handler;

    switch (kindOfMessage)
    {
    // ---- Messages about a session
    case 12:  // leave-session: the other console goes
        return Call(ctx, base, session_handle_leave, handler, Sender(), kMessage);
    case 14:  // session-disband: the session is over
    {
        const uint32_t sender = Sender(), session = Session();
        return session != 0 ? Call(ctx, base, session_message_is_over, session, sender) : session;
    }
    case 15:  // session-boot: this console is thrown out
    {
        const uint32_t sender = Sender(), session = Session();
        return session != 0 ? Call(ctx, base, session_message_thrown_out, session, sender, kMessage) : session;
    }
    case 16:  // host-handoff: the host has chosen another one
    {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isFromHost = Call(ctx, base, session_connection_is_to_host, session, channel);
        return True(isFromHost) ? Call(ctx, base, session_message_new_leader_chosen, session, kMessage) : isFromHost;
    }
    case 17:  // peer-handoff: a console has accepted this one as the new host
    {
        const uint32_t session = Session();
        // Not in the session yet, or not any more
        if (session == 0 || Load32(session + 424440) < 4 || Load32(session + 424440) >= 10)
            return session;
        const uint32_t isHost = Call(ctx, base, session_is_host, session);
        return True(isHost) ? Call(ctx, base, session_message_leader_accepted, session, channel, kMessage) : isHost;
    }
    case 18:  // host-transition: the host gives the session to this console, if this one leads the group (+19088 and +19092 are the same)
    {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isFromHost = Call(ctx, base, session_connection_is_to_host, session, channel);
        if (True(isFromHost) && Load32(session + 19088) == Load32(session + 19092) && Load32(session + 424440) != 5)
            return Call(ctx, base, session_begin_new_lead, session, 0u, 0u);
        return isFromHost;
    }
    case 19:  // host-reestablish: a new host reports
    {
        const uint32_t sender = Sender(), session = Session();
        return session != 0 ? Call(ctx, base, session_message_new_leader, session, sender, kMessage) : session;
    }
    case 20:  // host-decline: the other console isn't the host (any more)
    {
        const uint32_t session = Session();
        return session != 0 ? Call(ctx, base, session_message_connection_refused, session, channel) : session;
    }
    case 21:  // peer-reestablish: a member is there again
        return ToHost(session_message_member_is_there);
    case 22:  // peer-establish: a member has seen that this console is the host
    {
        const uint32_t session = Session();
        const uint32_t isTaken = session != 0 ? Call(ctx, base, session_message_new_leader_refused, session, channel) : session;
        if (True(isTaken))
            return isTaken;
        // Nobody could use it. Answer that this console isn't the host: message 20, 48 bytes, with the number of the session
        const uint32_t answer = frame.Address(32);
        for (uint32_t at = 0; at < 48; at += 8)
            Store64(answer + at, 0);
        Store64(answer, Load64(kMessage));
        return Call(ctx, base, kept_messages_add, channel + 2420, 20u, 48u, answer);
    }
    case 23:  // election: the other console wants to become the host
        return Call(ctx, base, network_message_handle_election, handler, Sender(), kMessage);
    case 24:  // election-refuse: this console may not become the host
    {
        const uint32_t sender = Sender(), session = Session();
        return session != 0 && Load32(session + 424440) == 10 ? Call(ctx, base, session_message_election_refused, session, sender)
            : session;
    }

    // ---- Messages about the members of a session
    case 26:  // membership-update: who is in the session, from the host
    {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isFromHost = Call(ctx, base, session_connection_is_to_host, session, channel);
        return True(isFromHost) ? Call(ctx, base, session_members_apply_update, session + 32, kMessage) : isFromHost;
    }
    case 27:  // peer-properties: facts about the other console
        return ToHost(session_message_console_facts);
    case 28:  // delegate-leadership: another member is to lead the group
        return ToHost(session_message_pass_group_lead);
    case 29:  // boot-machine: a console is to be thrown out
        return ToHost(session_message_throw_out);
    case 30:  // player-add
        return ToHost(session_message_player_add);
    case 31:  // player-refuse: the host doesn't take a player of this console
    {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isFromHost = Call(ctx, base, session_connection_is_to_host, session, channel);
        return True(isFromHost) ? Call(ctx, base, session_message_player_refused, session, channel, kMessage) : isFromHost;
    }
    case 32:  // player-remove
        return ToHost(session_message_remove_player);
    case 33:  // player-properties: facts about a player
        return ToHost(session_message_player_facts);

    // ---- Values that all members share
    case 34:  // parameters-update: new values, from the host
    {
        const uint32_t session = Session();
        if (session == 0)
            return session;
        const uint32_t isFromHost = Call(ctx, base, session_connection_is_to_host, session, channel);
        if (!True(isFromHost))
            return isFromHost;
        const uint32_t isHost = Call(ctx, base, session_is_host, session);
        if (True(isHost))
            return isHost;
        // Only in a session (states 4 to 9), or while this console is joining it (2)
        const uint32_t state = Load32(session + 424440);
        if ((state < 4 || state >= 10) && state != 2)
            return isHost;
        const uint32_t isLeaving = Call(ctx, base, session_is_leaving, session);
        if (True(isLeaving))
            return isLeaving;
        const uint32_t isTaken = Call(ctx, base, session_parameters_take_update, session + 0x4F08, kMessage);
        // They can't be taken: without them this console can't stay, so the host counts as lost
        return True(isTaken) ? isTaken : Call(ctx, base, session_host_is_lost, session);
    }
    case 35:  // parameters-request: a member wishes to have other values
        return Call(ctx, base, session_handle_shared_value_wishes, handler, channel, kMessage);

    // ---- Messages about the running match
    case 36:  // view-establishment: how far the other console is with joining. The byte at +8 says whether +12 and +16 hold anything
    {
        const uint32_t view = View();
        if (view == 0)
            return view;
        const bool hasMore = Load8(kWord2) != 0;
        return Call(ctx, base, simulation_view_receive_state, view, Load32(kMessage), Load32(kWord1), hasMore ? Load32(kWord3) : kNone,
            hasMore ? kWord4 : 0);
    }
    case 37:  // player-acknowledge
    {
        const uint32_t view = View();
        if (view != 0 && (ShiftBit(Load32(view + 4)) & (ShiftBit(2) | ShiftBit(4))) != 0)
            return Call(ctx, base, view_take_player_acknowledge, view, Load32(kMessage), Load32(kWord1), kWord2);
        return view;
    }
    case 38:  // synchronous-update: what all players do in the next step
    {
        const uint32_t view = View();
        if (view != 0 && Load32(view + 4) == 1)
        {
            const uint32_t match = Load32(view + 16);
            const uint32_t isTaken = Load32(match + 24) == 4 ? Call(ctx, base, simulation_receive_update, match, kMessage,
                kUpdateSecondPart) : 0;
            if (True(isTaken))
                return isTaken;
        }
        // Nobody could use it: the memory that belongs to the message must be given back
        return Call(ctx, base, record_end_both, kMessage);
    }
    case 39:  // synchronous-playback-control: control of a film that is watched together
    {
        const uint32_t view = View();
        if (view == 0 || Load32(view + 4) != 1)
            return view;
        const uint32_t match = Load32(view + 16), kindOfMatch = Load32(match + 8);
        // (Of the kinds 2, 5 and 6 and 4, 6 and 8 only 6 is left)
        if (kindOfMatch == 6)
            return Call(ctx, base, simulation_step_receive, match, Load32(kMessage), Load32(kWord1), Load32(kWord2));
        return match;
    }
    case 40:  // synchronous-actions: what the players of the other console do
    {
        const uint32_t view = View();
        if (view != 0 && Load32(view + 4) == 2)
            return Call(ctx, base, simulation_view_receive_player_actions, view, Load32(kMessage), Load32(kWord1), Load32(kWord2), kWord3,
                Load32(kActionsLastWord));
        return view;
    }
    case 41:  // synchronous-acknowledge: the other console has got the steps up to this one
    {
        const uint32_t view = View();
        if (view != 0 && Load32(view + 4) == 2 && Load32(Load32(view + 16) + 24) == 4)
            Store32(view + 136, Load32(kMessage));
        return view;
    }
    case 42:  // synchronous-gamestate: a piece of the saved state. The message has a head of 16 bytes, +8 says how long the piece is
    {
        const uint32_t view = View();
        if (messageSize - 16 == Load32(kWord2) && view != 0 && Load32(view + 4) == 1)
            return Call(ctx, base, simulation_view_receive_state_piece, view, kMessage, kWord4);
        return view;
    }
    case 43:  // game-results: what has changed in the numbers of the match
    {
        const uint32_t view = View();
        if (view == 0 || Load32(view + 4) != 3 || Load32(kMessage) != Load32(view + 52))
            return view;
        const uint32_t match = Load32(view + 12), number = Load32(kWord1);
        if (Load8(match + 21734) == 0)
            return view;
        // One of the messages is missing (0 begins from anew): note that
        if (number != 0 && number != Load32(match + 21736))
        {
            Store8(match + 21732, 1);
            return view;
        }
        const uint32_t statistics = match + 0x54F0;
        Call(ctx, base, match_statistics_apply_changes, statistics, kWord2);
        const uint32_t fromHost = Call(ctx, base, match_statistics_take_from_host, statistics);
        Store32(match + 21736, number + 1);
        return fromHost;
    }
    // Messages that are handled elsewhere (without a connection), or not at all
    default:
        return handler;
    }
})

// Another console wants to leave the session: takes it out, and tells it so.
//   In:  r3 handler
//        r4 address
//        r5 message
// (name unconfirmed)
H3_REPLACE_INT(823F5440, network_message_handle_leave_request, {
    const uint32_t handler = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t byId = Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message);
    if (byId == 0)
        return byId;
    const uint32_t sessionState = Load32(byId + 424440);
    // Only the one who leads the session may do that
    if (sessionState < 4 || sessionState >= 10)
        return byId;
    const uint32_t isHost = Call(ctx, base, session_is_host, byId);
    if (!True(isHost))
        return isHost;
    const uint32_t isRemoved = Call(ctx, base, session_forget_group, byId, 0u, h3::native::Whole{Load64(message + 8)});
    const uint32_t messageGate = Load32(handler + 12);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(8), 0);
    Store64(frame.Address(0), Load64(message));
    Store32(frame.Address(8), (uint32_t(uint8_t(isRemoved)) == 0 ? 1u : 0u) + 14);
    // The answer
    return Call(ctx, base, view_add_message, messageGate, address, 11u, 12u, frame.Address(0));
})

// Another console wants to become the host: accepts it, or tells it why not.
//   In:  r3 handler
//        r4 address
//        r5 message
// (name unconfirmed)
H3_REPLACE_INT(823F5680, network_message_handle_election, {
    const uint32_t handler = ctx.r3.u32, address = ctx.r4.u32, message = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kUnknownSession = 1, kRefuse = 24, kRefuseBytes = 52, kAddressBytes = 36;
    const uint32_t hasAddress = frame.Address(0), why = frame.Address(4), rightAddress = frame.Address(16), answer = frame.Address(64);
    // Which session is meant? The message begins with its number
    const uint32_t session = Call(ctx, base, sessions_find_by_id, Load32(handler + 20), message);
    Store32(why, 0);
    Store8(hasAddress, 0);
    // What does the session say?
    if (session != 0)
    {
        const uint32_t isAccepted = Call(ctx, base, session_take_election, session, address, message, why, hasAddress, rightAddress);
        if (True(isAccepted))
            return isAccepted;
    }
    else
        Store32(why, kUnknownSession);
    // Refused: with the address of the right one. {the number of the session, +8 why, +12 (byte) is there an address, +13 the address}
    SetToZero(answer, kRefuseBytes);
    Store32(answer + 8, Load32(why));
    Store8(answer + 12, Load8(hasAddress));
    Store64(answer, Load64(message));
    if (Load8(hasAddress) != 0)
        Call(ctx, base, memory_copy, answer + 13, rightAddress, kAddressBytes);
    return Call(ctx, base, view_add_message, Load32(handler + 12), address, kRefuse, kRefuseBytes, answer);
})

// Makes the list of all values that the members of a session share: each has a name, a size, and what writes and reads the value and a
// wish for it.
//   In:  r3 first: only kept
H3_REPLACE_INT(823F5958, session_parameter_types_register, {
    constexpr uint32_t kTextGameInstance = 0x8203BDC8, kTextRandomSeed = 0x8203BDD8, kTextLanguage = 0x8203BDE4,
        kTextDeterminismVersion = 0x8203BDF0, kTextCampaignDifficulty = 0x8203BE04, kTextCampaignInsertionPoint = 0x8203BE18,
        kTextCampaignMetagameScoring = 0x8203BE34, kTextCampaignActivePrimarySkulls = 0x8203BE50,
        kTextCampaignActiveSecondarySkulls = 0x8203BE70, kTextMap = 0x8203CF6C, kTextSessionMode = 0x820456A8,
        kTextPrivacyMode = 0x820456B8, kTextHostFrameQuality = 0x82045C34, kTextSessionSize = 0x82045FA8, kTextUiGameMode = 0x82045FB8,
        kTextInitialParticipants = 0x82045FC8, kTextSimulationProtocol = 0x82045FE0, kTextUiState = 0x82045FF4, kTextEndGame = 0x82046000,
        kTextStartMode = 0x8204600C, kTextGameVariant = 0x82046018, kTextMapVariant = 0x82046028, kTextSavedFilm = 0x82046034,
        kTextSavedFilmGameOptions = 0x82046040, kTextGameStartStatus = 0x82046058, kTextCountdownTimer = 0x8204606C,
        kTextVoiceRepeater = 0x8204607C, kTextRequestedRemoteJoinData = 0x8204608C, kTextRemoteJoinData = 0x820460A8,
        kTextMatchmakingArbitrationNonce = 0x820460BC, kTextMatchmakingHopperList = 0x820460DC, kTextMatchmakingGameList = 0x820460F4,
        kTextMatchmakingRequestedHopper = 0x8204610C, kTextMatchmakingHopper = 0x8204612C, kTextMatchmakingAbort = 0x82046140,
        kTextMatchmakingSearchPreference = 0x82046154, kTextMatchmakingProgress = 0x82046174,
        kTextMatchmakingProgressSearchCriteria = 0x8204618C, kTextMatchmakingAssemblyPeerEvictMask = 0x820461B4,
        kTextMatchmakingRematchData = 0x820461DC, kTextMatchmakingStatistics = 0x820461F8, kTextMatchmakingTip = 0x82046210,
        kTextMatchmakingSuppressProgress = 0x82046220, kTextSynchronousOutOfSync = 0x82046240, kTextMatchmakingMessaging = 0x82046258,
        kTextRequestCampaignQuit = 0x82046270, kTextLeaderProperties = 0x82046288, kSessionValueRemoteJoinDataWrite = 0x823ED1E8,
        kSessionValueRulesOfNetworkRead = 0x823ED2A0, kSessionValueSessionSizeWrite = 0x823ED5A0,
        kSessionValueSessionSizeRead = 0x823ED5E0, kSessionValueSessionModeWrite = 0x823ED810, kSessionValueSessionModeRead = 0x823ED860,
        kSessionValueHostFrameQualityRead = 0x823ED950, kSessionValueStatisticsChoiceWrite = 0x82411280,
        kSessionValueStatisticsChoiceRead = 0x824112C8, kSessionValueTipWrite = 0x82411360, kSessionValueTipRead = 0x82411370,
        kSessionValueStartStatusWrite = 0x824114D0, kSessionValuePartyWishRead = 0x82411528, kSessionValueCountdownWrite = 0x82411938,
        kSessionValueCountdownRead = 0x824119A0, kSessionValueMapChoiceWrite = 0x82411AB0, kSessionValueMapChoiceRead = 0x82411BA0,
        kSessionValueFirstPlayersWrite = 0x82411D68, kSessionValueFirstPlayersRead = 0x82411E68, kSessionValueNumber32Read = 0x82412240,
        kSessionValueLanguageWrite = 0x824122C0, kSessionValueLanguageRead = 0x824122D0, kSessionValueMatchVersionWrite = 0x82412370,
        kSessionValueMatchVersionRead = 0x82412380, kSessionValueNumber2Write = 0x82412408, kSessionValueMatchProtocolRead = 0x82412418,
        kSessionValueNumber3Write = 0x824124C8, kSessionValueDifficultyRead = 0x824124D8, kSessionValueNumber32Write = 0x82412598,
        kSessionValueSmallNumberWrite = 0x824125A8, kSessionValueSmallNumberRead = 0x824125B8, kSessionValueFlagWrite = 0x82412638,
        kSessionValuePrivacyWrite = 0x82412640, kSessionValuePrivacyRead = 0x82412698, kSessionValueStartModeRead = 0x824127A8,
        kSessionValueVoiceRepeaterWrite = 0x82412858, kSessionValueVoiceRepeaterRead = 0x82412868,
        kSessionValueOutOfStepWrite = 0x82412920, kSessionValueOutOfStepRead = 0x82412958, kSessionValueCampaignQuitWrite = 0x82412A08,
        kSessionValueTwoNumbersRead = 0x82412A50, kSessionValueLeaderTextWrite = 0x82412B10, kSessionValueLeaderTextRead = 0x82412BF0,
        kSessionValueFlagRead = 0x82412C98, kSessionValueNumber3Read = 0x82412DC8, kSessionValueMatchNumberWrite = 0x82413678,
        kSessionValueMatchNumberRead = 0x82413680, kSessionValueVoteMatchesWrite = 0x824136F0, kSessionValueVoteMatchesRead = 0x824138A8,
        kSessionValuePlaylistsWrite = 0x82413AB0, kSessionValuePlaylistsRead = 0x82413D20, kSessionValueWantedPlaylistWrite = 0x82413F80,
        kSessionValueWantedPlaylistRead = 0x82413F90, kSessionValuePlaylistWrite = 0x824140E0, kSessionValuePlaylistRead = 0x82414208,
        kSessionValueSearchWishRead = 0x824144D0, kSessionValueSearchProgressWrite = 0x82414788,
        kSessionValueSearchProgressRead = 0x824148E0, kSessionValueSearchLimitsWrite = 0x82414A68,
        kSessionValueSearchLimitsRead = 0x82414B08, kSessionValueMachinesToRemoveWrite = 0x82414D50,
        kSessionValueMachinesToRemoveRead = 0x82414D60, kSessionValueRematchWrite = 0x82415078, kSessionValueRematchRead = 0x82415108,
        kSessionValueSearchMessageWrite = 0x82415298, kSessionValueSearchMessageRead = 0x824152E8, kNumberedBlockWrite = 0x82444520,
        kNumberedBlockRead = 0x82444590, kSessionValueFilmWrite = 0x824446E0, kTextMessageRead = 0x824448A8;
    // Number, name, the functions that write and read it, and its size in bytes
    constexpr SharedValueKind kKinds[] = {
        // The session itself: how many may come in, what it does now, who may join, and what the menus show
        {0, kTextSessionSize, kSessionValueSessionSizeWrite, kSessionValueSessionSizeRead, 8},
        {1, kTextSessionMode, kSessionValueSessionModeWrite, kSessionValueSessionModeRead, 12},
        {2, kTextPrivacyMode, kSessionValuePrivacyWrite, kSessionValuePrivacyRead, 16},
        {3, kTextUiGameMode, kSessionValueNumber3Write, kSessionValueNumber3Read, 4},
        {4, kTextStartMode, kSessionValueNumber2Write, kSessionValueStartModeRead, 4},
        {5, kTextUiState, kSessionValueFlagWrite, kSessionValueFlagRead, 1},
        {6, kTextEndGame, kSessionValueFlagWrite, kSessionValueFlagRead, 1},
        // The next match: its map, its players, its number, and what all consoles must begin with in the same way
        {7, kTextMap, kSessionValueMapChoiceWrite, kSessionValueMapChoiceRead, 256},
        {8, kTextInitialParticipants, kSessionValueFirstPlayersWrite, kSessionValueFirstPlayersRead, 4848},
        {9, kTextGameInstance, kSessionValueMatchNumberWrite, kSessionValueMatchNumberRead, 8},
        {10, kTextRandomSeed, kSessionValueNumber32Write, kSessionValueNumber32Read, 4},
        {11, kTextLanguage, kSessionValueLanguageWrite, kSessionValueLanguageRead, 4},
        {12, kTextDeterminismVersion, kSessionValueMatchVersionWrite, kSessionValueMatchVersionRead, 4},
        {13, kTextSimulationProtocol, kSessionValueNumber2Write, kSessionValueMatchProtocolRead, 4},
        // For the campaign
        {14, kTextCampaignDifficulty, kSessionValueNumber3Write, kSessionValueDifficultyRead, 4},
        {15, kTextCampaignActivePrimarySkulls, kSessionValueNumber32Write, kSessionValueNumber32Read, 4},
        {16, kTextCampaignActiveSecondarySkulls, kSessionValueNumber32Write, kSessionValueNumber32Read, 4},
        {17, kTextCampaignMetagameScoring, kSessionValueSmallNumberWrite, kSessionValueSmallNumberRead, 2},
        {18, kTextCampaignInsertionPoint, kSessionValueSmallNumberWrite, kSessionValueSmallNumberRead, 2},
        // The rules, the changed map, and the film
        {19, kTextGameVariant, kNumberedBlockWrite, kNumberedBlockRead, 144},
        {20, kTextMapVariant, kNumberedBlockWrite, kNumberedBlockRead, 144},
        {21, kTextSavedFilm, kSessionValueFilmWrite, kTextMessageRead, 536},
        {22, kTextSavedFilmGameOptions, kNumberedBlockWrite, kNumberedBlockRead, 144},
        // The start and the seconds before it, and who passes the voices on
        {23, kTextGameStartStatus, kSessionValueStartStatusWrite, kSessionValuePartyWishRead, 12},
        {24, kTextCountdownTimer, kSessionValueCountdownWrite, kSessionValueCountdownRead, 24},
        {25, kTextVoiceRepeater, kSessionValueVoiceRepeaterWrite, kSessionValueVoiceRepeaterRead, 4},
        // What others need to come in
        {26, kTextRequestedRemoteJoinData, kSessionValueRemoteJoinDataWrite, kSessionValueRulesOfNetworkRead, 104},
        {27, kTextRemoteJoinData, kSessionValueRemoteJoinDataWrite, kSessionValueRulesOfNetworkRead, 104},
        {28, kTextMatchmakingArbitrationNonce, kSessionValueMatchNumberWrite, kSessionValueMatchNumberRead, 8},
        // From here on the search for a match: the playlists, the matches to vote on, and the playlist that was chosen
        {29, kTextMatchmakingHopperList, kSessionValuePlaylistsWrite, kSessionValuePlaylistsRead, 1700},
        {30, kTextMatchmakingGameList, kSessionValueVoteMatchesWrite, kSessionValueVoteMatchesRead, 432},
        {31, kTextMatchmakingRequestedHopper, kSessionValueWantedPlaylistWrite, kSessionValueWantedPlaylistRead, 2},
        {32, kTextMatchmakingHopper, kSessionValuePlaylistWrite, kSessionValuePlaylistRead, 76},
        // How the search goes on
        {33, kTextMatchmakingAbort, kSessionValueFlagWrite, kSessionValueFlagRead, 1},
        {34, kTextMatchmakingSearchPreference, kSessionValueNumber2Write, kSessionValueSearchWishRead, 4},
        {35, kTextMatchmakingProgress, kSessionValueSearchProgressWrite, kSessionValueSearchProgressRead, 32},
        {36, kTextMatchmakingProgressSearchCriteria, kSessionValueSearchLimitsWrite, kSessionValueSearchLimitsRead, 36},
        // Who has to go, who wants to stay together after a match, and what the page shows meanwhile
        {37, kTextMatchmakingAssemblyPeerEvictMask, kSessionValueMachinesToRemoveWrite, kSessionValueMachinesToRemoveRead, 4},
        {38, kTextMatchmakingRematchData, kSessionValueRematchWrite, kSessionValueRematchRead, 1156},
        {39, kTextMatchmakingStatistics, kSessionValueStatisticsChoiceWrite, kSessionValueStatisticsChoiceRead, 8},
        {40, kTextMatchmakingTip, kSessionValueTipWrite, kSessionValueTipRead, 4},
        {41, kTextMatchmakingSuppressProgress, kSessionValueFlagWrite, kSessionValueFlagRead, 1},
        // A console that is out of step
        {42, kTextSynchronousOutOfSync, kSessionValueOutOfStepWrite, kSessionValueOutOfStepRead, 2},
        // Other things: a message, how well the leader keeps up, who wants to end the campaign, and what the leader's name is
        {43, kTextMatchmakingMessaging, kSessionValueSearchMessageWrite, kSessionValueSearchMessageRead, 12},
        {44, kTextHostFrameQuality, kSessionValueNumber2Write, kSessionValueHostFrameQualityRead, 4},
        {45, kTextRequestCampaignQuit, kSessionValueCampaignQuitWrite, kSessionValueTwoNumbersRead, 8},
        {46, kTextLeaderProperties, kSessionValueLeaderTextWrite, kSessionValueLeaderTextRead, 64},
    };
    // The argument is kept in the caller's part of the stack
    Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    const uint32_t kinds = Load32(kNetworkValueTypes);
    for (const SharedValueKind& kind : kKinds)
        WriteSharedValueKind(kinds, kind);
    // (Only left over)
    return kSessionValueLeaderTextRead;
})

// Tells whether one of the console's own sessions has this handle at the system.
//   In:  r3 handle
//   Out: r3 = 1 if so
H3_REPLACE_INT(823FE5B8, system_session_exists, {
    constexpr uint32_t kSessions = 8, kSessionBytes = 1592;
    const uint32_t handle = ctx.r3.u32;
    for (uint32_t i = 0; i < kSessions; ++i)
    {
        const uint32_t own = Load32(kSystemSessionDoneHandle + i * kSessionBytes);
        if (own != 0 && own != kNone && own == handle)
            return 1;
    }
    return 0;
})

// Makes a list of the players who must be taken out of the system's session: those who aren't wanted any more, or have another kind of place.
//   In:  r3 sessionNumber: which of the console's sessions
//   Out: r3 = 1 if there are any
H3_REPLACE_INT(823FF9E0, system_session_collect_leaving_players, {
    const uint32_t session = vars::kSystemSessions + ctx.r3.u32 * 1592;
    ppc::FlushModeOff flushModeOff(ctx);
    // Who is in it at the service (+1072) and shall not be in it any more (+368)? Or on the other kind of place: such a player goes, and
    // comes in again
    return CollectMissing(session, session + 1072, session + 368, true) ? 1 : 0;
})

// Makes a list of the players who must still be put into the system's session.
//   In:  r3 sessionNumber: which of the console's sessions
//   Out: r3 = 1 if there are any
H3_REPLACE_INT(823FFB08, system_session_collect_coming_players, {
    const uint32_t session = vars::kSystemSessions + ctx.r3.u32 * 1592;
    ppc::FlushModeOff flushModeOff(ctx);
    // Who shall be in it (+368) and isn't in it at the service yet (+1072)?
    return CollectMissing(session, session + 368, session + 1072, false) ? 1 : 0;
})

// Packs the rules of the match for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823F9518, shared_rules_prepare_pieces, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kRulesValue, false);
    // It doesn't fit: nothing can be sent
    if (!checksum)
    {
        const uint32_t idText = Call(ctx, base, session_get_id_text, sharedValue);
        ForgetPieces(sharedValue, kRulesValue, false);
        return idText;
    }
    // None of the 16 consoles has got a piece so far
    for (uint32_t console = 0; console < 16; ++console)
        Store32(sharedValue + kRulesValue.Pieces() + console * 4, kNone);
    return *checksum;
})

// Packs the rules of the match that a member wants to have for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823F9688, shared_rules_prepare_wish, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kRulesValue, true);
    // It doesn't fit: nothing can be sent (the answer is left over then: a place in the function's own part of the stack)
    if (!checksum)
    {
        ForgetPieces(sharedValue, kRulesValue, true);
        return frame.Address(0);
    }
    // No piece was sent so far
    Store32(sharedValue + kRulesValue.Pieces() + 64, kNone);
    return *checksum;
})

// Packs the changed map for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823FA010, shared_changed_map_prepare_pieces, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kChangedMapValue, false);
    // It doesn't fit: nothing can be sent
    if (!checksum)
    {
        const uint32_t idText = Call(ctx, base, session_get_id_text, sharedValue);
        ForgetPieces(sharedValue, kChangedMapValue, false);
        return idText;
    }
    // None of the 16 consoles has got a piece so far
    for (uint32_t console = 0; console < 16; ++console)
        Store32(sharedValue + kChangedMapValue.Pieces() + console * 4, kNone);
    return *checksum;
})

// Packs the changed map that a member wants to have for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823FA1B8, shared_changed_map_prepare_wish, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kChangedMapValue, true);
    // It doesn't fit: nothing can be sent (the answer is left over then: a place in the function's own part of the stack)
    if (!checksum)
    {
        ForgetPieces(sharedValue, kChangedMapValue, true);
        return frame.Address(0);
    }
    // No piece was sent so far
    Store32(sharedValue + kChangedMapValue.Pieces() + 64, kNone);
    return *checksum;
})

// Takes a piece of the changed map; when all of them are there, tests the checksum and unpacks it.
//   In:  r3 sharedValue
//        r4 piece: +0 its number, +4 the bytes, +132 how many pieces, +136 how many bytes, +140 the checksum
//   Out: r3 = 1 if the piece was good
H3_REPLACE_INT(823FA480, shared_changed_map_take_piece, {
    const uint32_t piece = ctx.r4.u32, sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 57744);
    const uint32_t isGood = TakePiece(ctx, base, frame, sharedValue, piece, kChangedMapValue, false);
    if (!True(isGood))
        ForgetTakenPieces(sharedValue, kChangedMapValue, false);
    return isGood;
})

// Takes a piece of the changed map that a member wants to have; when all of them are there, tests the checksum and unpacks it.
//   In:  r3 sharedValue
//        r4 piece: +0 its number, +4 the bytes, +132 how many pieces, +136 how many bytes, +140 the checksum
//   Out: r3 = 1 if the piece was good
H3_REPLACE_INT(823FA728, shared_changed_map_take_wish_piece, {
    const uint32_t piece = ctx.r4.u32, sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 57744);
    const uint32_t isGood = TakePiece(ctx, base, frame, sharedValue, piece, kChangedMapValue, true);
    if (!True(isGood))
        ForgetTakenPieces(sharedValue, kChangedMapValue, true);
    return isGood;
})

// Packs the description of the film for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823FB170, shared_film_settings_prepare_pieces, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kFilmSettingsValue, false);
    // It doesn't fit: nothing can be sent
    if (!checksum)
    {
        const uint32_t idText = Call(ctx, base, session_get_id_text, sharedValue);
        ForgetPieces(sharedValue, kFilmSettingsValue, false);
        return idText;
    }
    // None of the 16 consoles has got a piece so far
    for (uint32_t console = 0; console < 16; ++console)
        Store32(sharedValue + kFilmSettingsValue.Pieces() + console * 4, kNone);
    return *checksum;
})

// Packs the description of the film that a member wants to have for sending, in pieces of 128 bytes, with a checksum.
//   In:  r3 sharedValue: the value with all that is needed for its pieces (BigValue above)
//   Out: r3 = the checksum
H3_REPLACE_INT(823FB320, shared_film_settings_prepare_wish, {
    const uint32_t sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const std::optional<uint32_t> checksum = PackIntoPieces(ctx, base, frame, sharedValue, kFilmSettingsValue, true);
    // It doesn't fit: nothing can be sent (the answer is left over then: a place in the function's own part of the stack)
    if (!checksum)
    {
        ForgetPieces(sharedValue, kFilmSettingsValue, true);
        return frame.Address(0);
    }
    // No piece was sent so far
    Store32(sharedValue + kFilmSettingsValue.Pieces() + 64, kNone);
    return *checksum;
})

// Takes a piece of the description of the film; when all of them are there, tests the checksum and unpacks it.
//   In:  r3 sharedValue
//        r4 piece: +0 its number, +4 the bytes, +132 how many pieces, +136 how many bytes, +140 the checksum
//   Out: r3 = 1 if the piece was good
H3_REPLACE_INT(823FB5E8, shared_film_settings_take_piece, {
    const uint32_t piece = ctx.r4.u32, sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 63760);
    const uint32_t isGood = TakePiece(ctx, base, frame, sharedValue, piece, kFilmSettingsValue, false);
    if (!True(isGood))
        ForgetTakenPieces(sharedValue, kFilmSettingsValue, false);
    return isGood;
})

// Takes a piece of the description of the film that a member wants to have; when all of them are there, tests the checksum and unpacks
// it.
//   In:  r3 sharedValue
//        r4 piece: +0 its number, +4 the bytes, +132 how many pieces, +136 how many bytes, +140 the checksum
//   Out: r3 = 1 if the piece was good
H3_REPLACE_INT(823FB898, shared_film_settings_take_wish_piece, {
    const uint32_t piece = ctx.r4.u32, sharedValue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 63760);
    const uint32_t isGood = TakePiece(ctx, base, frame, sharedValue, piece, kFilmSettingsValue, true);
    if (!True(isGood))
        ForgetTakenPieces(sharedValue, kFilmSettingsValue, true);
    return isGood;
})
