// How messages travel between the consoles (cut into pieces, sent again when they get lost, put together), what is told about a thing of
// the game, and the reading and writing of shared values.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/bit_streams.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD7D0, file_delete_with_contents);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821B84F8, four_players_write_if_any);
H3_GAME_FUNCTION(821BE1E0, physics_shape_touches_anything);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D7C38, player_add_at_begin);
H3_GAME_FUNCTION(821D8130, player_add_later);
H3_GAME_FUNCTION(821D87D8, players_swap_places);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821E5768, multiplayer_level_get_first);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82220790, bitstream_write_vector);
H3_GAME_FUNCTION(822208B0, bits_write_axes);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8229C658, teleporter_connects_places);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADF70, bitstream_write_point_in_fixed_box);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823BFF68, simulation_queue_free_block);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8DA0, channel_is_open);
H3_GAME_FUNCTION(823EE228, link_send_loose_packet);
H3_GAME_FUNCTION(823EEB48, message_write);
H3_GAME_FUNCTION(823EEBB8, message_read);
H3_GAME_FUNCTION(823F45C0, network_message_handle);
H3_GAME_FUNCTION(823F7940, party_note_changed_settings);
H3_GAME_FUNCTION(824054E8, web_cache_read_directory);
H3_GAME_FUNCTION(824057C8, web_cache_delete_strange_files);
H3_GAME_FUNCTION(8240A9F0, shared_thing_find_object);
H3_GAME_FUNCTION(8240EC70, unit_ignores_motion_from_others);
H3_GAME_FUNCTION(82416048, kept_messages_take_next);
H3_GAME_FUNCTION(82416338, kept_message_make);
H3_GAME_FUNCTION(824163C0, kept_messages_put_piece);
H3_GAME_FUNCTION(82417318, packets_begin_new);
H3_GAME_FUNCTION(824175E0, packets_get_sent_entry);
H3_GAME_FUNCTION(824177B0, packets_mark_received);
H3_GAME_FUNCTION(82418E00, channel_note_time);
H3_GAME_FUNCTION(82418E60, channel_handle_packet_results);
H3_GAME_FUNCTION(82419160, channel_mark_working);
H3_GAME_FUNCTION(824191C8, channel_next_part);
H3_GAME_FUNCTION(82419B28, sort_by_worth);
H3_GAME_FUNCTION(8241BAC8, thing_set_state);
H3_GAME_FUNCTION(8241C1E8, event_read_bytes);
H3_GAME_FUNCTION(8241D428, simulation_queue_add_thing_taken_over);
H3_GAME_FUNCTION(8243C960, traffic_count_add);
H3_GAME_FUNCTION(82446A90, console_note_view);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(82446E88, change_writer_begin);
H3_GAME_FUNCTION(82446EF8, change_writer_begin_value);
H3_GAME_FUNCTION(82446F80, change_writer_end_value);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82591FE8, text_format_values_checked);
H3_GAME_FUNCTION(82622BE8, physics_capsule_construct);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kStatisticsColumns = 0x82025FDC;  // the numbers of each kind of result (12 bytes) {the service's, +4 the game's}
    constexpr uint32_t kStatisticsColumnCounts = 0x82025FE0;  // how many numbers it has
    constexpr uint32_t kStatisticsViews = 0x8273A308;  // for each kind the number that the service has for it
    constexpr uint32_t kSpeedLimit = 0x82809594;  // how many bits may be sent in a second, or 0 for no limit
    constexpr uint32_t kLockCount = 0x8294A204;  // how many threads want the lock number 50 ..
    constexpr uint32_t kLock = 0x8294A208;  // .. and the lock itself
    constexpr uint32_t kMessageTaken = 0x8319B030;  // a message that is put together from its pieces: its checksum ..
    constexpr uint32_t kTakenBody = 0x8319B034;  // .. and the message, 64 KB at most
    constexpr uint32_t kTakenEnd = 0x831AB034;  // right behind the room for it
    constexpr uint32_t kMessage = 0x831AB038;  // the message that has come
    constexpr uint32_t kMessageToSend = 0x831BB038;  // a message before it is cut into pieces: its checksum ..
    constexpr uint32_t kMessageBody = 0x831BB03C;  // .. and the message
    constexpr uint32_t kMessageEnd = 0x831CB03C;  // right behind the room for it
    constexpr uint32_t kPacket = 0x831CB040;  // the first packet of a connection: its checksum ..
    constexpr uint32_t kPacketBody = 0x831CB044;  // .. and what is in it
    constexpr uint32_t kPacketEnd = 0x831DB044;  // right behind the room for it

    // The square of the length of (x, y, z), added up in the order of the original: z, then y, then x
    double SquaredLength(double x, double y, double z)
    {
        return Single(x * x + Single(y * y + Single(z * z)));
    }

    // The time now in milliseconds. While the game plays a film or a test, the time can be fixed
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // The game's list of players of the match: {.., +36 bytes for each, .., +56 how many places, .., +68 where the first one is}
    uint32_t PlayerEntry(PPCContext& ctx, uint32_t player)
    {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (player == kNone || int32_t(player) < 0 || int32_t(player) >= int32_t(Load32(players + 56)))
            return 0;
        // The first word of an entry is 0 if nobody is there
        const uint32_t entry = Load32(players + 36) * player + Load32(players + 68);
        return Load16(entry) != 0 ? entry : 0;
    }

    // Writes a text with one byte for each letter into a stream of bits, up to and with the zero at its end. The stream also counts (+48) how
    // many bits texts may take: all of their letters, or a single one for an empty text
    void WriteText(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t text, uint32_t most)
    {
        Store32(stream + 48, (Load8(text) != 0 ? most : 1) * 8 + Load32(stream + 48));
        for (uint32_t index = 0; index < most; ++index)
        {
            const uint32_t letter = Load8(text + index);
            Call(ctx, base, bitstream_write_bits, stream, letter, 8u);
            if (letter == 0)
                break;
        }
    }
}

// Puts players on a list of 16, if they aren't on it yet.
//   In:  r3 players: 16 bytes each: flags and the number
//        r5 numbers: 8 bytes each
//        r6 areGuests: one byte each
//        r7 areInvited: one byte each
//        r8 playerCount
H3_REPLACE_INT(823FFC38, session_player_list_add, {
    const uint32_t playerCount = ctx.r8.u32, areInvited = ctx.r7.u32, areGuests = ctx.r6.u32, numbers = ctx.r5.u32, players = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t index = 0; int32_t(index) < int32_t(playerCount); ++index)
    {
        const uint32_t numberAt = numbers + index * 8;
        const uint64_t number = Load64(numberAt);
        // Nobody is meant
        if (number == 0)
            continue;
        // Is this player on the list already? On the way note the first free place
        uint32_t freePlace = kNone, place = 0;
        for (; place < 16; ++place)
        {
            const uint32_t entry = players + place * 16;
            if ((uint32_t(Load16(entry)) & 1) == 0 && freePlace == kNone)
                freePlace = place;
            else if (CompareBytes(numberAt, entry + 8, 8) == 0)
                break;
        }
        if (place != 16)
            continue;
        // No: take the free place (the original doesn't ask whether there is one). 1: taken, 2: was invited, 4: is a guest
        const uint32_t entry = players + freePlace * 16;
        const uint32_t flags = Load16(entry);
        Store64(entry + 8, number);
        Store16(entry, flags | 1);
        if (Load8(areInvited + index) != 0)
            Store16(entry, flags | 1 | 2);
        if (Load8(areGuests + index) != 0)
            Store16(entry, uint32_t(Load16(entry)) | 4);
    }
    return ctx.r3.u32;
})

// Takes players from a list of 16.
//   In:  r3 players: 16 bytes each: flags and the number
//        r5 numbers: 8 bytes each
//        r6 playerCount
H3_REPLACE_INT(823FFD38, session_player_list_remove, {
    const uint32_t players = ctx.r3.u32, numbers = ctx.r5.u32, playerCount = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlaces = 16, kPlaceBytes = 16, kIsUsed = 1;
    // A number of 0 stands for nobody
    for (uint32_t i = 0; int32_t(i) < int32_t(playerCount); ++i)
    {
        const uint32_t number = numbers + i * 8;
        if (Load64(number) == 0)
            continue;
        // Which place has the one who goes? It is free then
        for (uint32_t j = 0; j < kPlaces; ++j)
        {
            const uint32_t player = players + j * kPlaceBytes;
            if ((Load16(player) & kIsUsed) == 0 || CompareBytes(player + 8, number, 8) != 0)
                continue;
            SetToZero(player, kPlaceBytes);
            break;
        }
    }
    return ctx.r3.u32;
})

// Asks the console's service for what a player has done in earlier matches.
//   In:  r3 user: who asks
//        r4 playerId: the number (64 bits) of the player that the user asks about
//   Out: r3 = 1 if the question is on its way
// (name unconfirmed)
H3_REPLACE_INT(82402E88, registering_ask_for_history, {
    const uint32_t user = ctx.r3.u32;
    const uint64_t playerId = ctx.r4.u64;
    GuestFrame frame(ctx, base, 32);
    Store32(kHistoryState, 3);
    Store32(kHistoryUser, user);
    if (user == kNone)
        return 0;
    // The console's service must know the user, who has a key then
    const uint32_t userKey = Load32(kSystemSessionDoneHandle + user * 1592);
    if (userKey == 0 || userKey == kNone)
        return 0;
    // Who asks, and about whom
    const uint32_t request = Load32(kStatisticsRequest);
    Store32(request + 4104, userKey);
    Store64(request + 4112, playerId);
    if (!True(Call(ctx, base, shared_places_add, Load32(kStatisticsRequest))))
        return 0;
    Store32(kHistoryState, 1);
    return 1;
})

// Sets up the place on the hard drive for files that were read from the server: 128 files, 50 megabytes in all.
//   In:  r3 webCache
H3_REPLACE_INT(82404800, web_cache_initialize, {
    const uint32_t webCache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    constexpr uint32_t kFolderName = 0x82046D68, kFiles = 128, kFileBytes = 180, kLargestSize = 0x3200000;  // "cache1:\webcache"; 50 megabytes
    const uint32_t folder = frame.Address(0);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 50u);
    // No file is known
    for (uint32_t i = 0; i < kFiles; ++i)
    {
        const uint32_t file = webCache + 12 + i * kFileBytes;
        Store32(file + 8, kNone);
        Store32(file, 0);
    }
    Store32(webCache + 8, kLargestSize);
    // Is there a hard drive?
    uint32_t last = Load8(kHasStorage);
    if (last != 0)
    {
        Store8(folder, 0);
        Call(ctx, base, memory_fill, folder + 1, 0u, 271u);
        Call(ctx, base, file_reference_make, folder, uint32_t(kFolderName), 1u);
        if (!True(Call(ctx, base, file_exists, folder)))
            last = Call(ctx, base, folder_make_all, folder);
        if (True(last))
        {
            // Is the list of files good? If it isn't, begin with an empty folder
            last = Call(ctx, base, web_cache_read_directory, webCache);
            if (True(last))
                Call(ctx, base, web_cache_delete_strange_files, webCache);
            else if (True(Call(ctx, base, file_delete_with_contents, folder)))
                last = Call(ctx, base, file_create, folder);
            Store8(webCache, last);
        }
    }
    Add(base, kLockCount, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock);
    return last;
})

// Writes a text with values in it, 260 letters at most.
//   In:  r3 text: goes here
//        r4 pattern
H3_REPLACE_INT(824059C8, text_print_260, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, text_format_values_checked, text, 260u, pattern, values);
})

// Writes more at the end of a text, 41 letters at most in all.
//   In:  r3 text
//        r4 pattern
H3_REPLACE_INT(82405A18, text_append_print_41, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    constexpr uint32_t kRoom = 41;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 48);
    // Where does it end? (If all 41 letters are used already, there is no room, and the 0 below cuts the last letter off)
    uint32_t length = 0;
    while (length < kRoom && Load8(text + length) != 0)
        ++length;
    const uint32_t most = kRoom - length - 1;
    Call(ctx, base, text_format_values, text + length, most, pattern, values);
    Store8(text + length + most, 0);
    return text;
})

// Makes one list out of the answer of the console's service about earlier matches: who, which one, and the value.
//   In:  r3 history: goes here {how many, +8 an entry for each result: {who, 8 bytes, +8 which kind, +16 the value, 8 bytes}}
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82407EF0, statistics_history_get, {
    const uint32_t history = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // At first an empty list (16 entries have room)
    Call(ctx, base, memory_fill, history, 0u, 392u);
    const uint32_t request = Load32(kStatisticsRequest);
    Store32(history, 0);
    if (Load32(request + 8) <= 0)
        return 1;
    // One kind after the other
    for (uint32_t view = 0; view < Load32(request + 8); ++view)
    {
        const uint32_t viewOffset = view * 24;
        // Each kind: {who, 8 bytes, +8 the kind, +12 how many values, +16 where they are, 8 bytes each}
        const uint32_t views = Load32(request + 12);
        const uint32_t viewData = views + viewOffset;
        if (Load32(viewData + 12) <= 0)
            continue;
        for (uint32_t row = 0; row < Load32(viewData + 12); ++row)
        {
            const uint32_t valueOffset = row * 8;
            const uint32_t count = Load32(history);
            const uint32_t entryOffset = count * 24;
            const uint32_t entry = entryOffset + history;
            Store64(entry + 8, Load64(viewData));
            Store32(entry + 16, Load32(viewData + 8));
            Store64(entry + 24, Load64(Load32(viewData + 16) + valueOffset));
            Store32(history, Load32(history) + 1);
        }
    }
    return 1;
})

// Puts together the results of a match for the console's service.
//   In:  r3 request: filled in here
//        r4 systemSession: the system's session of the match
//        r5 playerId: whose results they are (64 bits)
//        r6 viewCount: how many kinds of results
//        r7 views: 776 bytes each {the kind, +4 how many numbers, +8 the numbers}
H3_REPLACE_INT(82408090, statistics_to_write_fill, {
    const uint32_t request = ctx.r3.u32, systemSession = ctx.r4.u32, viewCount = ctx.r6.u32, views = ctx.r7.u32;
    const uint64_t playerId = ctx.r5.u64;
    GuestFrame frame(ctx, base, 16);
    Store32(request + 24, viewCount);
    Store32(request + 8, systemSession);
    Store64(request + 16, playerId);
    // All of it is kept in the request, because the service reads it later (there is room for four kinds)
    const uint32_t copied = Call(ctx, base, memory_copy, request + 32, views, viewCount * 776);
    if (int32_t(Load32(request + 24)) <= 0)
        return copied;
    // Where the values of each kind are
    for (uint32_t viewNumber = 0; int32_t(viewNumber) < int32_t(Load32(request + 24)); ++viewNumber)
    {
        const uint32_t view = request + 40 + viewNumber * 776;
        const uint32_t viewListAt = request + 3144 + viewNumber * 12;
        // The service wants a list with 12 bytes for each kind: {the kind, +4 how many numbers, +8 where they are}
        Store32(viewListAt - 8, Load32(view - 8));
        const uint32_t valueCount = Load32(view - 4);
        Store32(viewListAt, view);
        Store32(viewListAt - 4, valueCount);
    }
    return copied;
})

// Asks the console's service for results of a player: which kinds, and which values of each.
//   In:  r3 requestNumber
//        r5 playerId
//        r6 viewCount
//        r7 views: 136 bytes each: the kind, how many values, and the values
// (name unconfirmed)
H3_REPLACE_INT(82408300, statistics_ask_begin, {
    const uint32_t views = ctx.r7.u32, viewCount = ctx.r6.u32, playerId = ctx.r5.u32, requestNumber = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 784);
    // The same list as the service wants it: 136 bytes for each kind: {its number at the service, how many values, their numbers}
    const uint32_t wanted = frame.Address(128);
    Call(ctx, base, memory_fill, wanted, 0u, 544u);
    const uint64_t player = Load64(playerId);
    for (uint32_t view = 0; int32_t(view) < int32_t(viewCount); ++view)
    {
        const uint32_t from = views + view * 136, to = wanted + view * 136;
        const uint32_t kind = Load32(from), valueCount = Load32(from + 4);
        Store32(to + 4, valueCount);
        Store32(to, Load32(kStatisticsViews + kind * 4));
        // For each value: look up its number at the service in the list of this kind: {the service's number, +4 the game's number}
        for (uint32_t index = 0; int32_t(index) < int32_t(valueCount); ++index)
        {
            const uint32_t columnCount = Load32(kStatisticsColumnCounts + kind * 12), columns = Load32(kStatisticsColumns + kind * 12);
            uint32_t column = 0;
            while (int32_t(column) < int32_t(columnCount) && Load32(columns + column * 8 + 4) != Load32(from + 8 + index * 4))
                ++column;
            Store16(to + 8 + index * 2, int32_t(column) < int32_t(columnCount) ? uint32_t(Load16(columns + column * 8)) : kNone);
        }
    }
    // The question itself: {.., +8 the place for the answer, +1032 its size, one player, that player's number, how many
    // kinds, and the kinds}
    const uint32_t request = Load32(kStatisticsQueries + requestNumber * 4);
    for (uint32_t at = 1040; at <= 1064; at += 8)
        Store64(request + at, 0);
    Call(ctx, base, memory_fill, request + 1076, 0u, 544u);
    Call(ctx, base, memory_fill, request + 8, 0u, 1024u);
    Store32(request + 1036, 1);
    Store64(request + 1040, player);
    Store32(request + 1072, viewCount);
    Call(ctx, base, memory_copy, request + 1076, wanted, viewCount * 136);
    Store32(request + 1032, 1024);
    // On the list of those that are sent
    return Call(ctx, base, shared_places_add, Load32(kStatisticsQueries + requestNumber * 4));
})

// Packs what another console must know to make a shared thing: its kind, and all that is told at the beginning.
//   In:  r3 sender
//        r4 thing
//        r5 changesWanted: one bit for each part
//        r6 console
//        r7 writer
//        r8 bitsAllowed
//        r9 changesWritten: goes here
//   Out: r3 = 1 if all of it had room
H3_REPLACE_INT(82409AD0, thing_sender_write_making, {
    const uint32_t sender = ctx.r3.u32, thing = ctx.r4.u32, changesWanted = ctx.r5.u32, console = ctx.r6.u32, writer = ctx.r7.u32;
    const uint32_t bitsAllowed = ctx.r8.u32, changesWritten = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t kindList = Load32(sender + 12);
    const uint32_t entryOffset = (thing & 0x3FF) * 40;
    const uint32_t entry = entryOffset + sender;
    const uint32_t kindNumber = Load32(entry + 20);
    const uint32_t kind = Load32(((kindNumber + 1) << 2) + kindList);
    Store32(changesWritten, 0);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, writer, Load32(entry + 20), 5u);
    // Each kind has functions of its own: +52 writes the description, +20 says which parts are told at once, +60 writes these
    CallMethod(ctx, base, kind, 52, Load32(entry + 40), Load32(entry + 44), console, writer, 1u);
    const uint32_t partsAtBegin = CallMethod(ctx, base, kind, 20);
    // Some kinds also tell their state at once
    if (partsAtBegin == 0)
        return 1;
    Call(ctx, base, bitstream_write_bool, writer, ((partsAtBegin & changesWanted) != 0 ? 1u : 0u));
    if ((partsAtBegin & changesWanted) == 0)
        return 1;
    const uint32_t kindFunctions = Load32(kind);
    const uint32_t newState = Load32(entry + 52);
    const uint32_t newStateSize = Load32(entry + 48);
    Store32(frame.Address(4), bitsAllowed);
    Store8(frame.Address(15), 1);
    const uint32_t isWritten = CallIndirect(ctx, base, Load32(kindFunctions + 60), kind, 1u, partsAtBegin & changesWanted,
        changesWritten, newStateSize, newState, console, writer);
    // Not all of it had room: then the thing can't be made with this packet
    if (!True(isWritten) || Load32(changesWritten) != (partsAtBegin & changesWanted))
        return 0;
    return 1;
})

// Packs what has changed on an object: dead or not, the place, the direction, the speeds, the health, and what carries it.
//   In:  r3 isNew
//        r4 changesWanted: one bit for each part
//        r5 changesWritten: one bit for each part
//        r6 console
//        r7 state: 160 bytes
//        r8 writer
//        r9 bitsAllowed
//        r10 isExact
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8240CB38, shared_object_write_changes, {
    constexpr uint32_t k10 = 0x82022850, k0_0001 = 0x8202490C, k350 = 0x820265E8, k4 = 0x8202A1A4, k30 = 0x8202AF7C, kMinus1 = 0x82032938,
        k0_03 = 0x82042914, kValues = 14, kTextDeadExists = 0x82047190, kTextPositionExists = 0x8204719C, kTextForwardAndUpExists = 0x820471AC,
        kTextScaleExists = 0x820471D4, kTextTranslationalVelocityExists = 0x820471E4, kTextAngularVelocityExists = 0x8204721C,
        kTextBodyVitalityExists = 0x82047248, kTextShieldVitalityExists = 0x82047260, kTextRegionStateExists = 0x82047278,
        kTextConstraintStateExists = 0x8204728C, kTextOwnerTeamIndexExists = 0x820472A4, kTextParentStateExists = 0x820472BC,
        kTextMultiplayerPropertiesExists = 0x820472E0, kTextMapVariantIndexExists = 0x82047300;
    const uint32_t isNew = ctx.r3.u32, changesWanted = ctx.r4.u32, changesWritten = ctx.r5.u32, console = ctx.r6.u32, state = ctx.r7.u32;
    const uint32_t writer = ctx.r8.u32, bitsAllowed = ctx.r9.u32, isExact = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t isForNetwork = Load8(ctx.r1.u32 + 87);  // the ninth argument
    GuestFrame frame(ctx, base, 128);
    // {.., +20 the values that were written, +24 those that must be taken out again, .., +36 the present one, ..}
    const uint32_t changes = frame.Address(0);
    Store32(changes, 0);
    if (!True(Call(ctx, base, change_writer_begin, changes, writer, bitsAllowed, 0u, kValues, changesWanted)))
        return 0;
    // One of the values: first a bit that says whether it is there
    const auto Value = [&](uint32_t number, uint32_t name, const auto& Write)
    {
        if (True(Call(ctx, base, change_writer_begin_value, changes, number, name)))
            Write();
        Call(ctx, base, change_writer_end_value, changes);
    };
    const auto WriteBits = [&](uint32_t number, uint32_t bits) { Call(ctx, base, bitstream_write_bits, writer, number, bits); };
    const auto WriteIf = [&](bool is) { Call(ctx, base, bitstream_write_bool, writer, is ? 1u : 0u); return is; };
    const auto WriteMark = [&](uint32_t at) { Call(ctx, base, bitstream_write_bool, writer, uint32_t(Load8(state + at))); };
    // A speed: its direction in 19 bits, and how large it is
    const auto WriteSpeed = [&](uint32_t at, uint32_t largest, uint32_t bits)
    {
        ctx.f1.f64 = Real(k0_03);
        ctx.f2.f64 = Real(largest);
        Call(ctx, base, bitstream_write_vector, writer, 0u, state + at, 0u, 0u, bits);
    };
    // A real number between two others, in only a few bits
    const auto WriteReal = [&](uint32_t at, uint32_t lowest, uint32_t highest, uint32_t bits, uint32_t isExactAtEnds)
    {
        ctx.f1.f64 = Real(state + at);
        ctx.f2.f64 = Real(lowest);
        ctx.f3.f64 = Real(highest);
        WriteBits(Call(ctx, base, real_quantize, 0u, 0u, 0u, bits, isExactAtEnds, isExactAtEnds), bits);
        Store32(writer + 48, Load32(writer + 48) + bits);
    };
    Value(0, kTextDeadExists, [&] { WriteMark(79); });
    Value(1, kTextPositionExists,
        [&] { Call(ctx, base, bitstream_write_point, writer, state, 16u, True(isNew) || True(isExact) ? 1u : 0u, 0u); });
    Value(2, kTextForwardAndUpExists, [&] { Call(ctx, base, bits_write_axes, writer, 0u, state + 12, state + 24); });
    Value(3, kTextScaleExists, [&]
    {
        // How large it is, only when it isn't of the usual size
        if (!WriteIf(std::fabs(Single(Real(state + 36) - Real(kOne))) < Real(k0_0001)))
            WriteReal(36, kZero, k10, 7, 0);
    });
    Value(4, kTextTranslationalVelocityExists, [&] { WriteSpeed(40, k350, 10); });
    Value(5, kTextAngularVelocityExists, [&] { WriteSpeed(52, k30, 8); });
    Value(6, kTextBodyVitalityExists, [&]
    {
        WriteReal(64, kMinus1, kOne, 8, 1);
        WriteMark(68);
    });
    Value(7, kTextShieldVitalityExists, [&]
    {
        WriteReal(72, kZero, k4, 8, 1);
        for (uint32_t mark = 76; mark <= 78; ++mark)
            WriteMark(mark);
    });
    Value(8, kTextRegionStateExists, [&]
    {
        // The state of each of its 16 parts
        WriteBits(Load8(state + 82), 4);
        for (uint32_t region = 0; region < 16; ++region)
            WriteBits(Load8(state + 83 + region), 3);
    });
    Value(9, kTextConstraintStateExists, [&]
    {
        // Which of its joints are loose or broken: how many joints, and two bits for each
        const uint32_t joints = Load8(state + 99);
        WriteBits(joints, 5);
        if (joints == 0)
            return;
        WriteBits(Load16(state + 100), joints);
        WriteBits(Load16(state + 102), joints);
    });
    Value(10, kTextOwnerTeamIndexExists, [&] { WriteBits(SignedShort(state + 80) + 1, 5); });
    // On which mark of its carrier it sits, and where, as seen from there
    const auto WriteSeat = [&]
    {
        WriteBits(Load32(state + 112), 8);
        WriteMark(116);
        Call(ctx, base, bitstream_write_point_in_fixed_box, writer, state + 120, 0u, 16u);
        Call(ctx, base, bits_write_axes, writer, 0u, state + 144, state + 132);
    };
    Value(11, kTextParentStateExists, [&]
    {
        const bool hasMark = Load32(state + 112) != kNone;
        if (isForNetwork == 0)
        {
            // In a film: the number of the carrier in this game
            const uint32_t carrier = Load32(state + 108);
            if (!WriteIf(carrier != kNone && hasMark))
                return;
            WriteBits(carrier >> 16, 16);
            WriteBits(carrier & 0xFFFF, 11);
            WriteSeat();
            return;
        }
        // In the network: its number as a shared thing, if the other console knows it. If not, all of this is taken out again
        const uint32_t carrier = Load32(state + 104);
        if (carrier != kNone && console != 0 && !True(Call(ctx, base, console_knows_shared_thing, Load32(console), carrier)))
        {
            Store32(changes + 24, ShiftBit(Load32(changes + 36)) | Load32(changes + 24));
            return;
        }
        if (!WriteIf(carrier != kNone && hasMark))
            return;
        WriteBits(carrier & 0x3FF, 10);
        WriteBits(carrier >> 28, 4);
        WriteSeat();
    });
    Value(12, kTextMultiplayerPropertiesExists, [&] { WriteBits(Load16(state + 156), 12); });
    Value(13, kTextMapVariantIndexExists, [&] { WriteBits(Load16(state + 158), 16); });
    Store32(changesWritten, Load32(changesWritten) | Load32(changes + 20));
    return 1;
})

// Decides what to do when the host says that an object is somewhere else: nothing, or in which way it is put right.
//   In:  r3 object
//        r4 kindOfState: 0, 1 or 2: what the host has told
//        r5 position: where it should be, or 0
//   Out: r3 = 0 nothing, 1 to 3 how it must be put right
// (name unconfirmed)
H3_REPLACE_INT(8240DE30, object_get_correction, {
    constexpr uint32_t kShapeKind = 0x82014854, k0_8 = 0x82022510, k2_5 = 0x82022C0C, k0_4 = 0x82022DB8, k1_5 = 0x82026484,
        k1000 = 0x820336F0, k0_2 = 0x8203385C, k0_001 = 0x8203AA78, kThinnest = 0x8275DD10;
    const uint32_t position = ctx.r5.u32, kindOfState = ctx.r4.u32, object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t place = frame.Address(0), up = frame.Address(16), forward = frame.Address(88);
    const uint32_t data = Data(ctx, object);
    const bool isVehicle = Signed8(Load8(data + 154)) == 1;
    // 4: this console doesn't decide itself what happens in the game
    const auto IsFollowing = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const auto KindBit = [&] { return ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))); };
    constexpr uint32_t kPlayersVehiclesGiants = 0x1003, kCrates = 0x400, kWeaponsAndEquipment = 0xC;
    Call(ctx, base, object_get_origin, object, place);
    Call(ctx, base, object_get_orientation, object, forward, up);

    // How far is it from where it should be? There are two limits: a small one and a large one
    bool isBeyondSmall = false, isBeyondLarge = false;
    if (position != 0)
    {
        double small = Real(isVehicle ? k0_4 : k0_2);
        // Somebody who isn't moved by others may be further away
        if (True(Call(ctx, base, unit_ignores_motion_from_others, object)))
            small = Load8(Data(ctx, object) + 522) != 0 ? Real(k1_5) : Real(k0_8);
        double large = kindOfState == 1 ? Real(isVehicle ? kCorrectionDriving : kCorrectionFar)
            : Real(isVehicle ? kCorrectionDrivingSecond : kCorrectionFarSecond);
        // Things of the match, such as a flag
        const uint32_t thing = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        uint32_t matchThing = 0;
        if (thing != 0 && SignedShort(thing + 340) != kNone)
            matchThing = SignedShort(thing + 340) + thing;
        const double one = Real(kOne), half = Real(kHalf);
        if (IsFollowing()
            && (True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u))
                || (matchThing != 0 && ((uint32_t(Load16(matchThing)) >> 11) & 1) != 0)))
        {
            small = half;
            large = one;
        }
        // A character: would it be inside of something at the new place?
        if (!IsFollowing() && kindOfState == 2 && True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)))
        {
            // It belongs to a player: practically never too far
            small = half;
            large = Real(k1000);
        }
        else if ((KindBit() & kPlayersVehiclesGiants) != 0)
        {
            // Less than a second after a certain moment (+1012) it may be further away
            const uint32_t moment = Load32(Data(ctx, object) + 1012);
            if (moment != kNone)
            {
                const uint32_t ticks = Load32(TlsSlot(ctx, kGameTime) + 12) - moment;
                Store64(up, uint64_t(int64_t(int32_t(ticks))));  // (the original makes a number with a point out of it by way of the stack)
                if (Single(Real(TlsSlot(ctx, kGameTime) + 8) * ToReal(ticks)) < one)
                    large = Single(large * Real(k2_5));
            }
        }
        const double distance = SquaredLength(Single(Real(position) - Real(place)), Single(Real(position + 8) - Real(place + 8)),
            Single(Real(position + 4) - Real(place + 4)));
        isBeyondLarge = distance > Single(large * large);
        isBeyondSmall = distance > Single(small * small);
    }

    // 0: do nothing, 1 to 3: three ways to put it right. The third way is only for things that can be moved
    const auto ThirdWay = [&] { return (KindBit() & (kPlayersVehiclesGiants | kCrates | kWeaponsAndEquipment)) != 0 ? 3u : 1u; };
    uint32_t correction = 0;
    if (Load32(data + 16) != kNone)
        correction = 0;  // it hangs on something else, which is put right itself
    else if (kindOfState != 1)
        correction = kindOfState != 0 && isBeyondLarge ? 0 : isBeyondSmall ? 1 : ThirdWay();
    // Too far away, or it has gone through a teleporter, which the other console doesn't know yet
    else if (isBeyondLarge || (position != 0 && True(Call(ctx, base, teleporter_connects_places, place, position))))
        correction = isVehicle ? 1 : 2;

    if (!IsFollowing() && position != 0 && Load8(ObjectEntry(ctx, object) + 3) == 0 && (correction == 1 || correction == 2))
    {
        // Its shape for bumping into things
        const uint32_t dataAgain = Data(ctx, object), definition = TagData(Load32(dataAgain));
        uint32_t shape = 0;
        if (Load32(definition + 952) != 0)
            shape = Load32(definition + 956) + 32;
        else
            shape = Load32(definition + 968) + ((Load32(definition + 908) & 1) == 0 ? 64 : 32);
        // 7: a pill, a line with a thickness around it
        if (Load32(shape + 12) == 7)
        {
            // Make one that is a little thinner, put it at the new place, and see whether it touches anything
            const uint32_t pill = frame.Address(112), matrix = frame.Address(32);
            const double thinnest = Real(kThinnest), less = Single(Real(shape + 16) - Single(thinnest + Real(k0_001)));
            ctx.f1.f64 = less > thinnest ? less : thinnest;
            Call(ctx, base, physics_capsule_construct, pill, shape + 32, shape + 48);
            Call(ctx, base, object_get_world_matrix, object, matrix);
            const uint32_t body = Load32(dataAgain + 160);
            for (uint32_t at = 0; at < 12; at += 4)
                Store32(matrix + 40 + at, Load32(position + at));
            const uint32_t touchesAnything = Call(ctx, base, physics_shape_touches_anything, pill, body, matrix, 11u);
            Store32(pill, kShapeKind);
            if (True(touchesAnything))
                correction = 3;
        }
    }
    // What belongs to a player of this console is always right here
    const uint32_t ownerAt = frame.Address(16);
    if (True(Call(ctx, base, multiplayer_object_get_owner_player, object, ownerAt))
        && True(Call(ctx, base, player_belongs_to_this_console, Load32(ownerAt)))) return 0;
    return correction;
})

// Tells how important a shared thing is for a console: how near its players are, and whether they look at it or it is one of them.
//   In:  r3 thingCount
//        r4 things: their numbers
//        r6 view: what the players of the console see: +12 how many, +16 36 bytes for each
//        r7 isOwnAt: whether it is one of these players goes here, or 0
//        f1 farthest: at this distance it is worth nothing
//   Out: f1 = the worth, 0 to 1
// (name unconfirmed)
H3_REPLACE_DOUBLE(8240E770, shared_thing_get_worth_near_players, {
    const double farthest = ctx.f1.f64;
    const uint32_t isOwnAt = ctx.r7.u32, view = ctx.r6.u32, things = ctx.r4.u32, thingCount = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t toThing = frame.Address(0), place = frame.Address(16);
    const double zero = Real(kZero), one = Real(kOne);
    bool isOwn = false, isSeen = false;
    double nearest = Real(kLargest);  // the square of the distance
    double worthOfSight = zero;       // what it is worth at least if somebody looks at it
    // Each thing with each player of that console
    for (uint32_t index = 0; !isOwn && int32_t(index) < int32_t(thingCount); ++index)
    {
        for (uint32_t number = 0; int32_t(number) < int32_t(Load32(view + 12)); ++number)
        {
            // {.., +4 the thing that this player is, +8 where they are, +20 where they look, +32 the zoom: 0 none, 1, 2, or -1 they see
            // nothing}
            const uint32_t player = view + 16 + number * 36;
            const uint32_t thing = Load32(things + index * 4);
            // Nothing is more important than the player's own character
            if (Load32(player + 4) == thing)
            {
                isOwn = true;
                break;
            }
            const uint32_t object = Call(ctx, base, shared_thing_find_object, thing);
            if (object == kNone)
                continue;
            // How far away is it?
            Call(ctx, base, object_get_origin, object, place);
            const double playerX = Real(player + 8), playerY = Real(player + 12), playerZ = Real(player + 16);
            const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
            const double distance = SquaredLength(Single(playerX - x), Single(playerZ - z), Single(playerY - y));
            if (nearest > distance)
                nearest = distance;
            // Characters, vehicles and giants also count for more if the player looks at them
            const int32_t zoom = int32_t(Signed8(Load8(player + 32)));
            if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 0x1003) == 0 || zoom == -1)
                continue;
            StoreFloat(toThing, Single(x - playerX));
            StoreFloat(toThing + 4, Single(y - playerY));
            StoreFloat(toThing + 8, Single(z - playerZ));
            // (It makes the direction one unit long and gives back how long it was)
            Call(ctx, base, vector3d_normalize, toThing);
            if (ctx.f1.f64 == zero)
                continue;
            // With a zoom one sees further, but less to the sides. (Any other number than 0 and 1 leaves the worth as it was)
            double cosine = one;
            if (zoom == 0)
            {
                worthOfSight = Real(kSightWorth);
                cosine = Real(kSightCosine);
            }
            else if (zoom == 1)
            {
                worthOfSight = Real(kSightWorthZoomed);
                cosine = Real(kSightCosineZoomed);
            }
            // Is it before the player's eyes?
            const double facing = Single(Real(player + 20) * Real(toThing)
                + Single(Real(player + 28) * Real(toThing + 8) + Single(Real(player + 24) * Real(toThing + 4))));
            if (!(facing < cosine))
                isSeen = true;
        }
    }
    // The own character: the full worth. Otherwise the nearer, the more, and what is seen has a least worth
    double worth = one;
    if (!isOwn)
    {
        worth = Single(Single(farthest - Single(std::sqrt(nearest))) / farthest);
        if (!(farthest > zero) || worth < zero)
            worth = zero;
        if (isSeen && !(worth > worthOfSight))
            worth = worthOfSight;
    }
    if (isOwnAt != 0)
        Store8(isOwnAt, isOwn ? 1 : 0);
    return worth;
})

// Tells how important a place is for a console: how near its players are, and whether they look at it.
//   In:  r3 position
//        r5 view: what the players of the console see: +12 how many, +16 36 bytes for each
//        f1 farthest: at this distance it is worth nothing
//   Out: f1 = the worth, 0 to 1
// (name unconfirmed)
H3_REPLACE_DOUBLE(8240EA10, position_get_worth_near_players, {
    constexpr uint32_t k0_0001 = 0x8202490C;
    const double farthest = ctx.f1.f64;
    const uint32_t view = ctx.r5.u32, position = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    double best = zero;
    const uint32_t playerCount = Load32(view + 12);
    for (uint32_t number = 0; int32_t(number) < int32_t(playerCount); ++number)
    {
        // From the player to the place: how far, and in which direction
        const uint32_t player = view + 16 + number * 36;
        double x = Single(Real(position) - Real(player + 8));
        double y = Single(Real(position + 4) - Real(player + 12));
        double z = Single(Real(position + 8) - Real(player + 16));
        double distance = Single(std::sqrt(SquaredLength(x, z, y)));
        if (std::fabs(distance) < Real(k0_0001))
            distance = zero;
        else
        {
            const double factor = Single(one / distance);
            x = Single(factor * x);
            y = Single(factor * y);
            z = Single(factor * z);
        }
        // Very near, or right before the eyes: it counts wholly
        if (distance < Real(kPlaceNear))
            return one;
        const double facing = Single(Real(player + 20) * x + Single(Real(player + 28) * z + Single(Real(player + 24) * y)));
        if (facing > Real(kPlaceLookAtCosine))
            return one;
        // Otherwise it goes down in a line up to the farthest distance; to the side of the player and behind a shorter one is the limit
        if ((facing < Real(kPlaceLookAwayCosine) || !(distance < farthest)) && !(distance < Real(kPlaceFar)))
            continue;
        const double worth = Single(Single(farthest - distance) * Single(one / farthest));
        if (!(best > worth))
            best = worth;
    }
    return best;
})

// Packs how something begins to fly: what it is, the place, the direction and both speeds.
//   In:  r3 stream: where it is written, bit by bit
//        r4 launch: {the thing, +4 its kind (a tag), +8 ?, +12 the place, +24 the front, +36 the upper side, +48 the speed, +60 how it turns}
//        r5 isShared: whether the thing itself has a number that all consoles know
// (name unconfirmed)
H3_REPLACE_INT(8240FC68, bitstream_write_launch, {
    constexpr uint32_t k350 = 0x820265E8, k30 = 0x8202AF7C, k0_03 = 0x82042914, k900 = 0x82058978, k350Squared = 0x82058B3C;
    const uint32_t isShared = ctx.r5.u32, launch = ctx.r4.u32, stream = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    // What flies: the number of a shared thing (10 bits for its place and 4 for its version), or only of what kind it is
    if (True(isShared))
    {
        const uint32_t thing = Load32(launch);
        Write(thing & 0x3FF, 10);
        Write(thing >> 28, 4);
    }
    else
    {
        Call(ctx, base, bitstream_write_bool, stream, Load32(launch + 4) != kNone ? 1u : 0u);
        const uint32_t tag = Load32(launch + 4);
        if (tag != kNone)
        {
            Write(uint16_t(tag >> 16), 16);
            Write(uint16_t(tag), 11);
        }
    }
    Write(Load8(launch + 8), 4);
    // Where it begins, and where its front and its upper side look
    Call(ctx, base, bitstream_write_point, stream, launch + 12, 16u, 0u, 0u);
    Call(ctx, base, bits_write_axes, stream, 0u, launch + 24, launch + 36);

    // A speed: if it is more than can be packed, it is made shorter first
    const uint32_t speed = frame.Address(0);
    const auto WriteSpeed = [&](double most, double squared, uint32_t mostSquared, uint32_t bits) {
        if (squared > Real(mostSquared))
        {
            const double factor = Single(most / Single(std::sqrt(squared)));
            for (uint32_t at = 0; at < 12; at += 4)
                StoreFloat(speed + at, Single(factor * Real(speed + at)));
        }
        ctx.f1.f64 = Real(k0_03);
        ctx.f2.f64 = most;
        return Call(ctx, base, bitstream_write_vector, stream, 0u, speed, 0u, 0u, bits);
    };
    const auto X = [&] { return Real(speed); };
    const auto Y = [&] { return Real(speed + 4); };
    const auto Z = [&] { return Real(speed + 8); };
    // How fast it flies ..
    for (uint32_t at = 0; at < 12; at += 4)
        Store32(speed + at, Load32(launch + 48 + at));
    WriteSpeed(Real(k350), SquaredLength(Y(), X(), Z()), k350Squared, 10);
    // .. and how fast it turns
    for (uint32_t at = 0; at < 12; at += 4)
        Store32(speed + at, Load32(launch + 60 + at));
    return WriteSpeed(Real(k30), SquaredLength(Z(), Y(), X()), k900, 8);
})

// Notes for all players who they are, to see later what has changed.
//   In:  r3 changes: +0 one bit for each player, then 304 bytes for each
H3_REPLACE_INT(82410348, player_change_collect, {
    const uint32_t changes = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEntryBytes = 304, kHasLeft = 2;
    const uint32_t walk = frame.Address(0);
    const auto NextPlayer = [&]
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, walk + 4);
        Store32(walk, player);
        return player;
    };
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
    {
        // The lower half of a player's handle is the place in the table
        const uint32_t number = Load32(walk + 8) & 0xFFFF, entry = changes + number * kEntryBytes;
        Store32(changes, ShiftBit(number) | Load32(changes));
        CopyBytes(entry + 8, player + 8, 8);
        if ((Load32(player + 4) & kHasLeft) != 0)
        {
            // This one has left the match. Then only the time is kept
            Store8(entry + 16, 1);
            Store32(entry + 20, Load32(player + 16));
            Store32(entry + 24, 0);
            Store16(entry + 28, 0);
            Store32(entry + 36, kNone);
            Store32(entry + 32, kNone);
            continue;
        }
        Store8(entry + 16, 0);
        Store32(entry + 20, kNone);
        CopyBytes(entry + 24, player + 20, 6);
        Store32(entry + 36, Load32(player + 32));
        Store32(entry + 32, SignedShort(player + 28));
        // How the character looks, and the player's name
        Call(ctx, base, memory_copy, entry + 40, player + 352, 272u);
    }
    return 0;
})

// Lets two players change their places, if they are still the ones that are meant.
//   In:  r3 change: +0 the first player, +4 that player's number (8 bytes), +312 and +316 the same of the second one
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(824108D0, player_change_swap, {
    const uint32_t change = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstPlayer = Load32(change), secondPlayer = Load32(change + 312);
    const uint32_t first = PlayerEntry(ctx, firstPlayer), second = PlayerEntry(ctx, secondPlayer);
    // One of the two places may be empty, but not both, and whoever is there must take part in the match (bit 2)
    if (first == 0 && second == 0)
        return 0;
    if ((first != 0 && (Load32(first + 4) & 2) == 0) || (second != 0 && (Load32(second + 4) & 2) == 0))
        return 0;
    // Are they still the same ones? An empty place has the number 0
    const uint64_t firstNumber = first != 0 ? uint64_t(Load64(first + 8)) : 0, secondNumber = second != 0 ? uint64_t(Load64(second + 8)) : 0;
    if (firstNumber != Load64(change + 4) || secondNumber != Load64(change + 316))
        return 0;
    Call(ctx, base, players_swap_places, firstPlayer, secondPlayer);
    return 1;
})

// Does what the host says about a player: somebody is new in the match, or has come back.
//   In:  r3 change: +0 the player, +4 the player's number, +16 the console, +24 and +28 the controller and the user, +32 whether this one has left
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82410B68, player_change_add, {
    const uint32_t change = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t player = Load32(change), entry = PlayerEntry(ctx, player);
    const bool hasLeft = Load8(change + 32) != 0;
    const uint32_t controller = Load32(change + 24), user = Load32(change + 28);

    // Whoever is there now has a controller and a user (0 to 3), and the console belongs to the match
    uint32_t console = kNone;
    if (!hasLeft)
    {
        if (controller > 3 || user > 3)
            return 0;
        // Look for the 6 bytes of its address among the up to 16 consoles
        const uint32_t consoles = TlsSlot(ctx, tls::kPlayersGlobals), consolesHere = Load32(consoles + 8), addresses = frame.Address(320);
        Call(ctx, base, memory_copy, addresses, consoles + 12, 96u);
        for (uint32_t index = 0; index < 16 && console == kNone; ++index)
        {
            if ((ShiftBit(index) & consolesHere) != 0 && CompareBytes(change + 16, addresses + index * 6, 6) == 0)
                console = index;
        }
        if (console == kNone)
            return 0;
    }

    // Goes through all players of the match: {the list, +4 the number of this one, +8 ..}
    const uint32_t search = frame.Address(4);
    const auto NextPlayer = [&] { return Call(ctx, base, data_iterator_next, search); };
    const auto FirstPlayer = [&] {
        Store32(search, TlsSlot(ctx, kPlayers));
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        return NextPlayer();
    };
    const auto IsAnotherOne = [&] { return Signed16(Load32(search + 4)) != Load32(change); };
    // The player may not have another place already ..
    for (uint32_t other = FirstPlayer(); other != 0; other = NextPlayer())
    {
        if (IsAnotherOne() && CompareBytes(other + 8, change + 4, 8) == 0)
            return 0;
    }
    // .. and nobody else may have the same controller or the same user of the same console
    if (Load8(change + 32) == 0)
    {
        for (uint32_t other = FirstPlayer(); other != 0; other = NextPlayer())
        {
            if (SignedShort(other + 26) == console && IsAnotherOne()
                && (SignedShort(other + 28) == Load32(change + 24) || Load32(other + 32) == Load32(change + 28)))
                return 0;
        }
    }

    // +14 their number, +24 how they look and what they are called (272 bytes)}
    // All is well. Put together what is known: {1, +1 whether the player has left, +2 the controller, +4 the user, +8 the console's
    // address, +14 the player's number, +24 look and name (272 bytes)}
    const uint32_t description = frame.Address(16), team = frame.Address(272);
    Call(ctx, base, memory_fill, frame.Address(40), 0u, 200u);
    Call(ctx, base, memory_fill, frame.Address(240), 0u, 72u);
    Store32(frame.Address(276), kNone);
    Store32(team, kNone);
    Call(ctx, base, memory_fill, description, 0u, 296u);
    Store8(description, 1);
    Store8(description + 1, Load8(change + 32));
    if (hasLeft)
    {
        Store16(description + 2, kNone);
        Store32(description + 4, kNone);
    }
    else
    {
        for (uint32_t at = 0; at < 6; ++at)
            Store8(description + 8 + at, Load8(change + 16 + at));
        Store16(description + 2, controller);
        Store32(description + 4, user);
    }
    Store64(description + 14, Load64(change + 4));
    Call(ctx, base, memory_copy, frame.Address(40), change + 40, 272u);
    // The team: 0 to 7 in a match with teams, otherwise everybody has one of their own
    if ((uint32_t(Load8(TlsSlot(ctx, kGame) + 828)) & 1) == 0)
        Store32(team, Load32(change));
    else if (int32_t(Load32(team)) <= 0)
        Store32(team, 0);
    else if (int32_t(Load32(team)) >= 7)
        Store32(team, 7);

    // Nobody has had this place: it is a new player
    if (entry == 0)
        return Call(ctx, base, player_add_at_begin, Load32(change), description, uint32_t(Load8(change + 33))) != kNone ? 1 : 0;
    // Or somebody comes back to the place that they had
    if (Load64(entry + 8) != Load64(description + 14) || (Load32(entry + 4) & 2) == 0)
        return 0;
    const uint32_t handle = uint32_t(Load16(entry)) << 16 | Load32(change);
    Call(ctx, base, player_add_later, handle, description, uint32_t(Load8(change + 33)));
    return 1;
})

// Unpacks what a group wants to play.
//   In:  r3 reader
//        r4 wish: goes here, 12 bytes
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82411528, session_value_party_wish_read, {
    const uint32_t reader = ctx.r3.u32, wish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, reader, 3u);
    Store32(wish, kind);
    const uint32_t number = Call(ctx, base, bitstream_read_bits, reader, 6u);
    Store32(wish + 4, number);
    const uint32_t playlist = Call(ctx, base, bitstream_read_bits, reader, 16u);
    Store16(wish + 8, playlist);
    const uint32_t percent = Call(ctx, base, bitstream_read_bits, reader, 7u);
    Store16(wish + 10, uint32_t(uint16_t(percent)));
    // A hundred at most
    if (100 < uint32_t(uint16_t(percent)))
        return 0;
    if (!IsBroken(reader))
        return 1;
    return 0;
})

// Unpacks when a match begins, and who has asked for it.
//   In:  r3 reader
//        r4 countdown: goes here, 24 bytes: {how many seconds, +4 the reason, +8 the player, +12 who that is (8 bytes), +20 (byte) it runs, ..}
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(824119A0, session_value_countdown_read, {
    const uint32_t reader = ctx.r3.u32, countdown = ctx.r4.u32;
    constexpr uint32_t kReasons = 3;
    GuestFrame frame(ctx, base, 32);
    Store8(countdown + 20, Call(ctx, base, bitstream_read_bool, reader));
    Store32(countdown, Call(ctx, base, bitstream_read_bits, reader, 6u));
    Store32(countdown + 4, Call(ctx, base, bitstream_read_bits, reader, 2u));
    Store32(countdown + 8, Call(ctx, base, bitstream_read_bits, reader, 6u) - 1);  // it was sent plus 1, because it can be -1
    Call(ctx, base, bitstream_read_raw, reader, countdown + 12, 64u);
    return !IsBroken(reader) && int32_t(Load32(countdown)) >= 0 && Load32(countdown + 4) < kReasons ? 1 : 0;
})

// Packs which map was chosen: the campaign, the number, the file and the players who may be there.
//   In:  r3 writer
//        r4 mapChoice: 256 bytes
H3_REPLACE_INT(82411AB0, session_value_map_choice_write, {
    const uint32_t writer = ctx.r3.u32, mapChoice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFileLetters = 128;
    Call(ctx, base, bitstream_write_bits, writer, Load32(mapChoice), 32u);
    Call(ctx, base, bitstream_write_bits, writer, Load32(mapChoice + 4), 32u);
    // The name of the file, then the players
    WriteText(ctx, base, writer, mapChoice + 8, kFileLetters);
    Call(ctx, base, four_players_write_if_any, writer, mapChoice + 136);
    return writer;
})

// Unpacks who may join the session.
//   In:  r3 reader
//        r4 privacy: goes here, 16 bytes
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82412698, session_value_privacy_read, {
    const uint32_t reader = ctx.r3.u32, privacy = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kKindsOfWho = 3, kReasons = 4;
    // Each number with as many bits as it was written with
    Store32(privacy, Call(ctx, base, bitstream_read_bits, reader, 2u));
    Store32(privacy + 4, Call(ctx, base, bitstream_read_bits, reader, 2u));
    Store32(privacy + 8, Call(ctx, base, bitstream_read_bits, reader, 4u));
    Store8(privacy + 12, Call(ctx, base, bitstream_read_bool, reader));
    const bool isInLimits = Load32(privacy) < kKindsOfWho && Load32(privacy + 4) < kReasons;
    return isInLimits && !IsBroken(reader) ? 1 : 0;
})

// Unpacks a kind and a number that all members of a session share.
//   In:  r3 reader
//        r4 values: goes here, 8 bytes
//   Out: r3 = 1 if they are good
// (name unconfirmed)
H3_REPLACE_INT(82412A50, session_value_two_numbers_read, {
    const uint32_t reader = ctx.r3.u32, values = ctx.r4.u32;
    constexpr uint32_t kKinds = 4;
    GuestFrame frame(ctx, base, 32);
    Store32(values, Call(ctx, base, bitstream_read_bits, reader, 2u));
    Store32(values + 4, Call(ctx, base, bitstream_read_bits, reader, 5u) - 1);  // it was sent plus 1, because it can be -1
    return !IsBroken(reader) && Load32(values) < kKinds ? 1 : 0;
})

// Packs a text of the leader, 64 letters at most.
//   In:  r3 writer
//        r4 text
H3_REPLACE_INT(82412B10, session_value_leader_text_write, {
    const uint32_t writer = ctx.r3.u32, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Letter by letter
    WriteText(ctx, base, writer, text, 64);
    return writer;
})

// Sets for all members of a session which page of the menu is shown, if this console is the host.
//   In:  r3 sharedValue
//        r4 page
//   Out: r3 = 1 if it is set
// (name unconfirmed)
H3_REPLACE_INT(82412D08, shared_screen_set_all, {
    const uint32_t sharedValue = ctx.r3.u32, page = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, sharedValue);
    if (!True(isEstablishedHost))
        return 0;
    // Is it something new?
    if (Load32(sharedValue + 44) == page && (Load32(sharedValue + 40) & 1) != 0)
        return 1;
    const uint32_t flags = Load32(sharedValue + 40);
    Store32(sharedValue + 44, page);
    Store32(sharedValue + 40, flags | 1);
    // Nobody else knows it yet
    SetToZero(sharedValue + 24, 16);
    CallMethod(ctx, base, sharedValue, 0);
    Call(ctx, base, party_note_changed_settings, Load32(sharedValue + 12) + 0x4F08,
        h3::native::Whole{uint64_t(3071) << 32 | 0xFC7FFF80});
    return 1;
})

// Gives all members of a session a changed map, if this console is the host.
//   In:  r3 sharedValue
//        r4 mapVariant: 57488 bytes, or 0 for none
//   Out: r3 = 1 if it is set
H3_REPLACE_INT(82412E50, shared_changed_map_set_all, {
    const uint32_t sharedValue = ctx.r3.u32, mapVariant = ctx.r4.u32;
    GuestFrame frame(ctx, base, 57536);
    const uint32_t isEstablishedHost = Call(ctx, base, session_is_established_host, sharedValue);
    if (!True(isEstablishedHost))
        return 0;
    // None any more
    if (mapVariant == 0)
    {
        if (Load8(sharedValue + 48) == 0)
            return 1;
        Store8(sharedValue + 48, 0);
        Call(ctx, base, memory_fill, sharedValue + 56, 0u, 0xE090u);
        const uint32_t flags = Load32(sharedValue + 40);
        Store32(sharedValue + 40, flags | 1);
        // None of the 16 consoles has the new value yet
        SetToZero(sharedValue + 24, 16);
        CallMethod(ctx, base, sharedValue, 0);
        return 1;
    }
    Store8(sharedValue + 48, 1);
    // From another version of the game: takes the map as it is
    if (Load16(mapVariant + 248) == 12)
    {
        const uint32_t ownVariant = sharedValue + 56;
        Call(ctx, base, memory_copy, ownVariant, mapVariant, 0xE090u);
        // Is it a good one?
        const uint32_t isValid = Call(ctx, base, map_variant_is_valid, ownVariant);
        if (!True(isValid))
            Call(ctx, base, map_variant_begin, ownVariant, Load32(sharedValue + 312));
    }
    else
    {
        Call(ctx, base, map_variant_construct, frame.Address(16));
        const uint32_t mapIds = Call(ctx, base, network_session_get_map_ids, frame.Address(4), frame.Address(0));
        uint32_t mapNumber = 0;
        if (True(mapIds))
            mapNumber = Load32(frame.Address(0));
        else
            mapNumber = Call(ctx, base, multiplayer_level_get_first);
        Call(ctx, base, map_variant_begin, frame.Address(16), mapNumber);
        Call(ctx, base, memory_copy, sharedValue + 56, frame.Address(16), 0xE090u);
    }
    Store32(sharedValue + 40, Load32(sharedValue + 40) | 1);
    // None of the 16 consoles has the new value yet
    SetToZero(sharedValue + 24, 16);
    // Everybody must hear of it
    CallMethod(ctx, base, sharedValue, 0);
    return 1;
})

// Packs the four matches that the players can vote on: the names of the rules and of the maps, and their checksums.
//   In:  r3 writer
//        r4 matches: 108 bytes each
H3_REPLACE_INT(824136F0, session_value_vote_matches_write, {
    const uint32_t matches = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Each match: {a number (most likely the map), +4 the name of the rules, +36 their checksum, +56 the name of the changed map, +88 its checksum}
    for (uint32_t index = 0; index < 4; ++index)
    {
        const uint32_t match = matches + index * 108;
        Call(ctx, base, bitstream_write_bits, stream, Load32(match), 32u);
        WriteText(ctx, base, stream, match + 4, 32);
        Call(ctx, base, bitstream_write_memory, stream, match + 36, 160u);
        WriteText(ctx, base, stream, match + 56, 32);
        Call(ctx, base, bitstream_write_memory, stream, match + 88, 160u);
    }
    return stream;
})

// Packs the list of all playlists that the server offers for the search of a match, and of the groups they are shown in.
//   In:  r3 stream: where they are written, bit by bit
//        r4 playlists: {.., +12 how many groups, +16 the groups, +160 how many playlists, +164 the playlists}
// (name unconfirmed)
H3_REPLACE_INT(82413AB0, session_value_playlists_write, {
    const uint32_t playlists = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteYesNo = [&](uint32_t value) { Call(ctx, base, bitstream_write_bool, stream, value); };
    // First three numbers for all of it, whose meaning isn't known
    Write(Load32(playlists), 2);
    Write(Load32(playlists + 4), 32);
    Write(Load32(playlists + 8), 16);
    // The groups of playlists, 36 bytes each: {the number, +2 ?, +4 the name}
    Write(Load32(playlists + 12), 3);
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(playlists + 12)); ++index)
    {
        const uint32_t group = playlists + 16 + index * 36;
        Write(Load16(group), 16);
        WriteText(ctx, base, stream, group + 4, 32);
        Write(Load16(group + 2), 6);
    }
    // The playlists themselves: their numbers, four switches and the name
    Write(Load32(playlists + 160), 6);
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(playlists + 160)); ++index)
    {
        const uint32_t playlist = playlists + 164 + index * 48;
        Write(Load16(playlist), 16);
        Write(Load16(playlist + 2), 16);
        Write(Load8(playlist + 4), 16);
        Write(Load32(playlist + 8), 6);
        for (uint32_t at = 12; at < 16; ++at)
            WriteYesNo(Load8(playlist + at));
        WriteText(ctx, base, stream, playlist + 16, 32);
    }
    return stream;
})

// Unpacks how the search for players goes on.
//   In:  r3 reader
//        r4 progress: goes here, 24 bytes
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82414520, session_value_progress_gathering_read, {
    const uint32_t reader = ctx.r3.u32, progress = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // for each number: its kind, the lowest and the highest skill, .., how many players, how many wanted
    constexpr uint32_t kBits[] = {2, 6, 6, 10, 6, 6};
    constexpr int32_t kMostKind = 3, kMostSkill = 50;
    for (uint32_t i = 0; i < 6; ++i)
        Store32(progress + i * 4, Call(ctx, base, bitstream_read_bits, reader, kBits[i]));
    // Did the message not end too early, and is each in its limits?
    const bool isBroken = IsBroken(reader);
    const auto IsBetween = [&](uint32_t at, int32_t least, int32_t most) { return int32_t(Load32(at)) >= least && int32_t(Load32(at)) <= most; };
    return !isBroken && IsBetween(progress, 0, kMostKind) && IsBetween(progress + 4, 1, kMostSkill) && IsBetween(progress + 8, 1, kMostSkill) ? 1 : 0;
})

// Unpacks how the preparing of a match goes on.
//   In:  r3 reader
//        r4 progress: goes here, 28 bytes
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82414670, session_value_progress_preparing_read, {
    const uint32_t reader = ctx.r3.u32, progress = ctx.r4.u32;
    constexpr uint32_t kAll = 100;  // percent
    GuestFrame frame(ctx, base, 32);
    Store32(progress, Call(ctx, base, bitstream_read_bits, reader, 3u));        // what is going on
    Store32(progress + 4, Call(ctx, base, bitstream_read_bits, reader, 7u));    // how much of it is done, in percent
    Store32(progress + 8, Call(ctx, base, bitstream_read_bits, reader, 10u));   // how many seconds are left
    Store32(progress + 12, Call(ctx, base, bitstream_read_bits, reader, 5u));   // how many players are ready
    Store32(progress + 16, Call(ctx, base, bitstream_read_bits, reader, 5u));   // .. of how many
    Store32(progress + 20, Call(ctx, base, bitstream_read_bits, reader, 2u));   // the state
    Store8(progress + 24, Call(ctx, base, bitstream_read_bool, reader));        // is it late?
    // Was there enough to read, and does the number of percent make sense?
    return !IsBroken(reader) && Load32(progress + 4) <= kAll ? 1 : 0;
})

// Unpacks whom a group looks for: which skill the others may have, and how many they may be.
//   In:  r3 reader
//        r4 wish: goes here, 36 bytes
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82414B08, session_value_search_limits_read, {
    const uint32_t wish = ctx.r4.u32, stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    // Four numbers for the skill, two for how many players there may be, a switch, and two numbers of players again. (1 to 16 players are
    // written as 0 to 15, so that 4 bits are enough)
    for (uint32_t at = 0; at < 16; at += 4)
        Store32(wish + at, Read(6));
    Store32(wish + 16, Read(4) + 1);
    Store32(wish + 20, Read(4) + 1);
    Store8(wish + 24, Call(ctx, base, bitstream_read_bool, stream));
    Store32(wish + 28, Read(4) + 1);
    Store32(wish + 32, Read(4) + 1);

    // Was there enough to read, and is each number in its limits? Skills from 1 to 50, players from 1 to 16
    if (IsBroken(stream))
        return 0;
    const auto IsUpTo = [&](uint32_t offset, int32_t limit) {
        const int32_t value = int32_t(Load32(wish + offset));
        return value >= 1 && value <= limit;
    };
    const bool areSkillsGood = IsUpTo(0, 50) && IsUpTo(4, 50) && IsUpTo(8, 50) && IsUpTo(12, 50);
    return areSkillsGood && IsUpTo(16, 16) && IsUpTo(20, 16) && IsUpTo(28, 16) && IsUpTo(32, 16) ? 1 : 0;
})

// Tells all members of a session how a new match begins: with a number that is one more each time.
//   In:  r3 sharedValue
//        r4 kindOfStart
//   Out: r3 = 1 if it is set
// (name unconfirmed)
H3_REPLACE_INT(824151F0, shared_match_start_set_all, {
    const uint32_t sharedValue = ctx.r3.u32, kindOfStart = ctx.r4.u32;
    constexpr uint32_t kStarts = 16, kConsoles = 16, kPlayerAt = 9552;
    constexpr uint32_t kKnownBy = 24, kBits = 40, kKind = 44, kStart = 48, kWhoSetIt = 52;  // in the shared value
    GuestFrame frame(ctx, base, 32);
    // Only the host may change what a session shares
    if (!True(Call(ctx, base, session_is_established_host, sharedValue)))
        return 0;
    // The number of the start goes from 0 to 15, and then begins at 0 again. With it the others see that this is a new start, even if it's the same
    // kind
    Store32(sharedValue + kKind, kindOfStart);
    Store32(sharedValue + kStart, Remainder(Load32(sharedValue + kStart) + 1, kStarts));
    Store32(sharedValue + kBits, Load32(sharedValue + kBits) | 1);  // it is set
    Store32(sharedValue + kWhoSetIt, Load32(Load32(sharedValue + 12) + kPlayerAt));
    // Nobody else knows it yet: the function at +0 sees to it that everybody hears of it
    SetToZero(sharedValue + kKnownBy, kConsoles);
    CallMethod(ctx, base, sharedValue, 0);
    return 1;
})

// Unpacks the pieces of messages that are in a packet, and keeps them until all pieces of a message have come.
//   In:  r3 keptMessages: {.., +5 whether the connection can't go on, .., +64 the newest number, +68 the last one that was taken, ..}
//        r4 packet: its number, or -1
//        r5 stream: where they are read from, bit by bit
//   Out: r3 = 0 if it is good, 2 or 3 if not
// (name unconfirmed)
H3_REPLACE_INT(82415938, kept_messages_read_pieces, {
    const uint32_t stream = ctx.r5.u32, packet = ctx.r4.u32, keptMessages = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kIsBroken = 4;  // the state of a stream (+16) when something didn't fit
    if (Load32(packet) == kNone)
        return 0;
    const auto ReadYesNo = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    uint32_t numberBefore = kNone;
    while (true)
    {
        // Two bits say how the number of the piece is packed:
        //   1 1  it comes right after the one before
        //   1 0  so many are left out in between (4 bits)
        //   0 1  the number itself (only its lowest 10 bits)
        //   0 0  no other piece follows
        const bool firstBit = ReadYesNo(), secondBit = ReadYesNo();
        uint32_t number = kNone, error = 0;
        if (!firstBit && !secondBit)
            return 0;
        if (firstBit)
        {
            const uint32_t leftOut = secondBit ? 0 : Read(4);
            // There must be one before it
            if (Load32(stream + 16) != kIsBroken && numberBefore == kNone)
                error = 3;
            else if (Load32(stream + 16) != kIsBroken)
                number = numberBefore + 1 + leftOut;
        }
        else
        {
            const uint32_t lowBits = Read(10);
            if (Load32(stream + 16) != kIsBroken)
            {
                // The upper bits: of all numbers with these lowest bits, the one that is nearest to the newest one here
                const uint32_t newest = Load32(keptMessages + 64);
                int32_t apart = int32_t(lowBits - (newest & 0x3FF));
                if (apart > 512)
                    apart -= 1024;
                else if (apart <= -512)
                    apart += 1024;
                number = newest + uint32_t(apart);
                // More than 384 away can't be right: the connection can't go on
                if (int32_t(number - newest) > 384 || int32_t(Load32(keptMessages + 68) - number) > 384)
                {
                    Store8(keptMessages + 5, 1);
                    error = 2;
                }
            }
        }
        if (error != 0)
            return error;

        // The piece itself has 256 bits; only the last one of a message may be shorter, then its size comes first
        const uint32_t isLast = Call(ctx, base, bitstream_read_bool, stream);
        uint32_t bitCount = 256;
        if (True(isLast))
            bitCount = Read(8) + 1;
        const uint32_t byteCount = uint32_t(int32_t(bitCount + 7) / 8);
        Call(ctx, base, bitstream_read_raw, stream, frame.Address(0), bitCount);
        // Put it to the others of its message
        if (Load32(stream + 16) != kIsBroken
            && !True(Call(ctx, base, kept_messages_put_piece, keptMessages, number, isLast, bitCount, byteCount, frame.Address(0))))
            return 2;
        numberBefore = number;
    }
})

// Packs the message that says "the connection works" as the first one of a new connection.
//   In:  r3 keptMessages
//        r6 message
// (name unconfirmed)
H3_REPLACE_INT(82415D00, channel_answer_connect_establish, {
    const uint32_t keptMessages = ctx.r3.u32, message = ctx.r6.u32;
    GuestFrame frame(ctx, base, 208);
    if (Load8(keptMessages + 6) != 0)
    {
        const uint32_t firstPiece = Load32(keptMessages + 48);
        Store32(frame.Address(12), 1);
        Store32(frame.Address(4), kPacketEnd);
        Store32(frame.Address(0), kPacketBody);
        Store32(frame.Address(8), 0x10000);
        // The writer
        Call(ctx, base, bitstream_reset, frame.Address(0), 0u);
        Call(ctx, base, bit_stream_start, frame.Address(0), 1u);
        Call(ctx, base, message_write, Load32(keptMessages + 16), frame.Address(0), 6u, 8u, message);
        Call(ctx, base, bitstream_write_finish, frame.Address(0));
        const uint32_t bitsWaiting = Load32(frame.Address(40));
        const uint32_t bitsWritten = Load32(frame.Address(24));
        Store32(kPacket, kNone);
        const uint32_t bitCount = bitsWritten + bitsWaiting;
        const uint32_t bitsRounded = bitCount + 39;
        const uint32_t byteCount = uint32_t(int32_t(bitsRounded) / 8);
        // With a checksum
        const uint32_t checksum = Call(ctx, base, crc_checksum_buffer, kNone, kPacket, byteCount);
        Store32(kPacket, checksum);
        Store16(firstPiece + 2, bitCount + 32);
        Store8(firstPiece, 12);
        Store32(firstPiece + 4, kNone);
        const uint32_t copied = Call(ctx, base, memory_copy, firstPiece + 12, kPacket, byteCount);
        Store8(keptMessages + 6, 0);
        return copied;
    }
    // There is nothing to answer
    Store8(keptMessages + 5, 1);
    Store8(keptMessages + 6, 0);
    return keptMessages;
})

// Packs a message that must arrive for sure, and cuts it into pieces of 256 bits that are kept until the other console has got them.
//   In:  r3 keptMessages: {what it can do, +5 whether the connection can't go on, +16 the kinds of messages, +24 how many pieces may be on
//           their way, +28 the last number, +32 the first one that is still kept, +44 how many wait}
//        r4 kindOfMessage
//        r5 messageSize
//        r6 message
H3_REPLACE_INT(82415E18, kept_messages_add, {
    const uint32_t message = ctx.r6.u32, messageSize = ctx.r5.u32, kindOfMessage = ctx.r4.u32, keptMessages = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    // Pack the message into a buffer of 64 KB, bit by bit
    const uint32_t stream = frame.Address(0);
    Store32(stream + 12, 1);
    Store32(stream, kMessageBody);
    Store32(stream + 4, kMessageEnd);
    Store32(stream + 8, 0x10000);
    Call(ctx, base, bitstream_reset, stream, 0u);
    const uint32_t begin = Load32(stream), messageKinds = Load32(keptMessages + 16);
    Store8(keptMessages + 7, 1);
    Store32(stream + 12, 1);
    Store32(stream + 16, 1);
    Store8(stream + 20, 0);
    for (uint32_t at = 24; at <= 40; at += 4)
        Store32(stream + at, 0);
    Store32(stream + 44, begin);
    Store32(stream + 48, 0);
    Store32(stream + 52, 0);
    Store32(stream + 152, 0);
    Store32(stream + 156, 0);
    Call(ctx, base, message_write, messageKinds, stream, kindOfMessage, messageSize, message);
    const uint32_t bitCount = Load32(stream + 40) + Load32(stream + 24);
    Call(ctx, base, bitstream_write_finish, stream);
    // In front of it goes a checksum, for which the place of the checksum itself holds -1
    Store32(kMessageToSend, kNone);
    Store32(kMessageToSend, Call(ctx, base, crc_checksum_buffer, kNone, kMessageToSend, uint32_t(int32_t(bitCount + 39) / 8)));

    // Cut it into pieces
    uint32_t bitsLeft = bitCount + 32, pieceAt = kMessageToSend;
    while (true)
    {
        // Can the connection take any more?
        const uint32_t isBlocked = CallMethod(ctx, base, keptMessages, 4, 0u);
        if (True(isBlocked))
            return isBlocked;
        // Too many pieces on their way (+28 the last number, +32 the first one that is still kept, +24 the most), or no memory: this doesn't
        // end the loop, but it is noted that the connection can't go on, and then the question above says so
        if (int32_t(Load32(keptMessages + 28) - Load32(keptMessages + 32)) >= int32_t(Load32(keptMessages + 24)))
        {
            Store8(keptMessages + 5, 1);
            continue;
        }
        // The last one is shorter
        const bool isLast = int32_t(bitsLeft) <= 256;
        const uint32_t pieceBits = isLast ? bitsLeft : 256, byteCount = isLast ? uint32_t(int32_t(bitsLeft + 7) / 8) : 32;
        const uint32_t piece = Call(ctx, base, kept_message_make, keptMessages, byteCount);
        if (piece == 0)
        {
            Store8(keptMessages + 5, 1);
            continue;
        }
        // It gets the next number
        const uint32_t lastNumber = Load32(keptMessages + 28);
        if (int32_t(lastNumber + 1) > int32_t(lastNumber))
        {
            Store32(keptMessages + 44, Load32(keptMessages + 44) + 1);
            Store32(keptMessages + 28, lastNumber + 1);
        }
        // Fill it in: {4 and 8 if it is the last one, +1 how many bytes, +2 how many bits, +4 not sent yet, +12 the bits}
        Store32(piece, 0);
        Store32(piece + 4, 0);
        Store32(piece + 8, 0);
        Store16(piece + 2, pieceBits);
        Store8(piece + 1, byteCount);
        Store32(piece + 4, kNone);
        Store8(piece, isLast ? 12 : 4);
        const uint32_t copied = Call(ctx, base, memory_copy, piece + 12, pieceAt, byteCount);
        if (isLast)
            return copied;
        bitsLeft -= 256;
        pieceAt += 32;
    }
})

// Puts the pieces of a message together, as soon as all have come, and unpacks it.
//   In:  r3 keptMessages
//        r4 kindOfMessageAt: goes here
//        r5 messageSizeAt: goes here
//   Out: r3 = 1 if there is a message
H3_REPLACE_INT(82416048, kept_messages_take_next, {
    const uint32_t messageSizeAt = ctx.r5.u32, kindOfMessageAt = ctx.r4.u32, keptMessages = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    const auto Newest = [&] { return int32_t(Load32(keptMessages + 64)); };
    const auto LastTaken = [&] { return Load32(keptMessages + 68); };
    const auto FirstPiece = [&] { return Load32(keptMessages + 84); };

    // Has every piece come, up to a last one? A piece: {1 it has come, 2 it is the last one, +2 how many bits, +4 the next piece, +8 the bits}
    bool isWhole = false;
    if (uint32_t(Newest()) != LastTaken())
    {
        uint32_t piece = FirstPiece();
        for (uint32_t number = LastTaken() + 1; int32_t(number) <= Newest(); ++number)
        {
            const uint32_t flags = Load8(piece);
            if ((flags & 1) == 0)
                break;
            if ((flags & 2) != 0)
                isWhole = true;
            piece = Load32(piece + 4);
        }
    }
    if (!isWhole)
        return 0;

    // Put them behind each other. The last one has a size of its own, all others have 32 bytes
    const uint32_t stream = frame.Address(16);
    Store32(stream + 12, 1);
    Store32(stream, kTakenBody);
    Store32(stream + 4, kTakenEnd);
    Store32(stream + 8, 0x10000);
    Call(ctx, base, bitstream_reset, stream, 0u);
    uint32_t pieceCount = 0, byteCount = 0;
    bool isLast = false;
    uint32_t piece = FirstPiece();
    for (uint32_t number = LastTaken() + 1; !isLast && int32_t(number) <= Newest(); ++number)
    {
        isLast = (uint32_t(Load8(piece)) & 2) != 0;
        const uint32_t bytesHere = isLast ? uint32_t((int32_t(uint32_t(Load16(piece + 2))) + 7) / 8) : 32;
        Call(ctx, base, memory_copy, kMessageTaken + byteCount, piece + 8, bytesHere);
        ++pieceCount;
        byteCount = bytesHere + byteCount;
        piece = Load32(piece + 4);
    }

    // The checksum in front was made while -1 stood in its place
    const uint32_t checksumGiven = Load32(kMessageTaken);
    Store32(kMessageTaken, kNone);
    const uint32_t checksum = Call(ctx, base, crc_checksum_buffer, kNone, kMessageTaken, byteCount);
    Store32(kMessageTaken, checksum);
    bool isRead = false;
    if (checksumGiven == checksum)
    {
        // Unpack it
        Store32(stream + 8, byteCount - 4);
        Store32(stream, kTakenBody);
        Store32(stream + 4, byteCount + kMessageTaken);
        Call(ctx, base, bitstream_reset, stream, 0u);
        Call(ctx, base, bitstream_reset, stream, 3u);
        isRead = True(Call(ctx, base, message_read, Load32(keptMessages + 16), stream, kindOfMessageAt, messageSizeAt, kMessage));
        if (isRead)
            Store32(stream + 16, 5);
    }
    // The checksum or the message is wrong: the connection can't go on
    if (!isRead)
        Store8(keptMessages + 5, 1);

    // Give the pieces back
    const uint32_t firstTaken = LastTaken() + 1;
    for (uint32_t index = 0; index < pieceCount; ++index)
    {
        // Take the first one out of the list (+84 the first one, +88 the last one, +96 how much memory is used)
        const uint32_t first = FirstPiece();
        if (first == Load32(keptMessages + 88))
        {
            Store32(keptMessages + 84, 0);
            Store32(keptMessages + 88, 0);
        }
        else
            Store32(keptMessages + 84, Load32(first + 4));
        Store32(keptMessages + 96, Load32(keptMessages + 96) - 40);
        // (The original asks for its size, but does nothing with it)
        const uint32_t sizeAt = frame.Address(0), allocator = Load32(Load32(kNetworkHeap));
        if (!True(CallMethod(ctx, base, allocator, 4, first, sizeAt)))
            Store32(sizeAt, kNone);
        const uint32_t heap = Load32(kNetworkHeap), allocatorNow = Load32(heap);
        CallMethod(ctx, base, allocatorNow, 0, first, kNone);
        if (first != 0)
            Store32(heap + 4, Load32(heap + 4) - 1);
        // And move the window of numbers forward: a ring with +72 places, of which it begins at place +76 and has +80
        const uint32_t numberTaken = firstTaken + index, steps = numberTaken - LastTaken();
        if (int32_t(steps) <= 0)
            continue;
        const uint32_t windowCount = Load32(keptMessages + 80);
        if (int32_t(windowCount) >= int32_t(steps))
        {
            const uint32_t windowSize = Load32(keptMessages + 72), windowBegin = Load32(keptMessages + 76);
            Store32(keptMessages + 80, windowCount - steps);
            Store32(keptMessages + 76, Remainder(windowBegin + steps, windowSize));
        }
        Store32(keptMessages + 68, numberTaken);
    }
    return isRead ? 1 : 0;
})

// Makes a new shared thing: gives it a free number, and tells all those who send it to other consoles.
//   In:  r3 thingList
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824165D8, thing_list_make, {
    const uint32_t thingList = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The list has 1024 places, 4 bytes each: {bits: 1 taken, 4 it belongs to this console, +1 its version}
    const auto Place = [&](uint32_t number) { return thingList + 68 + number * 4; };
    const auto IsFree = [&](uint32_t number) { return (Load8(Place(number)) & 1) == 0; };
    // Takes a free place for the new thing
    const auto Take = [&](uint32_t number) {
        Store8(Place(number), 1);
        Store32(thingList + 4164, uint32_t(int32_t(number + 1) % 1024));
        Store8(Place(number), uint32_t(Load8(Place(number))) | 4);
        // The version goes up by one each time, from 0 to 15, so that an old thing isn't taken for the new one
        const uint32_t version = (Load8(Place(number) + 1) + 1) % 16;
        Store8(Place(number) + 1, version);
        // The number of the thing: its version in the upper 4 bits, and its place
        const uint32_t thing = version << 28 | number;
        // Those who send to the up to 15 other consoles must know it
        for (uint32_t console = 0; console < 15; ++console)
        {
            const uint32_t sender = Load32(thingList + 4 + console * 4);
            if (sender != 0)
                Call(ctx, base, thing_set_state, sender, thing, 1u);
        }
        return thing;
    };

    // Look for a free place behind the last one that was taken, and then from the beginning
    const uint32_t begin = Load32(thingList + 4164);
    for (uint32_t number = begin; int32_t(number) < 1024; ++number)
    {
        // (-1 stands for "no place")
        if (IsFree(number))
            return number != kNone ? Take(number) : kNone;
    }
    for (uint32_t number = 0; int32_t(number) < int32_t(begin); ++number)
    {
        if (IsFree(number))
            return Take(number);
    }
    return kNone;
})

// Gives all shared things new numbers, when another console becomes the host.
//   In:  r3 thingList
// (name unconfirmed)
H3_REPLACE_INT(82416858, thing_list_change_all, {
    const uint32_t thingList = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // A thing's number has its version (0 to 15) in the upper 4 bits. With a new version nobody takes it for the old thing
    const auto NextVersion = [](uint32_t version) { return (version + 1) % 16; };
    uint32_t answer = thingList;
    for (uint32_t number = 0; number < 1024; ++number)
    {
        const uint32_t place = thingList + 68 + number * 4;
        if ((uint32_t(Load8(place)) & 1) == 0)
            continue;
        Store8(place + 1, NextVersion(Load8(place + 1)));
        // The same number stands with the thing itself: 40 bytes for each: {.., +16 the number, +20 its kind, .., +28 where it is in the list
        // of slot 384}
        const uint32_t things = Load32(thingList), kindList = Load32(things + 12), entry = things + number * 40;
        const uint32_t thing = Load32(entry + 16), kind = Load32(kindList + (Load32(entry + 20) + 1) * 4);
        Store32(entry + 16, NextVersion(thing >> 28) << 28 | (thing & 0x3FF));
        // Its kind must know about it, and the list as well
        answer = CallMethod(ctx, base, kind, 88, entry + 16);
        const uint32_t sharedThing = Load32(entry + 28);
        if (sharedThing != kNone)
            Store32(TlsElement(ctx, tls::kNetworkEntities, sharedThing, 16) + 4, Load32(entry + 16));
        // It belongs to this console from now on
        const uint32_t flags = Load8(place);
        if ((flags & 4) == 0)
        {
            Store8(place, flags | 4);
            answer = Call(ctx, base, simulation_queue_add_thing_taken_over, Load32(thingList) + number * 40 + 16);
        }
    }
    return answer;
})

// Takes a packet that came over a connection: gives each part of it to the one that knows it, and does what the messages in it say.
//   In:  r3 channel
//        r4 stream: the packet, read bit by bit
//        r5 packetSize: how many bytes
//        r6 isLoose: whether it is one without a number
//   Out: r3 = 1 if the packet was good
// (name unconfirmed)
H3_REPLACE_INT(824186D8, channel_take_packet, {
    const uint32_t isLoose = ctx.r6.u32, packetSize = ctx.r5.u32, stream = ctx.r4.u32, channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1664);
    const uint32_t kindAt = frame.Address(0), numberAt = frame.Address(4), sizeAt = frame.Address(8), search = frame.Address(16);
    Store32(numberAt, kNone);
    // (A loose packet is open already, and its messages are read elsewhere)
    if (!True(isLoose))
        Call(ctx, base, bitstream_reset, stream, 3u);

    // Which parts of the connection read now: all of them while the match says so (+49), otherwise only those with the bit 1
    const uint32_t ofMatch = Load32(channel + 2556);
    const bool isAll = ofMatch != 0 && Load8(ofMatch + 49) != 0;
    Store8(channel + 2525, isAll ? 1 : 0);
    Store32(search, isAll ? 0 : 1);
    Store32(search + 4, kNone);
    Store32(search + 8, kNone);
    Store32(search + 12, 0);
    Store32(search + 16, 0);
    // Each part reads what is meant for it. 0: good, 1: the rest of the packet is not needed, others: wrong
    uint32_t state = 0;
    bool isMore = True(Call(ctx, base, channel_next_part, channel, search));
    while (isMore)
    {
        const uint32_t part = Load32(search + 16);
        state = CallMethod(ctx, base, part, 20, numberAt, stream);
        if (state != 0)
            break;
        isMore = True(Call(ctx, base, channel_next_part, channel, search));
    }
    // At the end a bit says whether the packet was filled up; then follows how many bits (14 bits), and so many bits that say nothing
    if (state == 0 && True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        const uint32_t bitCount = Call(ctx, base, bitstream_read_bits, stream, 14u);
        if (bitCount - 1 <= 0x2FFF)
            Call(ctx, base, bitstream_read_raw, stream, frame.Address(48), bitCount);
        else
            state = 3;
    }
    if (IsBroken(stream))
        state = 3;

    if (state == 0 || state == 1)
    {
        // Leave out the rest
        if (state == 1)
        {
            Store64(stream + 32, 0);
            Store32(stream + 40, 0);
            Store32(stream + 24, Load32(stream + 8) << 3);
        }
        Store32(stream + 16, 5);
        if (!True(isLoose))
        {
            // Note when something has come, which of the own packets the other console has got, and that this one is here
            Call(ctx, base, channel_note_time, channel, 3u);
            Call(ctx, base, channel_handle_packet_results, channel);
            Call(ctx, base, packets_mark_received, channel + 20, Load32(numberAt));
            // Do what the messages say that are whole now
            while (True(Call(ctx, base, kept_messages_take_next, channel + 2420, kindAt, sizeAt)))
            {
                const uint32_t isOpen = Call(ctx, base, channel_is_open, channel);
                const uint32_t kindOfMessage = Load32(kindAt);
                // Before the connection is open only the message "connect-establish" (6) counts
                if (!True(isOpen) && kindOfMessage != 6)
                    continue;
                // With the first other message the connection stands
                if (Load32(channel + 2572) == 4 && kindOfMessage != 6)
                    Call(ctx, base, channel_mark_working, channel);
                Call(ctx, base, network_message_handle, Load32(channel + 12), channel, kindOfMessage, Load32(sizeAt));
            }
        }
    }
    // Count the bytes
    if (int32_t(Load32(channel + 2572)) > 2 && !True(isLoose))
        Call(ctx, base, traffic_count_add, channel + 2840, packetSize);
    return state == 0 || state == 1 ? 1 : 0;
})

// Puts a packet for a connection together, out of all that wants to say something, and sends it.
//   In:  r3 channel
//        r4 stream: the packet is written there, bit by bit
//        r5 isNumbered: whether the other console must say that it has come
//        r6 mustFillUp: whether it gets its full size in any case
//        r7 loose: how many bytes of voices go with it
//        r8 voiceSize: only handed on
//        r9 sentAt: how many bytes were sent goes here, or 0
//        r10 packetBytesAt: the size of the packet goes here, or 0
//        on the stack (84) looseAt: how many bytes of voices were sent goes here, or 0
// (name unconfirmed)
H3_REPLACE_INT(824189C8, channel_send_packet, {
    const uint32_t looseAt = Load32(ctx.r1.u32 + 84);
    const uint32_t sentAt = ctx.r9.u32, voiceSize = ctx.r8.u32, loose = ctx.r7.u32, mustFillUp = ctx.r6.u32, isNumbered = ctx.r5.u32,
        stream = ctx.r4.u32, channel = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 1760);
    const uint32_t search = frame.Address(0), bytesSentAt = frame.Address(20), wishes = frame.Address(32);
    Store32(home + 76, ctx.r10.u32);
    Store32(bytesSentAt, 0);
    const auto NextPart = [&] { return Call(ctx, base, channel_next_part, channel, search); };
    const auto BitsLeft = [&] { return (Load32(stream + 8) << 3) - Load32(stream + 40) - Load32(stream + 24); };

    // The packet gets a number, so that it can be told whether it has come. Too many are on their way: it can't be sent
    uint32_t packetNumber = kNone;
    if (True(isNumbered))
        packetNumber = Call(ctx, base, packets_begin_new, channel + 20, Now(ctx, base));
    uint32_t answer = packetNumber, sentLoose = 0, bytesSent = 0, packetBytes = 0;
    if (!True(isNumbered) || packetNumber != kNone)
    {
        Call(ctx, base, bit_stream_start, stream, 8u);
        const uint32_t bitsLeft = BitsLeft();
        // Which parts of the connection write now: all of them while the match says so (+49), otherwise only those with the bit 1
        const uint32_t ofMatch = Load32(channel + 2556);
        const bool isAll = ofMatch != 0 && Load8(ofMatch + 49) != 0;
        Store8(channel + 2524, isAll ? 1 : 0);
        const auto BeginSearch = [&] {
            Store32(search, isAll ? 0 : 1);
            Store32(search + 4, kNone);
            Store32(search + 8, kNone);
            Store32(search + 12, 0);
            Store32(search + 16, 0);
        };
        BeginSearch();
        for (uint32_t number = 0; number < 7; ++number)
            Store32(wishes + number * 4, 0);

        // First each part tells how many bits it needs
        uint32_t needed = 0;
        for (answer = NextPart(); True(answer); answer = NextPart())
        {
            const uint32_t part = Load32(search + 16);
            const uint32_t wish = CallMethod(ctx, base, part, 12, bitsLeft, bitsLeft - needed);
            Store32(wishes + Load32(search + 8) * 4, wish);
            needed += wish;
        }
        // One bit more at the end. If that is more than there is room for, there is no packet
        ++needed;
        bool isGood = int32_t(needed) <= int32_t(bitsLeft);
        if (isGood)
        {
            // Now each part writes. It gets the bits that it wanted, and is told how many must be left for the others
            BeginSearch();
            for (answer = NextPart(); True(answer); answer = NextPart())
            {
                const uint32_t part = Load32(search + 16), wish = Load32(wishes + Load32(search + 8) * 4);
                needed -= wish;
                const uint32_t written = CallMethod(ctx, base, part, 16, packetNumber, stream, wish, needed);
                // It has written more than it may
                if (int32_t(BitsLeft()) >= int32_t(needed))
                    continue;
                isGood = false;
                answer = written;
                break;
            }
        }
        if (isGood)
        {
            const uint32_t partBits = Load32(stream + 24) + Load32(stream + 40), room = BitsLeft();
            uint32_t fillBits = 0;
            // Fill it up with zeros to the full size: a bit that says so, how many bits (14 bits), and the zeros
            if (True(mustFillUp) && int32_t(room) > 15)
            {
                Call(ctx, base, bitstream_write_bool, stream, 1u);
                Call(ctx, base, bitstream_write_bits, stream, room - 15, 14u);
                Call(ctx, base, memory_fill, frame.Address(64), 0u, uint32_t(int32_t(room - 8) / 8));
                Call(ctx, base, bitstream_write_memory, stream, frame.Address(64), room - 15);
                fillBits = room - 1;
            }
            else
                Call(ctx, base, bitstream_write_bool, stream, 0u);
            // Send it
            Call(ctx, base, bitstream_write_finish, stream);
            Call(ctx, base, link_send_loose_packet, Load32(channel), stream, loose, voiceSize, channel + 2600, bytesSentAt);
            bytesSent = Load32(bytesSentAt);
            if (int32_t(bytesSent) > 0)
            {
                sentLoose = loose;
                packetBytes = Load32(stream + 8);
            }
            // Note when it was sent, and how big it was
            if (packetNumber != kNone)
            {
                const uint32_t sentEntry = Call(ctx, base, packets_get_sent_entry, channel + 20, packetNumber);
                Store32(sentEntry + 4, bytesSent);
                Store32(sentEntry, Now(ctx, base));
                Store32(channel + 92, bytesSent + Load32(channel + 92));
            }
            const uint32_t connections = Load32(channel + 4);
            answer = Call(ctx, base, traffic_count_add, connections + 0x21E58, bytesSent);
            // Count for this connection what the bits were used for. (The channel stands 56 bytes behind the beginning of its connection)
            if (Load8(channel + 4076) != 0)
            {
                const uint32_t connection = uint32_t(int32_t(channel - connections - 56) / 4328) * 4328 + connections;
                const uint32_t partsBefore = Load32(connection + 4208), fillBefore = Load32(connection + 4212),
                    looseBefore = Load32(connection + 4216);
                Store32(connection + 4152, Load32(connection + 4152) + bytesSent);
                Store32(connection + 4208, partsBefore + partBits + 1);
                Store32(connection + 4212, fillBefore + fillBits);
                Store32(connection + 4216, (loose << 3) + looseBefore);
            }
        }
    }
    if (sentAt != 0)
        Store32(sentAt, bytesSent);
    const uint32_t packetBytesAt = Load32(home + 76);
    if (packetBytesAt != 0)
        Store32(packetBytesAt, packetBytes);
    if (looseAt != 0)
        Store32(looseAt, sentLoose);
    return answer;
})

// Goes to the next one of those that write something into the packets of a connection.
//   In:  r3 channel
//        r4 search: {the kinds that are wanted (bits), +4 the place, -1 at the beginning, +8 its number in both lists together,
//           +12 the kind of the one that was found, +16 the part itself}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824191C8, channel_next_part, {
    const uint32_t search = ctx.r4.u32, channel = ctx.r3.u32;
    // Two lists, one behind the other: the parts that every connection has (+2528 how many, +2532 the list) and those of the match
    // (+2556 -> +12 how many, +16 the list). 8 bytes for each: {bits for its kind, +4 the part}
    constexpr uint32_t kNotBegun = kNone, kInSecondList = 0x80000000;
    uint32_t place = Load32(search + 4), number = Load32(search + 8);
    while (true)
    {
        // One step forward
        if (place == kNotBegun)
        {
            place = 0;
            number = 0;
        }
        else if ((place & kInSecondList) == 0)
        {
            place = place + 1;
            number = place;
        }
        else
        {
            const uint32_t next = (place & ~kInSecondList) + 1;
            place = next | kInSecondList;
            number = Load32(channel + 2528) + next;
        }
        // At the end of the first list the second one begins
        if ((place & kInSecondList) == 0 && int32_t(place) >= int32_t(Load32(channel + 2528)))
        {
            place = kInSecondList;
            number = Load32(channel + 2528);
        }
        uint32_t entry = channel + 2532 + place * 8;
        if ((place & kInSecondList) != 0)
        {
            const uint32_t ofMatch = Load32(channel + 2556), index = place & ~kInSecondList;
            // There is no other one
            if (ofMatch == 0 || int32_t(index) >= int32_t(Load32(ofMatch + 12)))
                break;
            entry = ofMatch + 16 + index * 8;
        }
        // Does it belong to the kinds that are wanted?
        const uint32_t wanted = Load32(search), kind = Load32(entry);
        if ((kind & wanted) != wanted)
            continue;
        Store32(search + 4, place);
        Store32(search + 8, number);
        Store32(search + 16, Load32(entry + 4));
        Store32(search + 12, kind);
        return 1;
    }
    Store32(search + 4, kNone);
    Store32(search + 8, kNone);
    Store32(search + 16, 0);
    Store32(search + 12, 0);
    return 0;
})

// Packs what must be told to another console in this packet: events and changes, the most important ones first, until the packet is full.
//   In:  r3 matchContents: {.., +12 the three kinds of contents, +36 how many bits their heads need, +40 the console}
//        r4 packet: its number, or -1
//        r5 stream: where they are written, bit by bit
//        r7 bitsKeptFree: how many bits others still need
//   Out: r3 = 1 if something was too big for the rest of the packet
H3_REPLACE_INT(82419488, match_contents_write, {
    const uint32_t bitsKeptFree = ctx.r7.u32, stream = ctx.r5.u32, packet = ctx.r4.u32, matchContents = ctx.r3.u32;
    GuestFrame frame(ctx, base, 37216);
    const auto Contents = [&](uint32_t kind) { return Load32(matchContents + 12 + kind * 4); };
    const auto BitsLeft = [&](uint32_t of) { return (Load32(of + 8) << 3) - Load32(of + 40) - Load32(of + 24); };

    // What the players of the other console see decides how important each change is for them
    const uint32_t view = Call(ctx, base, console_note_view, Load32(matchContents + 40));
    // Collect up to 2000 changes of the three kinds: {how important, +4 how many bits at least, +8 the kind, +10 which one, ..}
    const uint32_t changes = frame.Address(5088);
    uint32_t changeCount = 0;
    for (uint32_t kind = 0; kind < 3; ++kind)
    {
        const uint32_t contents = Contents(kind);
        if (contents != 0 && True(CallMethod(ctx, base, contents, 0)))
        {
            changeCount += CallMethod(ctx, base, contents, 4, view, 2000 - changeCount, changes + changeCount * 16);
        }
    }
    // The most important ones first, and 256 at most
    Call(ctx, base, sort_by_worth, changes, changeCount);
    if (int32_t(changeCount) > 256)
        changeCount = 256;
    // Not more than the connection can take
    const uint32_t mostBits = Load32(kSpeedLimit);
    if (mostBits != 0 && Load8(vars::kSimulation) != 0)
    {
        const uint32_t limits = Load32(kSimulationWorld);
        if (limits != 0 && Load32(limits + 8) != 0)
        {
            const uint32_t bitsOfChange = Load32(limits + 84), mostChanges = Divide(mostBits, bitsOfChange);
            if (int32_t(bitsOfChange) > 0 && int32_t(changeCount) > int32_t(mostChanges))
                changeCount = mostChanges;
        }
    }

    // Each of the three kinds writes into a stream of its own (160 bytes) with room for 1536 bytes
    const auto StreamOf = [&](uint32_t kind) { return frame.Address(kind * 160); };
    const uint32_t roomAtBegin = BitsLeft(stream), bitsOfHeads = Load32(matchContents + 36);
    for (uint32_t kind = 0; kind < 3; ++kind)
        Call(ctx, base, bitstream_reset, StreamOf(kind), 0u);
    for (uint32_t kind = 0; kind < 3; ++kind)
    {
        const uint32_t own = StreamOf(kind), room = frame.Address(480 + kind * 1536);
        Store32(own, room);
        Store32(own + 8, 1536);
        Store32(own + 4, room + 1536);
        Call(ctx, base, bitstream_reset, own, 0u);
        // Begin at its first bit
        const uint32_t begin = Load32(own);
        Store32(own + 12, 1);
        Store32(own + 16, 1);
        Store32(own + 24, 0);
        Store32(own + 28, 0);
        Store32(own + 44, begin);
        Store32(own + 52, 0);
        Store8(own + 20, 0);
        Store32(own + 48, 0);
        Store64(own + 32, 0);
        Store32(own + 40, 0);
        Store32(own + 152, 0);
        Store32(own + 156, 0);
    }

    uint32_t wasLeftOut = 0;
    if (packet != kNone)
    {
        uint32_t bitsLeft = roomAtBegin - bitsKeptFree - bitsOfHeads;
        for (uint32_t index = 0; int32_t(index) < int32_t(changeCount); ++index)
        {
            const uint32_t change = changes + index * 16, kind = SignedShort(change + 12);
            // Too big for the rest: a smaller one behind it may still find room
            if (int32_t(Load32(change + 4)) > int32_t(bitsLeft))
            {
                wasLeftOut = 1;
                continue;
            }
            const uint32_t contents = Contents(kind);
            if (contents == 0)
                continue;
            const uint32_t own = StreamOf(kind), before = Load32(own + 24) + Load32(own + 40);
            CallMethod(ctx, base, contents, 12, Load32(change + 8), SignedShort(change + 14), view, packet, own, BitsLeft(own) - bitsLeft);
            bitsLeft = before - Load32(own + 24) - Load32(own + 40) + bitsLeft;
            if (int32_t(bitsLeft) <= 0)
                break;
        }
    }
    // Each kind closes its own part
    for (uint32_t kind = 0; kind < 3; ++kind)
    {
        const uint32_t contents = Contents(kind);
        if (contents != 0)
            CallMethod(ctx, base, contents, 16, packet, StreamOf(kind));
    }
    // And all of them go into the packet, one behind the other. (+48, +152 and +156 only count what the bits were used for)
    for (uint32_t kind = 0; kind < 3; ++kind)
    {
        const uint32_t own = StreamOf(kind);
        if (Contents(kind) == 0)
            continue;
        Call(ctx, base, bitstream_write_finish, own);
        Call(ctx, base, bitstream_write_memory, stream, Load32(own), Load32(own + 24));
        const uint32_t before152 = Load32(stream + 152), before156 = Load32(stream + 156), own152 = Load32(own + 152),
            own156 = Load32(own + 156);
        Store32(stream + 48, Load32(own + 24) + Load32(stream + 48));
        Store32(stream + 152, own152 + before152);
        Store32(stream + 156, own156 + before156);
    }
    return wasLeftOut;
})

// Unpacks what another console tells in a packet: events and changes, and does it all if everything was good.
//   In:  r3 matchContents: {.., +12 the three kinds of contents, ..}
//        r4 packet: {its number, ..}
//        r5 stream: the packet, read bit by bit
//   Out: r3 = 0 if it was good
H3_REPLACE_INT(82419808, match_contents_read, {
    constexpr uint32_t kIsBroken = 4;
    const uint32_t stream = ctx.r5.u32, packet = ctx.r4.u32, matchContents = ctx.r3.u32;
    GuestFrame frame(ctx, base, 23696);
    // Up to 256 changes, 92 bytes each: {.., +24 how many blocks of memory it has, .., +30 the kind of the block, +32 the block, ..}
    const uint32_t changes = frame.Address(32), firstOfKind = frame.Address(16);
    const auto Contents = [&](uint32_t kind) { return Load32(matchContents + 12 + kind * 4); };

    // Unpack the three kinds one after the other: events, changes of things, and ..
    uint32_t error = 0, changeCount = 0;
    for (uint32_t kind = 0; kind < 3; ++kind)
    {
        const uint32_t contents = Contents(kind);
        Store32(firstOfKind + kind * 4, changeCount);
        if (contents == 0 || error != 0)
            continue;
        const uint32_t countAt = frame.Address(0), number = Load32(packet), read = Load32(Load32(contents) + 20);
        Store32(countAt, 0);
        error = CallIndirect(ctx, base, read, contents, number, stream, 256 - changeCount, changes + changeCount * 92, countAt, read);
        changeCount = Load32(countAt) + changeCount;
    }
    Store32(firstOfKind + 12, changeCount);

    // If all of it was good, do what they say
    if (error == 0 && Load32(stream + 16) != kIsBroken)
    {
        for (uint32_t kind = 0; kind < 3; ++kind)
        {
            const uint32_t end = Load32(firstOfKind + kind * 4 + 4), contents = Contents(kind);
            for (uint32_t change = Load32(firstOfKind + kind * 4); int32_t(change) < int32_t(end); ++change)
                CallMethod(ctx, base, contents, 24, changes + change * 92);
        }
    }

    // Then give back all the memory that came with them
    for (uint32_t change = 0; int32_t(change) < int32_t(changeCount); ++change)
    {
        const uint32_t blockCountAt = changes + change * 92 + 24;
        for (uint32_t index = 0; int32_t(index) < int32_t(Load32(blockCountAt)); ++index)
        {
            const uint32_t blockAt = blockCountAt + 8 + index * 8;
            if (Load32(blockAt) == 0)
                continue;
            // Two kinds of blocks hold something themselves: 11 a block of the simulation, 12 something of the list in slot 384
            const bool isBroken = Load32(stream + 16) == kIsBroken;
            if (!isBroken)
            {
                const uint32_t kindOfBlock = SignedShort(blockAt - 2);
                if (kindOfBlock == 11)
                    Call(ctx, base, simulation_queue_free_block, Load32(kSimulationWorld), Load32(Load32(blockAt)));
                else if (kindOfBlock == 12)
                    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), Load32(Load32(blockAt)));
            }
            // (The original asks for the size of the block, but does nothing with it)
            const uint32_t block = Load32(blockAt), sizeAt = frame.Address(isBroken ? 0 : 4);
            const uint32_t allocator = Load32(Load32(kNetworkHeap));
            if (!True(CallMethod(ctx, base, allocator, 4, block, sizeAt)))
                Store32(sizeAt, kNone);
            const uint32_t heap = Load32(kNetworkHeap), allocatorNow = Load32(heap);
            CallMethod(ctx, base, allocatorNow, 0, block, kNone);
            if (block != 0)
                Store32(heap + 4, Load32(heap + 4) - 1);
            Store32(blockAt, 0);
        }
    }
    return error;
})

// Sorts entries of 16 bytes, the ones with the highest number first (quicksort of the C runtime, for a fixed size).
//   In:  r3 entries
//        r4 entryCount
H3_REPLACE_INT(82419B28, sort_by_worth, {
    constexpr uint32_t kSize = 16;
    const uint32_t entryCount = ctx.r4.u32, entries = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    if (entryCount < 2)
        return entries;
    const auto Worth = [&](uint32_t entry) { return int32_t(Load32(entry)); };
    const auto Swap = [&](uint32_t one, uint32_t other) {
        const uint64_t low = Load64(one), high = Load64(one + 8);
        Store64(one, Load64(other));
        Store64(one + 8, Load64(other + 8));
        Store64(other, low);
        Store64(other + 8, high);
    };

    // Parts of the list that still have to be sorted. The shorter one of two parts is always sorted first, so there are never many
    struct Part
    {
        uint32_t first, last;
    };
    Part waiting[32];
    uint32_t waitingCount = 0;
    uint32_t first = entries, last = entries + (entryCount - 1) * kSize;
    while (true)
    {
        const uint32_t count = uint32_t(int32_t(last - first) >> 4) + 1;
        if (count <= 8)
        {
            // A short part: bring the smallest one of the rest to its end, again and again
            for (uint32_t end = last; end > first; end -= kSize)
            {
                uint32_t smallest = first;
                for (uint32_t other = first + kSize; other <= end; other += kSize)
                    smallest = Worth(other) < Worth(smallest) ? other : smallest;
                Swap(smallest, end);
            }
        }
        else
        {
            // A longer part: the entry in the middle comes to the front, and the others are compared with it
            Swap(first + count / 2 * kSize, first);
            uint32_t left = first, right = last + kSize;
            while (true)
            {
                // From the left, look for one that must go to the right, and from the right for one that must go to the left
                do
                    left += kSize;
                while (left <= last && Worth(left) >= Worth(first));
                do
                    right -= kSize;
                while (right > first && Worth(first) >= Worth(right));
                // They have met
                if (right < left)
                    break;
                Swap(left, right);
            }
            // The entry from the middle comes between the two parts
            Swap(first, right);
            const bool hasLeftPart = first + kSize < right, hasRightPart = left < last;
            // The longer part waits, the shorter one is sorted at once
            if (int32_t(right - first - kSize) >= int32_t(last - left))
            {
                if (hasLeftPart)
                    waiting[waitingCount++] = { first, right - kSize };
                if (hasRightPart)
                {
                    first = left;
                    continue;
                }
            }
            else
            {
                if (hasRightPart)
                    waiting[waitingCount++] = { left, last };
                if (hasLeftPart)
                {
                    last = right - kSize;
                    continue;
                }
            }
        }
        // No part is left (the answer is only left over: a place in the function's own part of the stack)
        if (waitingCount == 0)
            return frame.Address(0) - 4;
        --waitingCount;
        first = waiting[waitingCount].first;
        last = waiting[waitingCount].last;
    }
})

// Unpacks the events in a packet: the kind of each, two things it is about, and what it says.
//   In:  r3 receiver
//        r5 reader
//        r6 mostEvents
//        r7 events: goes here, 92 bytes each
//        r8 eventCountAt: goes here
//   Out: r3 = 0 if it is good
H3_REPLACE_INT(8241A350, event_receiver_read, {
    const uint32_t eventCountAt = ctx.r8.u32, events = ctx.r7.u32, mostEvents = ctx.r6.u32, stream = ctx.r5.u32, receiver = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Something went wrong before
    if (Load8(receiver + 9) != 0)
    {
        Store32(eventCountAt, 0);
        return 2;
    }
    const uint32_t blockCountAt = frame.Address(0), things = frame.Address(8), blocks = frame.Address(16);
    const auto ReadYesNo = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    uint32_t count = 0, state = 0;
    // Before each event a bit says that there is one
    while (ReadYesNo())
    {
        // Too many, or a kind that doesn't exist: the packet is bad
        const uint32_t kindOfEvent = int32_t(count) < int32_t(mostEvents) ? Read(6) : kNone;
        if (kindOfEvent > 63)
        {
            state = 3;
            break;
        }
        // The two shared things that it is about: a bit for each, whether there is one, then its place and its version
        Store32(blockCountAt, 0);
        for (uint32_t index = 0; index < 2; ++index)
        {
            uint32_t thing = kNone;
            if (ReadYesNo())
            {
                const uint32_t place = Read(10), version = Read(4);
                thing = version << 28 | place;
            }
            Store32(things + index * 4, thing);
        }
        // What it says: blocks of memory, 8 bytes for each: {size, kind, address}
        state = Call(ctx, base, event_read_bytes, Load32(Load32(receiver + 24) + 4), kindOfEvent, things, 1u, blockCountAt, blocks, stream);
        if (state != 0)
            break;
        // Put it into the list: {its kind, +4 -1, +8 the two things, +24 how many blocks, +28 the blocks}
        const uint32_t event = events + count * 92, blockCount = Load32(blockCountAt);
        Store32(event + 4, kNone);
        Store32(event, kindOfEvent);
        Store32(event + 24, blockCount);
        if (int32_t(blockCount) > 0)
            Call(ctx, base, memory_copy, event + 28, blocks, blockCount * 8);
        Store64(event + 8, Load64(things));
        count = count + 1;
    }
    Store32(eventCountAt, count);
    return state;
})
