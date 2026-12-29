// What the leader of a group may choose for the next match, requests to change the map or end the match, and the files of a user that go
// to the server and come from it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/bit_streams.h"
#include "game/game_state_layout.h"
#include "game/open_sessions.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A39F0, game_tick);
H3_GAME_FUNCTION(820A86B0, players_note_none_is_new);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EEE0, async_task_change_priority);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821AD9E0, file_rename);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821B8CA0, game_set_simulation_kind);
H3_GAME_FUNCTION(821B9010, game_won);
H3_GAME_FUNCTION(821BED70, language_get_own_short_name);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821C2158, memory_lock_try_one_second);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821E4F80, write_buffer_flush);
H3_GAME_FUNCTION(821EBF98, data_stream_begin);
H3_GAME_FUNCTION(821EC090, zlib_pack_or_unpack);
H3_GAME_FUNCTION(821EC2E8, data_initialize);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(822113D0, text_append_print_1024);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(822281D0, stored_work_is_running);
H3_GAME_FUNCTION(82281BE8, text16_copy_16);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(82397FA0, deflate_end);
H3_GAME_FUNCTION(823A1398, network_address_get_text);
H3_GAME_FUNCTION(823A2C68, session_leave_if_state_allows);
H3_GAME_FUNCTION(823A3070, server_get_for_job);
H3_GAME_FUNCTION(823A3490, server_connection_mark_used);
H3_GAME_FUNCTION(823A3530, server_connection_end);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823B0ED8, session_is_led_by_this_console);
H3_GAME_FUNCTION(823B5898, map_choice_set_or_ask);
H3_GAME_FUNCTION(823B5930, number_choice_set_or_ask);
H3_GAME_FUNCTION(823B59C0, short_choice_set_or_ask);
H3_GAME_FUNCTION(823B5BF0, session_part_set_number);
H3_GAME_FUNCTION(823B6E90, file_reference_get_short_name);
H3_GAME_FUNCTION(823B7D10, transfers_prepare_work);
H3_GAME_FUNCTION(823B7DC0, upload_file_make_reference);
H3_GAME_FUNCTION(823B7E20, transfers_begin_compressing);
H3_GAME_FUNCTION(823B7F30, transfers_begin_uploading);
H3_GAME_FUNCTION(823B8038, transfers_begin_downloading);
H3_GAME_FUNCTION(823B8168, transfers_begin_decompressing);
H3_GAME_FUNCTION(823BB3A0, file_transfers_take_new_list);
H3_GAME_FUNCTION(823BB528, file_list_note_change);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(823BB960, file_share_read_catalogue);
H3_GAME_FUNCTION(823BC338, file_read_header);
H3_GAME_FUNCTION(823BC3A8, file_write_header);
H3_GAME_FUNCTION(823BC440, transfer_file_read_facts);
H3_GAME_FUNCTION(823BC5C8, user_find_by_player_number);
H3_GAME_FUNCTION(823BC670, file_copy_end);
H3_GAME_FUNCTION(823BC748, file_writer_finish);
H3_GAME_FUNCTION(823BC810, text_print_48);
H3_GAME_FUNCTION(823BC878, text_print_17);
H3_GAME_FUNCTION(823BC8E0, server_text_get);
H3_GAME_FUNCTION(823BD380, simulation_get_ticks_to_play);
H3_GAME_FUNCTION(823BEE08, network_state_send_to_first);
H3_GAME_FUNCTION(823BFA48, simulation_begin_match_again);
H3_GAME_FUNCTION(823BFE40, simulation_queue_make_room);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823C38B8, text_reader_skip_slot);
H3_GAME_FUNCTION(823C39A8, text_reader_get_number);
H3_GAME_FUNCTION(823C3AC8, text_reader_get_unsigned_number);
H3_GAME_FUNCTION(823C3BF0, text_reader_get_long_number);
H3_GAME_FUNCTION(823C3D10, text_reader_get_wide_text);
H3_GAME_FUNCTION(823C3E78, text_reader_get_text);
H3_GAME_FUNCTION(823CF700, session_become_only_host);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823DA388, connection_update_address);
H3_GAME_FUNCTION(823DA470, connection_update_channel);
H3_GAME_FUNCTION(823DAF28, connection_update_beginning);
H3_GAME_FUNCTION(82406198, server_request_init);
H3_GAME_FUNCTION(824063F0, server_queue_add_file);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(82406590, server_queue_read_file);
H3_GAME_FUNCTION(82408A28, http_stream_open);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(82408BD8, http_stream_update);
H3_GAME_FUNCTION(8240EB58, tag_write_to_message);
H3_GAME_FUNCTION(824116C0, countdown_set_or_ask);
H3_GAME_FUNCTION(82417E48, channel_open);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(82418658, channel_dispose);
H3_GAME_FUNCTION(8257EBE0, page_memory_new);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    namespace world_kinds = h3::native::simulation_world;
    namespace vars = h3::native::vars;  // this file has its own kConnectionChannels, so the names that it needs are taken one by one
    using vars::kCacheMemory, vars::kChannelSettings, vars::kChannelStates, vars::kChannelStatesSecond, vars::kConnectionOpen,
        vars::kFileShareIsKnown, vars::kFileShareIsOld, vars::kGuideIsOpen, vars::kHasStorage, vars::kLifeCycle, vars::kLockDepths,
        vars::kLockObjects, vars::kMainWishLeave, vars::kMainWishRestart, vars::kMainWishRestartKind, vars::kMainWishRevert,
        vars::kNetworkCanBeUsed, vars::kNetworkConnections, vars::kNetworkHasBegun, vars::kNetworkHeap, vars::kNetworkLinks,
        vars::kNetworkMemoryHighest, vars::kNetworkMemoryLowest, vars::kNetworkMemoryUsed, vars::kNetworkMessageGates,
        vars::kNetworkMessageHandler, vars::kNetworkMessageTypes, vars::kNetworkObservers, vars::kNetworkSessions, vars::kNetworkSpareMemory,
        vars::kNetworkValueTypes, vars::kOwnUserTeam, vars::kPartySession, vars::kServerConnections, vars::kSessionObjects,
        vars::kSessionObjectsEnd, vars::kSimulationIsEnding, vars::kSimulationRoundIsOver, vars::kSimulationViews, vars::kSimulationWorld,
        vars::kStoredFiles, vars::kThirdSession, vars::kWebQueue;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    namespace game_events = h3::native::game_events;
    namespace simulation = h3::native::simulation;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::game::open_sessions::OpenSession;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kQueueFolder = 0x82044BFC;  // the text "cache1:\upload_queue": the folder for files on their way
    constexpr uint32_t kQueueFileName = 0x82044C14;  // how such a file's path is put together: folder, name, ending
    constexpr uint32_t kQueued = 0x82044C20;  // the endings: it waits
    constexpr uint32_t kCompressing = 0x82044C28;  // it is being packed
    constexpr uint32_t kUploading = 0x82044C34;  // a part of it was sent
    constexpr uint32_t kCompressed = 0x82044C40;  // packed
    constexpr uint32_t kDownloading = 0x82044C4C;  // a part of it was fetched
    constexpr uint32_t kDownloaded = 0x82044C58;  // fetched
    constexpr uint32_t kIsServiceThere = 0x828086B6;  // (byte) 1 while the console is connected to the online service
    constexpr uint32_t kSpareSize = 0x8280879C;  // in it: how much memory the shared things may use
    constexpr uint32_t kSpareMemory = 0x828087A4;  // in it: where that memory is
    constexpr uint32_t kLockCount = 0x82949F10;  // how often a lock is held
    constexpr uint32_t kLock = 0x82949F14;  // that lock
    constexpr uint32_t kLeavesWithOthers = 0x82F28460;  // (byte) 1 if others would be left alone
    constexpr uint32_t kConnectionChannels = 0x82F29EA0;  // the 32 connections, 4328 bytes each

    // Sets a number that all of the group share. The host does it at once. Others note it as their wish (bit 1 of +40, the number at +48), which goes
    // to the
    // host with the next message.
    //   setting {functions, .., +40 bits, .., +48 the wish}; numberAt: where the number stands in memory
    // Gives 1 if it was set or asked for
    uint32_t SetOrAskFor(PPCContext& ctx, uint8_t* base, uint32_t setting, uint32_t number, uint32_t numberAt)
    {
        constexpr uint32_t kIsWished = 2, kAsk = 4;
        if (True(Call(ctx, base, session_is_established_host, setting)))
            return Call(ctx, base, session_part_set_number, setting, numberAt);
        if (!True(Call(ctx, base, setting_may_be_asked_for, setting)))
            return 0;
        Store32(setting + 48, number);
        Store32(setting + 40, Load32(setting + 40) | kIsWished);
        CallIndirect(ctx, base, Load32(Load32(setting) + kAsk), setting);
        return 1;
    }

    // Stops the countdown to the start of the match, because somebody may not agree with what has changed. Gives 1 if it worked
    uint32_t StopCountdown(PPCContext& ctx, uint8_t* base, uint32_t session)
    {
        return True(Call(ctx, base, countdown_set_or_ask, session + 0x65784, 0u, 0u, 0u, 0u)) ? 1 : 0;
    }

        // Is it only repeated here what others decide: from a film, or from a host whose steps this console follows? Then it has nothing to tell
        // them.
            struct Follows
        {
            bool isTrue;
            uint32_t left;
        };
        Follows OnlyRepeats(PPCContext& ctx, uint8_t* base)
        {
            const uint32_t isPlayback = Call(ctx, base, game_is_playback);
            const uint32_t kind = TlsSlot(ctx, kGame) + 20;  // (byte) how this console takes part, see types/simulation_kinds.h
            return { True(isPlayback) || Load8(kind) == simulation::kSynchronousClient, isPlayback };
        }

        // Ends a message that is packed bit by bit, and puts it into the row of things that all consoles do at the same time. Nothing happens if it
        // didn't fit into its room, or if the row is full.
        //   kind: what it is about, 6 to 11; stream: what it was packed with; packed: the bytes; entryAt: 4 bytes that are free
        uint32_t PutIntoRow(PPCContext& ctx, uint8_t* base, uint32_t kind, uint32_t stream, uint32_t packed, uint32_t entryAt)
        {
            constexpr uint32_t kBitsWritten = 24, kBitsWaiting = 40;  // of the stream
            Call(ctx, base, bitstream_write_finish, stream);
            if (h3::native::cseries::bit_streams::IsBroken(stream))
                return stream;
            const uint32_t bytes = uint32_t(int32_t(Load32(stream + kBitsWritten) + Load32(stream + kBitsWaiting) + 7) / 8);
            // Find a place in the row, copy it there, and let the row take it
            const uint32_t simulation = Load32(kSimulationWorld);
            Store32(entryAt, 0);
            const uint32_t room = Call(ctx, base, simulation_queue_make_room, simulation, kind, bytes, entryAt), entry = Load32(entryAt);
            if (entry == 0)
                return room;
            Call(ctx, base, memory_copy, Load32(entry + 12), packed, bytes);
            Call(ctx, base, simulation_queue_add, simulation, entry);
            return simulation;
        }
}

// Forgets for all shared things what stands for them at the other consoles, when the match is over.
// (name unconfirmed)
H3_REPLACE_INT(823AF058, entities_forget_shared, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kNetworkEntities));
    const auto NextThing = [&]
    {
        const uint32_t thing = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), thing);
        return thing;
    };
    // Go through all entries of the table that are in use. +4 is what the other consoles call the thing
    for (uint32_t thing = NextThing(); thing != 0; thing = NextThing())
        Store32(thing + 4, kNone);
    return 0;
})

// Tells all consoles something about the match itself, such as that it is over: it goes into the same row as what the players do, so
// that all of them do it at the same time.
//   In:  r3 step: what is to happen, see game_events in types/simulation_kinds.h
H3_REPLACE_INT(823AF2C0, simulation_queue_add_game_event, {
    const uint32_t step = ctx.r3.u32;
    constexpr uint32_t kPackedBytes = 128, kStepBits = 4, kKind = 6;
    GuestFrame frame(ctx, base, 336);
    if (const Follows follows = OnlyRepeats(ctx, base); follows.isTrue)
        return follows.left;
    // The message is only the number of the step
    const uint32_t entryAt = frame.Address(0), stream = frame.Address(16), packed = frame.Address(176);
    Call(ctx, base, bitstream_initialize, stream, packed, kPackedBytes);
    Call(ctx, base, bit_stream_start, stream, 1u);
    Call(ctx, base, bitstream_write_bits, stream, step, kStepBits);
    return PutIntoRow(ctx, base, kKind, stream, packed, entryAt);
})

// Does what was sent about the match itself: another match, the end, a new round, a new part of the level.
//   In:  r3 entry: +8 how many bytes, +12 the bytes
H3_REPLACE_INT(823AF420, simulation_handle_step, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kBeginToRead = 3, kCampaign = 1;
    // Read what was sent bit by bit. Its first 4 bits say what to do
    const uint32_t size = Load32(entry + 8), bytes = Load32(entry + 12), stream = frame.Address(0);
    Store32(stream, bytes);
    Store32(stream + 4, bytes + size);
    Store32(stream + 8, size);
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, kBeginToRead);
    const uint32_t step = Call(ctx, base, bitstream_read_bits, stream, 4u);
    // Did the message end too early?
    if (IsBroken(stream))
        return step;
    switch (step)
    {
    case game_events::kMatchGoesOn:
        return Call(ctx, base, simulation_begin_match_again);
    case game_events::kBecomeHost:
        return Call(ctx, base, game_set_simulation_kind, simulation::kHost);
    case game_events::kGameIsWon:
        return Call(ctx, base, game_won);
    case game_events::kRevert:
        Store8(kMainWishRevert, 1);
        return step;
    case game_events::kRestart:
        Store8(kMainWishRestart, 1);
        Store8(kMainWishRestartKind, 0);
        return step;
    case game_events::kLeave:
        if (Load8(kSimulationRoundIsOver) == 0)
        {
            Store8(kSimulationRoundIsOver, 1);
            Store8(kMainWishLeave, 1);
        }
        return step;
    case game_events::kWorldIsReady:
    {
        // The shared world was begun anew: whoever waits for it gets all of it
        uint32_t last = Call(ctx, base, game_is_playback);
        if (!True(last))
        {
            const uint32_t world = Load32(kSimulationWorld), kind = Load32(world + 8);
            last = world;
            // A console that only follows a host waits for the state of the world
            if (kind == world_kinds::kSynchronousClient || kind == world_kinds::kFilmClient || kind == world_kinds::kDistributedClient)
                last = Call(ctx, base, network_state_send_to_first, world, 1u);
        }
        Store8(kSimulationIsEnding, 0);
        return last;
    }
    case game_events::kWorldIsEnding:
        // The world is taken apart now, so nothing more is sent from it
        Store8(kSimulationIsEnding, 1);
        return step;
    case game_events::kNobodyIsNew:
    {
        if (Load32(TlsSlot(ctx, kGame) + 16) != kCampaign)
            return step;
        const uint32_t hasSeveralPlayers = Call(ctx, base, game_has_several_coop_players);
        return True(hasSeveralPlayers) ? Call(ctx, base, players_note_none_is_new) : hasSeveralPlayers;
    }
    default:
        return step;
    }
})

// Puts into the row of all consoles that the match begins.
// (name unconfirmed)
H3_REPLACE_INT(823AF6A8, simulation_queue_add_begin, {
    constexpr uint32_t kPackedBytes = 128, kKind = 7;
    GuestFrame frame(ctx, base, 336);
    if (const Follows follows = OnlyRepeats(ctx, base); follows.isTrue)
        return follows.left;
    // The message is one bit, 0: that it is sent at all says everything
    const uint32_t entryAt = frame.Address(0), stream = frame.Address(16), packed = frame.Address(176);
    Call(ctx, base, bitstream_initialize, stream, packed, kPackedBytes);
    Call(ctx, base, bit_stream_start, stream, 1u);
    Call(ctx, base, bitstream_write_bits, stream, 0u, 1u);
    return PutIntoRow(ctx, base, kKind, stream, packed, entryAt);
})

// Puts a change of the map by a player (Forge) into the row of all consoles, so that all of them do it at the same time.
//   In:  r3 change: +0 which kind (below), +4 the kind of object, +8 the object, +12 the player, +16 an angle, +20 the smallest and +21 the
//                   largest number, +24 the place, +36 the kind of game, +40 the settings
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(823AFE30, simulation_queue_add_forge_change, {
    constexpr uint32_t kTextObjectDefinitionIndex = 0x82044814;
    constexpr uint32_t kMakeObject = 0, kDeleteObject = 1, kChangeBody = 2, kTakeObject = 3, kLetGo = 4, kSetSettings = 5, kSetCount = 6,
        kSetKindOfGame = 7;
    constexpr uint32_t kChangeOfMap = 11;
    const uint32_t change = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t queueEntry = frame.Address(0), stream = frame.Address(16), packed = frame.Address(176);
    // A console that only repeats what the others did doesn't send anything
    if (const Follows follows = OnlyRepeats(ctx, base); follows.isTrue)
        return follows.left;

    // Pack it into a buffer of 128 bytes: first which kind it is
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WritePlayer = [&] { Write(Load32(change + 12) + 1, 5); };
    const auto WriteKindOfObject = [&] { Call(ctx, base, tag_write_to_message, kTextObjectDefinitionIndex, stream, Load32(change + 4)); };
    Call(ctx, base, bitstream_initialize, stream, packed, 128u);
    Call(ctx, base, bit_stream_start, stream, 1u);
    Write(Load32(change), 4);
    const uint32_t kind = Load32(change);
    // What follows depends on the kind. The numbers behind the values say how many bits each of them gets
    switch (kind)
    {
    case kMakeObject:
        WritePlayer();
        WriteKindOfObject();
        Call(ctx, base, bitstream_write_point, stream, change + 24, 16u, 0u, 0u);
        break;
    // Which object, by its number
    case kDeleteObject:
    case kTakeObject:
        WritePlayer();
        Write(Load32(change + 8), 32);
        break;
    case kChangeBody:
        WritePlayer();
        break;
    case kLetGo:
    {
        Write(Load32(change + 8), 32);
        // The angle, between 0 and 1, in 8 bits
        ctx.f1.f64 = Real(change + 16);
        ctx.f2.f64 = Real(kZero);
        ctx.f3.f64 = Real(kOne);
        const uint32_t angle = Call(ctx, base, real_quantize, stream, 0u, 0u, 8u, 0u, 0u);
        Write(angle, 8);
        Store32(frame.Address(64), Load32(frame.Address(64)) + 8);
        break;
    }
    // The lower 16 bits of the object's number, then its settings, byte by byte
    case kSetSettings:
        WritePlayer();
        Write(Load32(change + 8), 16);
        Write(Load16(change + 40), 16);
        Write(Load8(change + 45), 8);
        Write(Load8(change + 44), 8);
        Write(Load8(change + 43), 8);
        Write(Load8(change + 42), 8);
        Write(Signed8(Load8(change + 46)), 8);
        Write(Signed8(Load8(change + 47)), 8);
        Call(ctx, base, bitstream_write_memory, stream, change + 48, 128u);
        break;
    case kSetCount:
        WritePlayer();
        WriteKindOfObject();
        Write(Load8(change + 21), 8);
        Write(Load8(change + 20), 8);
        break;
    case kSetKindOfGame:
        WritePlayer();
        Write(Load32(change + 36), 32);
        break;
    }
    // Into the row it goes, as a change of the map
    return PutIntoRow(ctx, base, kChangeOfMap, stream, packed, queueEntry);
})

// Puts a list of the new shared things into the row of all consoles.
//   In:  r3 bits: one bit for each thing, 256 bytes
// (name unconfirmed)
H3_REPLACE_INT(823B0658, simulation_queue_add_new_things, {
    const uint32_t bits = ctx.r3.u32;
    constexpr uint32_t kPackedBytes = 1024, kWords = 64, kKind = 10;
    GuestFrame frame(ctx, base, 1232);
    if (const Follows follows = OnlyRepeats(ctx, base); follows.isTrue)
        return follows.left;
    // The message is that list: 2,048 bits, one for each shared thing
    const uint32_t entryAt = frame.Address(0), stream = frame.Address(16), packed = frame.Address(176);
    Call(ctx, base, bitstream_initialize, stream, packed, kPackedBytes);
    Call(ctx, base, bit_stream_start, stream, 1u);
    for (uint32_t i = 0; i < kWords; ++i)
        Call(ctx, base, bitstream_write_bits, stream, Load32(bits + i * 4), 32u);
    return PutIntoRow(ctx, base, kKind, stream, packed, entryAt);
})

// Lets the group play a level of the campaign, from a certain place of it, and with some settings.
//   In:  r3 campaign: the number of the campaign
//        r4 mapNumber: the number of the map
//        r5 fileName: the level's file
//        r6 beginning: at which part of the level it begins ("insertion point")
//        r7 settings: 120 bytes
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(823B0FA0, lobby_choose_level_of_campaign, {
    const uint32_t campaign = ctx.r3.u32, mapNumber = ctx.r4.u32, fileName = ctx.r5.u32, beginning = ctx.r6.u32, settings = ctx.r7.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 320);
    Store16(home + 46, beginning);
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return 0;
    // Is the group ready?
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return 0;
    // Only its leader may do that
    if (Load32(session + 40) == kNone || Load32(session + 44) != Load32(session + 19092))
        return 1;
    // The setting "map" has 256 bytes: {campaign, map, the file's name (128 letters), +136 the settings}
    const uint32_t choice = frame.Address(0);
    Call(ctx, base, memory_fill, choice, 0u, 256u);
    Store32(choice, campaign);
    Store32(choice + 4, mapNumber);
    Call(ctx, base, memory_copy, choice + 136, settings, 120u);
    Call(ctx, base, csstrncpy, choice + 8, fileName, 128u);
    Store8(choice + 135, 0);
    if (!True(Call(ctx, base, map_choice_set_or_ask, session + 0x5008, choice)))
        return 0;
    Call(ctx, base, short_choice_set_or_ask, session + 0x7A24, home + 46);
    return 1;
})

// Sets a number that all of the group share, if this console leads it.
//   In:  r3 number
//   Out: r3 = 1 if it was set or asked for
// (name unconfirmed)
H3_REPLACE_INT(823B10E0, lobby_choose_difficulty_value, {
    const uint32_t number = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, number);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    return SetOrAskFor(ctx, base, OpenSession(kPartySession) + 0x7AB4, number, home + 20);
})

// Sets the difficulty of the campaign for the whole group, and stops the countdown to the start, because somebody may not agree with it.
//   In:  r3 difficulty: 0 easy, 1 normal, 2 heroic, 3 legendary
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823B19E8, lobby_set_difficulty, {
    const uint32_t difficulty = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store32(home + 20, difficulty);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    const uint32_t isSet = SetOrAskFor(ctx, base, session + 0x7958, difficulty, home + 20);
    return True(isSet) ? StopCountdown(ctx, base, session) : 0;
})

// Switches the gold skulls of the campaign on and off for the whole group, and stops the countdown to the start, because somebody may not agree.
//   In:  r3 skulls: one bit for each
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823B1B00, lobby_set_gold_skulls, {
    const uint32_t number = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store32(home + 20, number);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    const uint32_t isSet = Call(ctx, base, number_choice_set_or_ask, session + 0x798C, home + 20);
    return True(isSet) ? StopCountdown(ctx, base, session) : 0;
})

// Switches the silver skulls of the campaign on and off for the whole group, and stops the countdown to the start.
//   In:  r3 skulls: one bit for each
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823B1BD8, lobby_set_silver_skulls, {
    const uint32_t number = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store32(home + 20, number);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    const uint32_t isSet = Call(ctx, base, number_choice_set_or_ask, session + 0x79C0, home + 20);
    return True(isSet) ? StopCountdown(ctx, base, session) : 0;
})

// Sets how points are counted in the campaign, for the whole group, and stops the countdown to the start.
//   In:  r3 scoring: not at all, for the team, or for each player
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823B1CB0, lobby_set_scoring, {
    const uint32_t number = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store16(home + 22, number);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    const uint32_t isSet = Call(ctx, base, short_choice_set_or_ask, session + 0x79F4, home + 22);
    return True(isSet) ? StopCountdown(ctx, base, session) : 0;
})

// Sets from which place of a level the group begins, if this console leads it, and stops what the group was about to do.
//   In:  r3 beginning
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(823B1D88, lobby_set_beginning, {
    const uint32_t beginning = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store16(home + 22, beginning);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t session = OpenSession(kPartySession);
    const uint32_t isSet = Call(ctx, base, short_choice_set_or_ask, session + 0x7A24, home + 22);
    return True(isSet) ? StopCountdown(ctx, base, session) : 0;
})

// Sets what the group wants to do, if this console leads it.
//   In:  r3 kindOfLobby
//   Out: r3 = 1 if it was set or asked for
// (name unconfirmed)
H3_REPLACE_INT(823B1F10, lobby_set_kind, {
    const uint32_t kindOfLobby = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, kindOfLobby);
    // The leader only
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    return SetOrAskFor(ctx, base, OpenSession(kPartySession) + 0x66C7C, kindOfLobby, home + 20);
})

// Something has happened to the console's connection: leaves the groups that can't go on without it.
//   In:  r3 change: 0 the console's own menu opens, 1 it closes, 3 the network ends, 4 connected to the online service, 5 refused by it, 6 the
//        service is gone
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823B2788, network_connection_changed, {
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    enum : uint32_t { kMenuOpens = 0, kMenuCloses = 1, kNothing = 2, kNetworkEnds = 3, kIsConnected = 4, kIsRefused = 5, kServiceIsGone = 6 };
    enum : uint32_t { kInLocalNetwork = 1, kOverService = 2 };  // kinds of groups
    const uint32_t party = OpenSession(kPartySession), third = OpenSession(kThirdSession), kind = party != 0 ? Load32(party + 24) : kNone;
    if (change == kMenuOpens)
    {
        // Note for the menu whether others would be left alone if this player went away now
        const auto HasOthers = [&](uint32_t session) { return session != 0 && Load32(session + 40) != kNone && int32_t(Load32(session + 64)) > 1; };
        Store8(kLeavesWithOthers, HasOthers(party) || HasOthers(third) ? 1 : 0);
        return third;
    }
    if (change == kMenuCloses || change == kNothing)
        return third;
    Store8(kIsServiceThere, change == kIsConnected ? 1 : 0);
    if (change == kIsConnected)
        return third;
    // Which groups fall apart: without the network all of them, without the service those that need it
    bool fallsApart = kind == kOverService;
    if (change == kNetworkEnds)
        fallsApart = kind == kInLocalNetwork || kind == kOverService;
    else if (change == kIsRefused)
        fallsApart = fallsApart && Load8(kNetworkCanBeUsed) != 0 && Load8(kNetworkHasBegun) != 0;
    // Each console goes on alone, as the host of its own group
    if (fallsApart)
        Call(ctx, base, session_become_only_host, third != 0 ? third : party, third != 0 ? 1u : 0u);
    return Call(ctx, base, session_leave_if_state_allows);
})

// Gives the team in which a user of this console is, or wants to be.
//   In:  r3 user
//   Out: r3 = the team, or -1
H3_REPLACE_INT(823B2BA8, lobby_get_team_of_user, {
    const uint32_t user = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // 392 bytes for each user of this console. The team is there if the user has chosen one a moment ago
    const uint32_t ownTeam = Load32(kOwnUserTeam + user * 392);
    if (ownTeam != kNone)
        return ownTeam;
    // Otherwise as the group knows it, if there is one
    const uint32_t session = OpenSession(kPartySession);
    if (session == 0)
        return kNone;
    const uint32_t state = Load32(session + 424440);
    if (state < 4 || state >= 10)
        return kNone;
    // A console (280 bytes) has the player number of each of its users, and a player 312 bytes
    const uint32_t members = session + 32, console = Load32(session + 19092);
    const uint32_t player = Load32(members + 300 + console * 280 + user * 4);
    return player != kNone ? Load32(members + 4792 + player * 312) : kNone;
})

// Sets up a connection to another console: what is on its way in both directions, and what must be sent again.
//   In:  r3 connection: filled in here: {+20 the packets, +2420 the messages that must not be lost, +2520 what a packet can contain, +2572 the
//        state, 0 for "not in use", ..}
// (name unconfirmed)
H3_REPLACE_INT(823B5FA8, connection_construct, {
    constexpr uint32_t kPacketFunctions = 0x820448B8, kMessageFunctions = 0x820448D8, kContentFunctions = 0x820448F8;
    const uint32_t connection = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store32(home + 20, connection);
    const uint32_t packets = connection + 20;
    // Each part has its own functions. The copies of the addresses on the stack are the compiler's work
    Store32(frame.Address(20), packets);
    Store32(frame.Address(12), 128);
    Store32(connection + 20, kPacketFunctions);
    Store32(frame.Address(24), kMessageFunctions);
    Store32(frame.Address(36), kContentFunctions);
    const uint32_t reader = connection + 60;
    Store32(frame.Address(16), reader);
    const uint32_t made = Load32(home + 20);
    const uint32_t messages = connection + 2440;
    Store32(frame.Address(28), messages);
    const uint32_t pieces = connection + 2476;
    Store32(frame.Address(32), pieces);
    // Room for 128 bytes, which is what a head of a packet needs at most
    Store32(connection + 48, 128);
    // Every part begins empty: nothing is on the way
    Store32(connection + 52, 0);
    Store32(connection + 56, 0);
    Store8(connection + 32, 0);
    // Six streams for what comes and goes: how many bytes there is room for, and how many were used
    Store32(connection + 36, 128);
    Store32(connection + 76, 128);
    Store32(connection + 80, 0);
    Store32(connection + 84, 0);
    Store32(connection + 64, 128);
    Store8(connection + 60, 0);
    Store8(connection + 24, 0);
    Store32(connection + 28, 0);
    Store32(connection + 2420, kMessageFunctions);
    // Two more with 512 bytes
    Store32(connection + 2456, 512);
    Store32(connection + 2460, 0);
    Store32(connection + 2464, 0);
    Store8(connection + 2440, 0);
    Store32(connection + 2444, 512);
    Store32(connection + 2492, 512);
    Store32(connection + 2496, 0);
    Store32(connection + 2500, 0);
    Store8(connection + 2476, 0);
    Store32(connection + 2480, 512);
    Store8(connection + 2424, 0);
    Store32(connection + 2432, 0);
    Store32(connection + 2436, 0);
    Store8(made + 2524, 0);
    // From here on the connection itself: no state, no other console
    Store32(made + 2520, kContentFunctions);
    Store8(made + 2525, 0);
    Store32(made, 0);
    Store32(made + 8, 0);
    Store32(made + 12, 0);
    Store32(made + 2528, 0);
    // The numbers of what was sent last
    SetToZero(made + 2532, 24);
    Store32(made + 2556, 0);
    Store32(made + 2560, 0);
    Store32(made + 2572, 0);
    Store32(made + 2576, 0);
    Store8(made + 2668, 0);
    Store32(made + 2564, kNone);
    Store32(made + 2568, kNone);
    Store32(made + 2600, 0);
    Store32(made + 2604, 0);
    Store32(made + 2608, 0);
    Store32(made + 2612, 0);
    Store32(made + 2616, 0);
    Store32(made + 2628, 0);
    return made;
})

// Gives every part of the network its memory, and sets up all connections.
//   Out: r3 = always 1
H3_REPLACE_INT(823B67A0, network_memory_allocate, {
    GuestFrame frame(ctx, base, 336);
    constexpr uint32_t kTextSimulationView = 0x82044860, kMessageKinds = 0x82F29108, kNetworkSender = 0x82F29E6C, kNetworkSettings = 0x82F29E70;
    constexpr uint32_t kFirstConnection = 0x82F29EA0, kSessionsMemory = 0x82F4BDD8, kConnections = 32, kConnectionBytes = 4328, kViewsBytes = 2848;
    // Where each part lies
    Store32(kNetworkMessageTypes, kMessageKinds);
    Store32(kNetworkLinks, vars::kConnectionChannels);
    Store32(kNetworkObservers, kSessionObjects);
    Store32(kNetworkMessageGates, kConnectionOpen);
    Store32(kNetworkSessions, kSessionsMemory);
    Store32(kNetworkMessageHandler, vars::kMessageHandler);
    Store32(kNetworkValueTypes, kSessionObjectsEnd);
    Store32(kNetworkConnections, kChannelStates);
    Store32(kSpareSize, Load32(kNetworkSpareMemory));
    // Takes a piece of memory, and notes the lowest and the highest address that the network uses, and how much
    const auto TakeMemory = [&](uint32_t pointer, uint32_t bytes)
    {
        const uint32_t piece = Call(ctx, base, physical_memory_take_piece, 1u, 0u, bytes, 0u), end = piece + bytes,
            used = Load32(kNetworkMemoryUsed);
        Store32(pointer, piece);
        if (used == 0 || Load32(kNetworkMemoryLowest) > piece)
            Store32(kNetworkMemoryLowest, piece);
        if (used == 0 || Load32(kNetworkMemoryHighest) <= end)
            Store32(kNetworkMemoryHighest, end);
        Store32(kNetworkMemoryUsed, used + bytes);
    };
    // The views of the other consoles that take part: 15 at most, 184 bytes each. None so far
    TakeMemory(kSimulationViews, kViewsBytes);
    Call(ctx, base, data_initialize, Load32(kSimulationViews), kTextSimulationView, 15u, 184u, 0u, kCacheMemory);
    const uint32_t views = Load32(kSimulationViews);
    Store8(views + 41, 1);
    Call(ctx, base, piece_store_reset, views);
    // The heap of the network {its pages, +4 0, +8 (byte) 0, +12 ..} shares out the spare memory in pages
    TakeMemory(kSpareMemory, Load32(kSpareSize));
    const uint32_t heap = Call(ctx, base, RtlAllocateHeap, Call(ctx, base, library_global_get), 0u, 16u);
    if (heap != 0)
    {
        const uint32_t bytes = Load32(kSpareSize), memory = Load32(kSpareMemory);
        const uint32_t store = Call(ctx, base, RtlAllocateHeap, Call(ctx, base, library_global_get), 0u, 52u);
        const uint32_t pages = store != 0 ? Call(ctx, base, page_memory_new, store, memory, bytes, heap + 12) : 0;
        Store32(kNetworkHeap, heap);
        Store32(heap, pages);
        Store32(heap + 4, 0);
        Store8(heap + 8, 0);
    }
    else
        Store32(kNetworkHeap, 0);
    // A connection that has an address already is opened again
    for (uint32_t i = 0; i < kConnections; ++i)
    {
        const uint32_t connection = kFirstConnection + i * kConnectionBytes;
        if (Load32(connection + 2672) == 0)
            continue;
        // The address as text, for the log
        Call(ctx, base, network_address_get_text, connection + 2688, frame.Address(16), 256u, 0u, 0u);
        const uint32_t messageSettings = Load32(kChannelStatesSecond), settings = Load32(kNetworkSettings);
        const uint32_t sender = Load32(kNetworkSender), numbers = Load32(kChannelStates);
        Store32(frame.Address(4), kChannelSettings);
        Call(ctx, base, channel_open, connection, 0u, 0u, numbers, kChannelStates, sender, settings, messageSettings);
        Call(ctx, base, connection_update_address, kChannelStates, i);
        Call(ctx, base, connection_update_channel, kChannelStates, i);
        Call(ctx, base, connection_update_beginning, kChannelStates, i);
    }
    return 1;
})

// Closes all connections, and gives the memory of the network back.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823B6A30, network_memory_dispose, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kConnections = 32, kConnectionBytes = 4328, kIsOpenFrom = 3, kNotNeeded = 3;
    uint32_t last = ctx.r3.u32;
    for (uint32_t i = 0; i < kConnections; ++i)
    {
        // +2672 is 0 for a connection that isn't in use, and +2572 is how far its channel is open
        const uint32_t connection = kConnectionChannels + i * kConnectionBytes;
        if (Load32(connection + 2672) == 0)
            continue;
        if (int32_t(Load32(connection + 2572)) >= int32_t(kIsOpenFrom))
        {
            Call(ctx, base, channel_close, connection, uint32_t(kNotNeeded));
            Call(ctx, base, connection_update_channel, kChannelStates, i);
        }
        last = Call(ctx, base, channel_dispose, connection);
    }
    const uint32_t views = Load32(kSimulationViews);
    if (views != 0)
    {
        Store8(views + 41, 0);
        Store32(kSimulationViews, 0);
    }
    // What shared the things of the game
    const uint32_t replicator = Load32(kNetworkHeap);
    if (replicator != 0)
    {
        const uint32_t parts = Load32(replicator);
        if (parts != 0)
        {
            CallMethod(ctx, base, parts, 52, 1u);
            Store32(replicator, 0);
        }
        const uint32_t library = Call(ctx, base, library_global_get);
        last = Call(ctx, base, RtlFreeHeap, library, 0u, replicator);
        Store32(kNetworkHeap, 0);
    }
    // The memory itself belongs to the level's memory, which is given back as a whole. So it is only forgotten here
    if (Load32(kSpareMemory) != 0)
        Store32(kSpareMemory, 0);
    Store32(kNetworkMemoryUsed, 0);
    Store32(kNetworkMemoryLowest, 0);
    Store32(kNetworkMemoryHighest, 0);
    return last;
})

// Stops all work on the files of a user, and waits until it has ended.
//   In:  r3 transfers
H3_REPLACE_INT(823B70E8, transfers_dispose, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    const uint32_t transfers = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t last = transfers;
    // The file that is on its way
    if (Load32(transfers + 10592) != kNone)
    {
        Barrier();
        Exchange(base, transfers + 0x296C, 1u);
        Call(ctx, base, async_task_change_priority, Load32(transfers + 10592), 5u);
        const uint32_t isDone = transfers + 0x2964;
        const uint32_t waited = Call(ctx, base, wait_until_done, isDone, kNumberIsSet, 1u);
        Barrier();
        Exchange(base, isDone, kNone);
        last = waited;
    }
    // Putting one at the front
    if (Load32(transfers + 10612) != kNone)
        last = Call(ctx, base, wait_until_done, transfers + 0x2978, kNumberIsSet, 1u);
    // Deleting one
    if (Load32(transfers + 10620) != kNone)
        last = Call(ctx, base, wait_until_done, transfers + 0x2980, kNumberIsSet, 1u);
    Store8(transfers, 0);
    return last;
})

// Puts a file in front of all others that wait for being sent or fetched.
//   In:  r3 transfers
//        r4 fileName
H3_REPLACE_INT(823B7850, transfers_put_first, {
    constexpr uint32_t kNumberIsSet = 0x82084F90, kTransfersPutFirstWork = 0x823BAE68;
    const uint32_t transfers = ctx.r3.u32, fileName = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    // Waits for the one before
    if (Load32(transfers + 10612) != kNone)
    {
        Call(ctx, base, wait_until_done, transfers + 0x2978, kNumberIsSet, 1u);
        Store32(transfers + 10612, kNone);
    }
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Call(ctx, base, csstrncpy, frame.Address(0), fileName, 17u);
    const uint32_t highest = Load32(transfers + 12);
    Barrier();
    Barrier();
    const uint32_t highestAt = transfers + 12;
    // It gets a higher number than all others
    Exchange(base, highestAt, highest + 1);
    const uint32_t highestNow = Load32(transfers + 12);
    Barrier();
    Store32(frame.Address(20), highestNow);
    // The work itself is done in the background
    const uint32_t work = Call(ctx, base, file_work_add, 5u, frame.Address(0), 9u, kTransfersPutFirstWork, transfers + 0x2978, 1u);
    Store32(transfers + 10612, work);
    return work;
})

// Takes a file out of the row of those that are sent or fetched.
//   In:  r3 transfers
//        r4 fileName
H3_REPLACE_INT(823B7938, transfers_delete_file, {
    constexpr uint32_t kNumberIsSet = 0x82084F90, kTransfersDeleteFileWork = 0x823BAF28;
    const uint32_t transfers = ctx.r3.u32, fileName = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    // Stops what is under way
    if (Load32(transfers + 10592) != kNone)
    {
        Barrier();
        Exchange(base, transfers + 0x296C, 1u);
        Call(ctx, base, async_task_change_priority, Load32(transfers + 10592), 5u);
        Call(ctx, base, wait_until_done, transfers + 0x2964, kNumberIsSet, 1u);
        Store32(transfers + 10592, kNone);
    }
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Call(ctx, base, csstrncpy, frame.Address(0), fileName, 17u);
    // The work itself is done in the background
    const uint32_t work = Call(ctx, base, file_work_add, 5u, frame.Address(0), 9u, kTransfersDeleteFileWork, transfers + 0x2980, 1u);
    Store32(transfers + 10620, work);
    return work;
})

// Begins to read in the background which files wait for being sent or fetched.
//   In:  r3 transfers
H3_REPLACE_INT(823B7B30, transfers_begin_reading_queue, {
    constexpr uint32_t kTransfersReadQueueWork = 0x823B8260;
    const uint32_t transfers = ctx.r3.u32;
    GuestFrame frame(ctx, base, 352);
    const uint32_t files = transfers + 0x62E8;
    // Begin with everything 0
    Call(ctx, base, memory_fill, files, 0u, 5136u);
    Store32(transfers + 30440, 0);
    Store32(transfers + 30444, 0);
    Store32(transfers + 30448, 0);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    // Where all of it goes
    Store32(frame.Address(0), files);
    Store32(frame.Address(4), transfers + 0x76E8);
    Store32(frame.Address(12), transfers + 0x76EC);
    Store32(frame.Address(16), transfers + 0x76F0);
    const uint32_t progress = transfers + 0x2968;
    Store32(frame.Address(20), progress);
    const uint32_t mustStop = transfers + 0x296C;
    Store32(frame.Address(24), mustStop);
    Store32(frame.Address(8), 16);
    Barrier();
    const uint32_t isDone = transfers + 0x2964;
    Exchange(base, isDone, 0u);
    Barrier();
    Exchange(base, progress, 0u);
    Barrier();
    Exchange(base, mustStop, 0u);
    // Begins
    const uint32_t work = Call(ctx, base, file_work_add, 1u, frame.Address(0), 9u, kTransfersReadQueueWork, isDone, 1u);
    Store32(transfers + 10592, work);
    Store32(transfers + 4, 1);
    return work;
})

// Begins the next step for the first file that waits.
//   In:  r3 transfers: the files on their way: {.., +4 what is done now: 0 nothing, 2 packing, 3 sending, 4 fetching, 5 unpacking, +12 and +16 the
//        highest and the lowest place in the order, .., +25320 up to 16 files of 320 bytes, .., +30440 how many}
H3_REPLACE_INT(823B7C30, transfers_begin_next, {
    const uint32_t transfers = ctx.r3.u32;
    // The thread that does the work must see the new numbers, so they are written in a way that is safe between threads
    const uint32_t highest = Load32(transfers + 30444);
    Barrier();
    Exchange(base, transfers + 12, highest);
    const uint32_t lowest = Load32(transfers + 30448);
    Barrier();
    Exchange(base, transfers + 16, lowest);
    // Does any file wait? Then packs it, sends it, fetches it, or unpacks it
    if (int32_t(Load32(transfers + 30440)) > 0)
    {
        // +300 of the first file is how far it is: 1 waits, 2 is being packed, 3 packed, 4 sent in part, 5 to be fetched, 6 fetched in part,
        // 7 fetched
        const uint32_t stepOfFile = Load32(transfers + 25620);
        const uint32_t stepNumber = stepOfFile - 1;
        if (stepNumber == 0)
            return Call(ctx, base, transfers_begin_compressing, transfers, transfers + 0x62E8);
        if (stepNumber != 1)
        {
            if (stepNumber == 2)
                return Call(ctx, base, transfers_begin_uploading, transfers, transfers + 0x62E8, 0u);
            if (stepNumber == 3)
                return Call(ctx, base, transfers_begin_uploading, transfers, transfers + 0x62E8, 1u);
            if (stepNumber == 4)
                return Call(ctx, base, transfers_begin_downloading, transfers, transfers + 0x62E8, 0u);
            if (stepNumber != 5)
                return Call(ctx, base, transfers_begin_decompressing, transfers, transfers + 0x62E8);
            return Call(ctx, base, transfers_begin_downloading, transfers, transfers + 0x62E8, 1u);
        }
    }
    Store32(transfers + 4, 0);
    return transfers;
})

// Prepares the numbers for the work in the background: where it says how far it is, and how it can be stopped.
//   In:  r3 transfers: the files on their way
//        r4 work: filled in here, 88 bytes {the file that says what is to be done, +4 and +8 others, .., +16 and +20 numbers of open files,
//        +24 where it says how far it is, +28 where it is told to stop, ..}
H3_REPLACE_INT(823B7D10, transfers_prepare_work, {
    const uint32_t transfers = ctx.r3.u32, work = ctx.r4.u32;
    // Empty this part
    SetToZero(work, 40);
    // No file is open yet
    Store8(work + 12, 0);
    Store8(work + 13, 0);
    Store32(work + 20, kNone);
    Store32(work + 16, kNone);
    const uint32_t progress = transfers + 0x2968;
    Store32(work + 24, progress);
    const uint32_t mustStop = transfers + 0x296C;
    Store32(work + 28, mustStop);
    Store32(work + 36, transfers + 0x3E90);
    Store32(work + 32, transfers + 0x2970);
    Barrier();
    // Not done, 0 percent, and nobody wants it to stop
    Exchange(base, transfers + 0x2964, 0u);
    Barrier();
    Exchange(base, progress, 0u);
    Barrier();
    Exchange(base, mustStop, 0u);
    Store8(transfers + 10608, 0);
    return ctx.r3.u32;
})

// Begins to pack a file in the background before it is sent.
//   In:  r3 transfers: the files on their way
//        r4 the file, 320 bytes
H3_REPLACE_INT(823B7E20, transfers_begin_compressing, {
    constexpr uint32_t kTransfersCompressWork = 0x823B8768;
    const uint32_t transfers = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 656);
    Call(ctx, base, memory_copy, frame.Address(288), file, 320u);
    const uint32_t queuedFile = transfers + 0x62E8;
    // Begin with everything 0
    Call(ctx, base, memory_fill, queuedFile, 0u, 5136u);
    // The file that says what is to be done, and the packed one
    Call(ctx, base, upload_file_make_reference, queuedFile, frame.Address(288), kQueued);
    const uint32_t packedFile = transfers + 0x6508;
    Call(ctx, base, upload_file_make_reference, packedFile, frame.Address(288), kCompressing);
    Call(ctx, base, transfers_prepare_work, transfers, frame.Address(0));
    // Two pieces of memory for the packing, and a buffer of 4096 bytes for writing the packed file
    const uint32_t memory1 = Load32(transfers + 24);
    Store32(frame.Address(8), packedFile);
    Store32(frame.Address(0), queuedFile);
    Store32(frame.Address(60), memory1);
    const uint32_t memory2 = Load32(transfers + 28);
    const uint32_t writer = transfers + 0x52D8;
    Store32(frame.Address(80), writer);
    Store32(frame.Address(64), memory2);
    Store32(frame.Address(4), transfers + 0x63F8);
    Store32(frame.Address(48), kNone);
    Store32(frame.Address(52), kNone);
    Store32(frame.Address(56), kNone);
    Store32(frame.Address(68), transfers + 0x6658);
    Store32(frame.Address(72), transfers + 0x6618);
    Store32(frame.Address(76), transfers + 0x661C);
    Store32(transfers + 21208, packedFile);
    Store32(transfers + 21216, 4096);
    Store32(transfers + 21220, 0);
    Store32(transfers + 21212, transfers + 0x52E8);
    Store32(frame.Address(40), 0);
    // Begins
    const uint32_t work = Call(ctx, base, file_work_add, 1u, frame.Address(0), 9u, kTransfersCompressWork, transfers + 0x2964, 1u);
    Store32(transfers + 10592, work);
    Store32(transfers + 4, 2);
    return work;
})

// Begins to send a file to the server in the background.
//   In:  r3 transfers: the files on their way
//        r4 the file, 320 bytes
//        r5 isGoingOn: 1 if a part of it was sent before
H3_REPLACE_INT(823B7F30, transfers_begin_uploading, {
    constexpr uint32_t kTransfersUploadWork = 0x823B90B0;
    const uint32_t transfers = ctx.r3.u32, file = ctx.r4.u32, isGoingOn = ctx.r5.u32;
    GuestFrame frame(ctx, base, 656);
    Call(ctx, base, memory_copy, frame.Address(288), file, 320u);
    const uint32_t queuedFile = transfers + 0x62E8;
    // Begin with everything 0
    Call(ctx, base, memory_fill, queuedFile, 0u, 5136u);
    // The file that says what is to be done, and the packed one
    Call(ctx, base, upload_file_make_reference, queuedFile, frame.Address(288), kQueued);
    const uint32_t nameEnd = True(isGoingOn) ? kUploading : kCompressed;
    const uint32_t packedFile = transfers + 0x63F8;
    Call(ctx, base, upload_file_make_reference, packedFile, frame.Address(288), nameEnd);
    Call(ctx, base, transfers_prepare_work, transfers, frame.Address(0));
    Store32(frame.Address(0), queuedFile);
    Store32(frame.Address(4), packedFile);
    Store32(frame.Address(44), transfers + 32);
    Store32(frame.Address(48), transfers + 4224);
    Store32(frame.Address(56), 0);
    Store32(frame.Address(40), True(isGoingOn) ? 2 : 0);
    Store32(frame.Address(52), kNone);
    Store32(frame.Address(68), transfers + 0x6508);
    Store32(frame.Address(72), transfers + 0x6758);
    Store32(frame.Address(76), 256);
    // Begins
    const uint32_t work = Call(ctx, base, file_work_add, 1u, frame.Address(0), 9u, kTransfersUploadWork, transfers + 0x2964, 1u);
    Store32(transfers + 10592, work);
    Store32(transfers + 4, 3);
    return work;
})

// Begins to fetch a file from the server in the background.
//   In:  r3 transfers: the files on their way
//        r4 the file, 320 bytes
//        r5 isGoingOn: 1 if a part of it is there already
H3_REPLACE_INT(823B8038, transfers_begin_downloading, {
    const uint32_t transfers = ctx.r3.u32, file = ctx.r4.u32, isGoingOn = ctx.r5.u32;
    constexpr uint32_t kTransfersDownloadWork = 0x823B9B00;
    // in the transfers: the names of the two files, and what follows
    constexpr uint32_t kQueuedFile = 0x62E8, kFetchedFile = 0x63F8, kFilesSize = 5136;
    constexpr uint32_t kFileSize = 320, kBufferSize = 4096, kWorkOfThread = 1, kKindOfWork = 9, kDownloads = 4;
    GuestFrame frame(ctx, base, 656);
    const uint32_t work = frame.Address(0), ownFile = frame.Address(288);
    Call(ctx, base, memory_copy, ownFile, file, kFileSize);
    // The file that says what is to be done, and the one that is fetched
    const uint32_t queuedFile = transfers + kQueuedFile, fetchedFile = transfers + kFetchedFile;
    Call(ctx, base, memory_fill, queuedFile, 0u, kFilesSize);
    Call(ctx, base, upload_file_make_reference, queuedFile, ownFile, kQueued);
    Call(ctx, base, upload_file_make_reference, fetchedFile, ownFile, kDownloading);
    // What the work needs to know
    Call(ctx, base, transfers_prepare_work, transfers, work);
    Store32(work, queuedFile);
    Store32(work + 8, fetchedFile);
    Store32(work + 40, True(isGoingOn) ? 1 : 0);
    Store32(work + 44, transfers + 32);
    Store32(work + 48, transfers + 7760);
    Store32(work + 52, kNone);
    Store32(work + 56, 0);
    Store32(work + 72, transfers + 0x6508);
    Store32(work + 76, transfers + 0x6758);
    Store32(work + 80, transfers + 0x6858);  // a text with room for 256 letters
    Store32(work + 84, 256);
    Store32(work + 88, transfers + 0x52D8);
    Store32(work + 92, Call(ctx, base, system_milliseconds));
    // What comes is collected, and written to the file in pieces {the file, +4 where the bytes are, +8 how many fit, +12 how many there are, +16 the
    // bytes}
    const uint32_t writer = Load32(work + 88);
    Store32(writer, Load32(work + 8));
    Store32(writer + 4, writer + 16);
    Store32(writer + 8, kBufferSize);
    Store32(writer + 12, 0);
    // Begin
    const uint32_t number = Call(ctx, base, file_work_add, kWorkOfThread, work, kKindOfWork, kTransfersDownloadWork, transfers + 0x2964, 1u);
    Store32(transfers + 10592, number);
    Store32(transfers + 4, kDownloads);
    return number;
})

// Begins to unpack a file in the background that was fetched.
//   In:  r3 transfers: the files on their way
//        r4 the file, 320 bytes
H3_REPLACE_INT(823B8168, transfers_begin_decompressing, {
    constexpr uint32_t kTransfersDecompressWork = 0x823BA368;
    const uint32_t transfers = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 640);
    Call(ctx, base, memory_copy, frame.Address(288), file, 320u);
    const uint32_t queuedFile = transfers + 0x62E8;
    // Begin with everything 0
    Call(ctx, base, memory_fill, queuedFile, 0u, 5136u);
    // The file that says what is to be done, and the one that was fetched
    Call(ctx, base, upload_file_make_reference, queuedFile, frame.Address(288), kQueued);
    const uint32_t fetchedFile = transfers + 0x63F8;
    Call(ctx, base, upload_file_make_reference, fetchedFile, frame.Address(288), kDownloaded);
    Call(ctx, base, transfers_prepare_work, transfers, frame.Address(0));
    // Two pieces of memory for the unpacking
    const uint32_t memory1 = Load32(transfers + 24);
    Store32(frame.Address(0), queuedFile);
    Store32(frame.Address(4), fetchedFile);
    Store32(frame.Address(64), memory1);
    const uint32_t memory2 = Load32(transfers + 28);
    Store32(frame.Address(8), transfers + 0x6508);
    Store32(frame.Address(68), memory2);
    Store32(frame.Address(16), kNone);
    Store32(frame.Address(52), kNone);
    Store32(frame.Address(56), kNone);
    Store32(frame.Address(60), kNone);
    Store32(frame.Address(48), 0);
    Store32(frame.Address(44), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(72), transfers + 0x6658);
    Store32(frame.Address(76), transfers + 0x6618);
    Store32(frame.Address(80), transfers + 0x661C);
    // Begins
    const uint32_t work = Call(ctx, base, file_work_add, 1u, frame.Address(0), 9u, kTransfersDecompressWork, transfers + 0x2964, 1u);
    Store32(transfers + 10592, work);
    Store32(transfers + 4, 5);
    return work;
})

// Work in the background: reads which files wait for being sent or fetched, and deletes what is left over from others.
//   In:  r3 work: {the list of files, +4 how many, +8 how many there may be, +12 and +16 the highest and the lowest place in the order, +20 gets
//        1 when it is done}
//   Out: r3 = 1 if it is done
// (name unconfirmed)
H3_REPLACE_INT(823B8260, transfers_read_queue_work, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 3168);
    constexpr uint32_t kAllFiles = 0x8203BAF8, kTransfersCompare = 0x823BC708, kEntryBytes = 320, kNameBytes = 256;
    constexpr uint32_t kEnding = 8, kNameOnly = 4;  // which part of a file's path is asked for
    const uint32_t answerAt = frame.Address(0), lockAt = frame.Address(8), facts = frame.Address(16), file = frame.Address(48),
        folder = frame.Address(1088), search = frame.Address(1360);
    const auto Entry = [&](uint32_t index) { return Load32(work) + index * kEntryBytes; };
    const auto Count = [&] { return Load32(Load32(work + 4)); };
    const auto IsSame = [&](uint32_t one, uint32_t other) { return Call(ctx, base, game_strncmp, one, other, kNameBytes) == 0; };
    const auto NextFile = [&] { return True(Call(ctx, base, file_search_next, search, file, 0u)); };
    const auto GetName = [&](uint32_t which, uint32_t name, uint32_t room)
    {
        Call(ctx, base, file_reference_get_path, file, which, room);
        Call(ctx, base, csstrncpy, name, room, kNameBytes);
        Store8(name + kNameBytes - 1, 0);
    };
    // Only if nobody else uses the folder
    Store8(answerAt, 0);
    Call(ctx, base, memory_lock_try_one_second, lockAt, 0u, 0u, answerAt);
    const bool isLocked = Load8(answerAt) != 0;
    if (isLocked)
    {
        Call(ctx, base, file_reference_make, folder, kQueueFolder, 1u);
        Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
        while (NextFile() && int32_t(Count()) < int32_t(Load32(work + 8)))
        {
            const uint32_t ending = frame.Address(576);
            Store8(ending, 0);
            GetName(kEnding, ending, frame.Address(2272));
            // A file that was only packed in part is worth nothing
            if (IsSame(ending, kCompressing))
            {
                Call(ctx, base, file_delete, file);
                continue;
            }
            if (!IsSame(ending, kQueued))
                continue;
            // What the file says. If it can't be read, it goes away
            Store8(answerAt, 0);
            if (!True(Call(ctx, base, transfer_file_read_facts, file, Entry(Count()) + 24, facts, answerAt)))
            {
                Call(ctx, base, file_delete, file);
                continue;
            }
            if (Load8(answerAt) == 0)
                continue;
            // It goes into the list; keep the highest and the lowest number
            Call(ctx, base, memory_copy, Entry(Count()), facts, 17u);
            const uint32_t order = Load32(Entry(Count()) + 296), highestAt = Load32(work + 12), lowestAt = Load32(work + 16);
            if (int32_t(order) > int32_t(Load32(highestAt)))
                Store32(highestAt, order);
            if (int32_t(order) < int32_t(Load32(lowestAt)))
                Store32(lowestAt, order);
            Store32(Load32(work + 4), Count() + 1);
        }
        Call(ctx, base, file_search_end, search);
        // In the order of their numbers
        Call(ctx, base, crt_sort, Load32(work), Count(), kEntryBytes, kTransfersCompare);

        // All other files: does one that waits belong to them?
        Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
        while (NextFile())
        {
            const uint32_t ending = frame.Address(320), name = frame.Address(832);
            Store8(ending, 0);
            GetName(kEnding, ending, frame.Address(2784));
            if (IsSame(ending, kQueued))
                continue;
            GetName(kNameOnly, name, frame.Address(2528));
            bool isWanted = false;
            for (uint32_t i = 0; int32_t(i) < int32_t(Count()) && !isWanted; ++i)
            {
                if (!IsSame(name, Entry(i)))
                    continue;
                // What is there tells how far it has come
                isWanted = true;
                enum : uint32_t { kUnknown = 0, kIsPacked = 3, kIsHalfSent = 4, kIsHalfFetched = 6, kIsFetched = 7 };
                const uint32_t state = IsSame(ending, kCompressed) ? kIsPacked : IsSame(ending, kUploading) ? kIsHalfSent
                    : IsSame(ending, kDownloading) ? kIsHalfFetched : IsSame(ending, kDownloaded) ? kIsFetched : kUnknown;
                if (state != kUnknown)
                    Store32(Entry(i) + 300, state);
            }
            // It belongs to nobody
            if (!isWanted)
                Call(ctx, base, file_delete, file);
        }
        Call(ctx, base, file_search_end, search);
        const uint32_t doneAt = Load32(work + 20);
        Barrier();
        Exchange(base, doneAt, 1u);
    }
    // Let the lock go
    if (const uint32_t lock = Load32(lockAt); Load8(lockAt + 4) != 0 && lock != kNone)
    {
        Add(base, kLockDepths + lock * 36, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kLockObjects + lock * 36);
    }
    return isLocked ? 1 : 0;
})

// Work in the background: packs a file before it is sent, one piece at each call. Big parts of the file are packed, small ones are copied.
//   In:  r3 work: {the file, +4 the one to read, +8 the new one, +12 and +13 whether they are open, +16 whose files it lies in, +20 which one there,
//           +24 tells that it is done, +28 tells that it must stop, +32 tells that it can't be done, +36 the list of the files, +40 the step,
//           +44 the size of the file, +48 the size of the part, +52 where it begins, +56 where the head of the packed part is,
//           +60 and +64 memory for the packing, +68 the head of the file, +72 tells that packing goes on, +76 its state, +80 the writer}
//   Out: r3 = 1 if it is done
// (name unconfirmed)
H3_REPLACE_INT(823B8768, transfers_compress_work, {
    constexpr uint32_t kTextCompressed = 0x82044C64, kPlainParts = 0x8273A924;
    constexpr uint32_t kPieceSize = 8192, kHeadSize = 17, kPacked = 0x5F636D70, kEndOfFile = 0x5F656F66;  // "_cmp", "_eof"
    constexpr uint32_t kBegin = 0, kOpenContent = 1, kOpenFiles = 2, kNextPart = 3, kPackPiece = 4, kFinish = 5;
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 25600);
    const double zero = Real(kZero), one = Real(kOne);
    // Is somebody asking for the work to stop?
    const uint32_t mustStop = Load32(Load32(work + 28));
    Barrier();
    const uint32_t step = Load32(work + 40);
    bool isOver = false;
    double share = zero;
    const auto GoTo = [&](uint32_t nextStep) { Store32(work + 40, nextStep); };
    const auto Position = [&](uint32_t file) { return Load32(file + 268); };
    const auto ShareOf = [&](uint32_t position, uint32_t size) { return Single(Single(double(position)) / Single(double(size))); };
    const auto Write = [&](uint32_t bytes,
        uint32_t size) { return True(Call(ctx, base, file_writer_write, Load32(work + 80), bytes, size)); };
    const auto Read = [&](uint32_t bytes, uint32_t size, uint32_t mustBeAll) {
        return True(Call(ctx, base, file_read_bytes, Load32(work + 4), size, mustBeAll, bytes));
    };
    // The files of the game consist of parts. Each begins with a head: {its name in four letters, +4 its size with the head, +8 a version (1, 1), ..}
    const auto BeginHead = [&](uint32_t head, uint32_t name) {
        Store32(head, name);
        Store32(head + 4, kHeadSize);
        Store16(head + 8, 1);
        Store16(head + 10, 1);
    };

    // Step 0: is it a file with a good head, and does it lie on the hard disk or a memory unit of one of the four users? That must be opened first
    const auto FindFile = [&] {
        if (!True(Call(ctx, base, file_read_header, Load32(work), Load32(work + 68))))
            return false;
        const uint32_t user = Call(ctx, base, user_find_by_player_number, h3::native::Whole{Load64(Load32(work + 68) + 8)});
        const uint32_t header = Load32(work + 68), source = Load32(work + 4);
        Store32(work + 16, user);
        Call(ctx, base, file_reference_make, source, header + 333, 0u);
        const uint32_t userNow = Load32(work + 16);
        if (userNow >= 4)
            return false;
        const uint32_t entry = Call(ctx, base, content_catalogue_find_by_path, userNow * 672 + kStoredFiles, Load32(work + 4));
        Store32(work + 20, entry);
        if (entry == kNone)
            return false;
        GoTo(kOpenContent);
        return true;
    };
    const auto Begin = [&] {
        // If the lock isn't free, this is tried again at the next call
        const uint32_t hasLock = frame.Address(32), lock = frame.Address(48);
        Store8(hasLock, 0);
        Call(ctx, base, memory_lock_try_one_second, lock, 0u, 0u, hasLock);
        const bool isGood = Load8(hasLock) == 0 || FindFile();
        if (Load8(lock + 4) != 0)
            Call(ctx, base, lock_release, Load32(lock));
        return isGood;
    };

    // Step 1: open the place in which it lies. That takes several calls
    const auto OpenContent = [&] {
        const uint32_t content = Load32(work + 16) * 672 + kStoredFiles;
        if (True(Call(ctx, base, stored_work_is_running, content)))
            return true;
        if (!True(Call(ctx, base, content_file_open, content, Load32(work + 20), 0u)))
            return false;
        GoTo(kOpenFiles);
        return true;
    };

    // Step 2: open the file, find out how big it is (+44), and make the new one
    const auto OpenFiles = [&] {
        if (True(Call(ctx, base, stored_work_is_running, Load32(work + 16) * 672 + kStoredFiles)))
            return true;
        if (!True(Call(ctx, base, file_open, Load32(work + 4), 1u, frame.Address(48))))
            return false;
        const uint32_t source = Load32(work + 4);
        Store8(work + 12, 1);
        if (!True(Call(ctx, base, file_get_size_by_name, source, work + 44)) || !True(Call(ctx, base, file_create, Load32(work + 8))))
            return false;
        if (!True(Call(ctx, base, file_open, Load32(work + 8), 3u, frame.Address(48))))
        {
            // That didn't work: throw the new one away
            Call(ctx, base, file_delete, Load32(work + 8));
            return false;
        }
        Store8(work + 13, 1);
        GoTo(kNextPart);
        return true;
    };

    // Step 3: look at the head of the next part
    const auto CopyPart = [&](uint32_t head) {
        if (!Write(head, 12))
            return false;
        for (uint32_t left = Load32(head + 4) - 12; int32_t(left) > 0;)
        {
            const uint32_t size = left >= kPieceSize ? kPieceSize : left, bytes = frame.Address(912);
            if (Load32(work + 44) - Position(Load32(work + 4)) < size || !Read(bytes, size, 1) || !Write(bytes, size))
                return false;
            left = left - size;
        }
        return true;
    };
    const auto BeginPacking = [&](uint32_t part, uint32_t partBegin) {
        // The packed part gets a head of its own: +12 whether .. (0), +13 how big it was before. It is filled in at the end; note where it is (+56)
        const uint32_t head = frame.Address(80), writer = Load32(work + 80), source = Load32(work + 4);
        BeginHead(head, kPacked);
        Store8(head + 12, 0);
        Store32(head + 13, 0);
        Store32(work + 56, Position(Load32(writer)) + Load32(writer + 12));
        // Go back in the source: the head of the part is packed, too
        if (!True(Call(ctx, base, file_set_position, source, partBegin, 1u)))
            return false;
        Store32(work + 52, partBegin);
        Store32(work + 48, Load32(part + 4));
        if (!Write(head, kHeadSize) || !True(Call(ctx, base, data_stream_begin, 1u, Load32(work + 72), Load32(work + 60), Load32(work + 64),
                Load32(work + 76), 3u)))
            return false;
        GoTo(kPackPiece);
        return true;
    };
    const auto BeginNextPart = [&] {
        const uint32_t part = frame.Address(48), partBegin = Position(Load32(work + 4));
        if (Load32(work + 44) - partBegin < 12 || !Read(part, 12, 1))
            return false;
        const uint32_t name = Load32(part);
        if (name == kEndOfFile)
        {
            GoTo(kFinish);
            return true;
        }
        // Small parts, and four kinds that others must be able to read ("_blf", "_eof", "athr", "chdr"), are copied as they are
        for (uint32_t index = 0; index < 4; ++index)
        {
            if (Load32(kPlainParts + index * 4) == name)
                return CopyPart(part);
        }
        return int32_t(Load32(part + 4)) >= 4096 ? BeginPacking(part, partBegin) : CopyPart(part);
    };

    // Step 4: pack a piece of at most 8192 bytes
    const auto PackOnePiece = [&](uint32_t isEndAt) {
        // Nothing goes on while the packing is held
        if (Load8(kGuideIsOpen) != 0)
            return true;
        const uint32_t source = Load32(work + 4), partEnd = Load32(work + 52) + Load32(work + 48);
        const uint32_t usedAt = frame.Address(72), packedAt = frame.Address(48), bytes = frame.Address(9104), packed = frame.Address(17296);
        Store32(usedAt, 0);
        Store32(packedAt, 0);
        const uint32_t position = Position(source), left = partEnd - position, size = left <= kPieceSize ? left : kPieceSize;
        if (int32_t(size) > 0 && !True(Call(ctx, base, file_read_bytes, source, size, 0u, bytes)))
            return false;
        // Three arguments go along on the stack: where the packed size goes, whether this is the last piece, and where "all is packed" goes
        const uint32_t state = Load32(work + 76);
        Store32(frame.Address(20), isEndAt);
        Store32(frame.Address(4), packedAt);
        Store8(frame.Address(15), size == left ? 1 : 0);
        if (!True(Call(ctx, base, zlib_pack_or_unpack, 1u, 0u, state, bytes, size, usedAt, packed, kPieceSize)))
            return false;
        // Not all of it was used: go back in the file
        const uint32_t used = Load32(usedAt);
        if (int32_t(used) < int32_t(size) && !True(Call(ctx, base, file_set_position, Load32(work + 4), position + used, 1u)))
            return false;
        const uint32_t packedSize = Load32(packedAt);
        return int32_t(packedSize) <= 0 || Write(packed, packedSize);
    };
    const auto EndPacking = [&] {
        const uint32_t isPackingAt = Load32(work + 72);
        Call(ctx, base, deflate_end, Load32(work + 76));
        Store32(isPackingAt, 0);
    };
    const auto FillInHead = [&] {
        // Go back to the head that was left empty, write into it how big the part is now and was before, and go to the end again
        const uint32_t head = frame.Address(48), writer = Load32(work + 80), headPlace = Load32(work + 56);
        BeginHead(head, kPacked);
        Store8(head + 12, 0);
        Store32(head + 13, 0);
        const uint32_t waiting = Load32(writer + 12), end = Position(Load32(writer)) + waiting;
        if (!True(Call(ctx, base, file_writer_finish, writer, headPlace)))
            return false;
        const uint32_t packedSize = Load32(Load32(work + 76) + 20);
        Store32(head + 13, Load32(work + 48));
        Store32(head + 4, packedSize + kHeadSize);
        if (!Write(head, kHeadSize) || !True(Call(ctx, base, file_writer_finish, Load32(work + 80), end)))
            return false;
        GoTo(kNextPart);
        return true;
    };
    const auto Pack = [&] {
        const uint32_t isEndAt = frame.Address(32);
        Store8(isEndAt, 0);
        if (!PackOnePiece(isEndAt))
        {
            EndPacking();
            return false;
        }
        share = ShareOf(Position(Load32(work + 4)), Load32(work + 44));
        if (Load8(isEndAt) == 0)
            return true;
        EndPacking();
        return FillInHead();
    };

    // Step 5: write the part that ends the file (+12 how big the file is before it), close it, and give it a name that ends with ".compressed"
    const auto Finish = [&] {
        const uint32_t head = frame.Address(80), writer = Load32(work + 80);
        BeginHead(head, kEndOfFile);
        Store8(head + 16, 0);
        Store32(head + 12, Position(Load32(writer)) + Load32(writer + 12));
        isOver = True(Call(ctx, base, file_writer_write, writer, head, kHeadSize))
            && True(Call(ctx, base, write_buffer_flush, Load32(work + 80)));
        const uint32_t isClosed = Call(ctx, base, file_close, Load32(work + 8));
        Store8(work + 13, 0);
        if (!isOver || (isClosed & 1) == 0)
            return false;
        const uint32_t name = frame.Address(144), path = frame.Address(400), file = Load32(work + 8);
        Store8(name, 0);
        Call(ctx, base, file_reference_get_path, file, 4u, path);
        Call(ctx, base, text_print_256, name, kTextCompressed, path);
        return (Call(ctx, base, file_rename, Load32(work + 8), name) & 1) != 0;
    };

    // One step at each call. Only opening the content goes on when the work must stop
    bool isGood = false;
    if (step == kOpenContent)
        isGood = OpenContent();
    else if (mustStop == 0)
    {
        switch (step)
        {
        case kBegin:
            isGood = Begin();
            break;
        case kOpenFiles:
            isGood = OpenFiles();
            break;
        case kNextPart:
            isGood = BeginNextPart();
            if (isGood)
                share = ShareOf(Position(Load32(work + 4)), Load32(work + 44));
            break;
        case kPackPiece:
            isGood = Pack();
            break;
        case kFinish:
            isGood = Finish();
            break;
        }
    }
    else
        isGood = false;

    // It is over, in one way or the other: close the files, and delete the source if it was bad
    if (isOver || !isGood)
    {
        Call(ctx, base, file_copy_end, work);
        if (!isGood && mustStop == 0)
            Call(ctx, base, file_delete, Load32(work));
        if (isOver)
            share = one;
    }
    // The list of files hears of it: 2 how far it is, 1 it has failed
    const uint32_t name = frame.Address(112), path = frame.Address(656), source = Load32(work);
    Store8(name, 0);
    Call(ctx, base, file_reference_get_path, source, 4u, path);
    Call(ctx, base, csstrncpy, name, path, 17u);
    const uint32_t files = Load32(work + 36);
    Store8(name + 16, 0);
    ctx.f1.f64 = isGood ? share : zero;
    Call(ctx, base, file_list_note_change, files, name, isGood ? 2u : 1u);
    if (!isGood)
        Store8(Load32(work + 32), 1);
    // Now the one who waits for it may look
    const uint32_t doneAt = Load32(work + 24);
    Barrier();
    Exchange(base, doneAt, isGood && isOver ? 1u : 0u);
    return isOver || !isGood || mustStop != 0 ? 1 : 0;
})

// Work in the background: fetches a file from the server, one piece at each call. If it is broken off, the next one can go on with the same file.
//   In:  r3 work: {what is fetched, .., +8 the file, +13 if it is open, +24 tells that it is done, +28 tells that it must stop, +32 tells that it
//           can't be done at all, +36 the list of the files, +40 the step, +44 the stream from the server, +48 the question, +52 the connection,
//           +56 how much was there at the beginning, +60 how much there is to fetch, +64 the size of the file, +68 the question in the row,
//           +72 what is known about the file, +76 the address of the page, +80 and +84 the text of the answer and its size, +88 the writer,
//           +92 the time}
//   Out: r3 = 1 if it is done
// (name unconfirmed)
H3_REPLACE_INT(823B9B00, transfers_download_work, {
    constexpr uint32_t kTextNumber = 0x8203D10C, kTextResumeDownload = 0x820449A4, kTextStageForDownload = 0x820449E8, kTextLongNumber = 0x82044C84,
        kTextServerId = 0x82044C90, kTextUserID = 0x82044C9C, kTextShareID = 0x82044CA4, kTextSlot = 0x82044CAC, kTextStartPosition = 0x82044CB4,
        kTextSize = 0x82044CD8, kTextFullSize = 0x82044CE0, kTextInitialUrl = 0x82044CEC, kTextSharedFileDownload = 0x82044CFC,
        kTextDownloaded = 0x82044D14, kTextNameAndValue = 0x82045090;
    constexpr uint32_t kBegin = 0, kGoOn = 1, kWaitForAnswer = 2, kConnect = 4, kFetch = 5, kMostBytes = 4096;
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7360);
    const double zero = Real(kZero), one = Real(kOne);
    // Is somebody asking for the work to stop?
    const uint32_t mustStop = Load32(Load32(work + 28));
    Barrier();
    const uint32_t step = Load32(work + 40);
    bool isOver = false;
    const auto GoTo = [&](uint32_t nextStep) { Store32(work + 40, nextStep); };

    // Step 0 or 1: make the file, or go on with one of which a part is there already
    const auto PrepareFile = [&] {
        if (!True(Call(ctx, base, file_read_header, Load32(work), Load32(work + 72))))
        {
            // Nobody knows what is to be fetched: this can't be done at all
            Store8(Load32(work + 32), 1);
            return false;
        }
        const uint32_t target = Load32(work + 8);
        if (Load32(work + 40) == kBegin)
        {
            if (!True(Call(ctx, base, file_create, target)))
                return false;
        }
        else
        {
            // Go on at a multiple of 4096
            if (!True(Call(ctx, base, file_get_size_by_name, target, work + 56)))
                return false;
            Store32(work + 56, Load32(work + 56) & 0xFFFFF000);
        }
        if (!True(Call(ctx, base, file_open, Load32(work + 8), 3u, frame.Address(24))))
            return false;
        const uint32_t startPosition = Load32(work + 56);
        Store8(work + 13, 1);
        if (startPosition != 0 && !True(Call(ctx, base, file_writer_finish, Load32(work + 88), startPosition)))
            return false;
        // (Its short name isn't used here)
        Store8(frame.Address(176), 0);
        Call(ctx, base, file_reference_get_short_name, work, frame.Address(176));
        // Ask the server to get the file ready. The last value of the text (preview = 0) goes along on the stack
        const uint32_t header = Load32(work + 72), page = frame.Address(512), request = frame.Address(1536);
        Store8(page, 0);
        const uint32_t startNow = Load32(work + 56);
        Store32(frame.Address(4), 0);
        Call(ctx, base, text_print_256, page, kTextStageForDownload, h3::native::Whole{Load64(header + 312)},
            h3::native::Whole{Load64(header + 320)}, Load32(header + 328), header + 276, startNow, (Load8(header + 332) != 0 ? 1u : 0u));
        Call(ctx, base, server_request_init, request, page, 0u);
        Store32(work + 68, Call(ctx, base, server_queue_add_file, kWebQueue, 2u, request, Load32(work + 80), Load32(work + 84)));
        GoTo(kWaitForAnswer);
        return true;
    };
    const auto Begin = [&] {
        if (mustStop != 0)
            return false;
        // If the lock isn't free, this is tried again at the next call
        const uint32_t hasLock = frame.Address(16), lock = frame.Address(40);
        Store8(hasLock, 0);
        Call(ctx, base, memory_lock_try_one_second, lock, 0u, 0u, hasLock);
        const bool isGood = Load8(hasLock) == 0 || PrepareFile();
        if (Load8(lock + 4) != 0)
            Call(ctx, base, lock_release, Load32(lock));
        return isGood;
    };

    // Step 2: wait for the answer. It says how much there is to fetch (+60), how big the file is (+64), and the address of the page (+76)
    const auto WaitForAnswer = [&] {
        const uint32_t question = Load32(work + 68);
        if (mustStop != 0)
        {
            Call(ctx, base, server_queue_remove, kWebQueue, question);
            return false;
        }
        const uint32_t reader = frame.Address(24), problemAt = frame.Address(16);
        Store32(frame.Address(24), 0);
        Store32(problemAt, 0);
        const uint32_t state = Call(ctx, base, server_queue_read_file, kWebQueue, question, frame.Address(24), 0u, problemAt);
        // 0: not here yet, 1: it is here, others: it has failed
        if (state == 0)
            return true;
        if (state != 1)
        {
            Store8(Load32(work + 32), Load32(problemAt) == 2 ? 1 : 0);
            return false;
        }
        const uint32_t text = Load32(work + 80), textSize = Load32(work + 84);
        Store32(reader, text);
        Store32(reader + 4, text);
        Store32(reader + 8, textSize);
        Call(ctx, base, text_reader_get_unsigned_number, reader, kTextSize, work + 60);
        Call(ctx, base, text_reader_get_unsigned_number, reader, kTextFullSize, work + 64);
        Call(ctx, base, text_reader_get_text, reader, kTextInitialUrl, Load32(work + 76), 256u);
        if (Load32(work + 60) == 0 || Load32(work + 64) == 0)
            return false;
        // A part is there already: use the page that goes on with a download
        if (Load32(work + 56) != 0)
        {
            const uint32_t page = Load32(work + 76);
            Call(ctx, base, csstrncpy, page, kTextResumeDownload, 256u);
            Store8(page + 255, 0);
        }
        GoTo(kConnect);
        return true;
    };

    // Step 4: connect to the server that has the file, and ask for the page
    const auto Connect = [&] {
        if (mustStop != 0)
            return false;
        const uint32_t addressAt = frame.Address(40), portAt = frame.Address(16);
        Store32(addressAt, 0);
        Store16(portAt, 0);
        const uint32_t state = Call(ctx, base, server_get_for_job, kServerConnections, 2u, work + 52, addressAt, portAt,
            kTextSharedFileDownload);
        // 0: still connecting
        if (state != 1)
            return state == 0;
        const uint32_t page = frame.Address(1024), user = frame.Address(112), share = frame.Address(80), slot = frame.Address(768);
        const uint32_t pageWanted = Load32(work + 76);
        Store8(user, 0);
        Store8(share, 0);
        Store8(slot, 0);
        Call(ctx, base, csstrncpy, page, pageWanted, 256u);
        const uint32_t header = Load32(work + 72);
        Store8(page + 255, 0);
        Call(ctx, base, text_print_17, user, kTextLongNumber, h3::native::Whole{Load64(header + 312)});
        Call(ctx, base, text_print_17, share, kTextLongNumber, h3::native::Whole{Load64(Load32(work + 72) + 320)});
        Call(ctx, base, text_print_256, slot, kTextNumber, Load32(Load32(work + 72) + 328));
        // The numbers go into the head of the question, one line for each
        const auto AddLine = [&](uint32_t name, uint32_t value) {
            Call(ctx, base, text_append_print_1024, Load32(work + 48) + 1800, kTextNameAndValue, name, value);
        };
        Store8(Load32(work + 48) + 1800, 0);
        AddLine(kTextServerId, Load32(work + 72) + 276);
        AddLine(kTextUserID, user);
        AddLine(kTextShareID, share);
        AddLine(kTextSlot, slot);
        const uint32_t startPosition = Load32(work + 56);
        if (startPosition != 0)
        {
            const uint32_t start = frame.Address(208);
            Store8(start, 0);
            Call(ctx, base, text_print_48, start, kTextNumber, startPosition);
            AddLine(kTextStartPosition, start);
        }
        if (!True(Call(ctx, base, http_stream_open, Load32(work + 44), Load32(work + 48), Load32(addressAt), uint32_t(Load16(portAt)), page,
            1u))) return false;
        GoTo(kFetch);
        return true;
    };

    // Step 5: take what has come, and write it into the file
    const auto CloseFile = [&] {
        // End the connection, write what is left, close the file, and give it a name that ends with ".downloaded"
        Call(ctx, base, server_connection_end, kServerConnections, Load32(work + 52), 1u);
        const uint32_t writer = Load32(work + 88);
        Store32(work + 52, kNone);
        if (!True(Call(ctx, base, write_buffer_flush, writer)) || !True(Call(ctx, base, file_close, Load32(work + 8))))
            return false;
        const uint32_t newName = frame.Address(256), shortName = frame.Address(144);
        Store8(newName, 0);
        Store8(shortName, 0);
        Store8(work + 13, 0);
        Call(ctx, base, file_reference_get_short_name, work, shortName);
        Call(ctx, base, text_print_256, newName, kTextDownloaded, shortName);
        return True(Call(ctx, base, file_rename, Load32(work + 8), newName));
    };
    const auto Fetch = [&] {
        const uint32_t isLastAt = frame.Address(16), statusAt = frame.Address(24), sizeAt = frame.Address(40), bytes = frame.Address(3168);
        Store8(isLastAt, 0);
        Store32(statusAt, 0);
        Store32(sizeAt, kMostBytes);
        if (mustStop != 0
            || !True(Call(ctx, base, http_stream_update, Load32(work + 44), isLastAt, bytes, sizeAt, statusAt)))
        {
            // It must stop, or the connection is broken: end both
            Call(ctx, base, server_connection_end, kServerConnections, Load32(work + 52), 0u);
            const uint32_t stream = Load32(work + 44);
            Store32(work + 52, kNone);
            Call(ctx, base, stream_end_current, stream);
            // 400: the server doesn't accept the question, so there is no use in asking again
            if (Load32(statusAt) == 400)
                Store8(Load32(work + 32), 1);
            return false;
        }
        const uint32_t size = Load32(sizeAt);
        bool isGood = size == 0 || True(Call(ctx, base, file_writer_write, Load32(work + 88), bytes, size));
        if (isGood)
        {
            // Every ten seconds, if there is a disk for files that are kept for a while: a function of the system, which probably writes them out
            const uint32_t now = Call(ctx, base, system_milliseconds);
            if (int32_t(now - Load32(work + 92)) >= 10000)
            {
                if (Load8(kHasStorage) != 0)
                    Call(ctx, base, XFlushUtilityDrive);
                Store32(work + 92, now);
            }
        }
        // The answer has begun, so this server is good
        const uint32_t streamState = Load32(Load32(work + 44) + 4188);
        if (streamState >= 2 && streamState <= 4)
            Call(ctx, base, server_connection_mark_used, kServerConnections, Load32(work + 52));
        if (Load8(isLastAt) != 0)
        {
            isGood = CloseFile();
            isOver = true;
        }
        return isGood;
    };

    bool isGood = false;
    double share = zero;
    switch (step)
    {
    case kBegin:
    case kGoOn:
        isGood = Begin();
        break;
    case kWaitForAnswer:
        isGood = WaitForAnswer();
        break;
    case kConnect:
        isGood = Connect();
        break;
    case kFetch:
        isGood = Fetch();
        if (isGood)
        {
            // How much of the whole is there, from 0 to 1? Count also what the writer has not written yet (+12)
            const uint32_t writer = Load32(work + 88), whole = Load32(work + 60), here = Load32(Load32(writer) + 268) + Load32(writer + 12);
            share = Single(Single(double(here)) / Single(double(whole)));
            share = share > zero ? (share < one ? share : one) : zero;
        }
        break;
    }

    // The list of files hears of it: 6 how far it is, 5 it has failed
    const uint32_t name = frame.Address(48), path = frame.Address(1280), source = Load32(work);
    Store8(name, 0);
    Call(ctx, base, file_reference_get_path, source, 4u, path);
    Call(ctx, base, csstrncpy, name, path, 17u);
    const uint32_t files = Load32(work + 36);
    Store8(name + 16, 0);
    ctx.f1.f64 = isGood ? share : zero;
    Call(ctx, base, file_list_note_change, files, name, isGood ? 6u : 5u);
    // It is over, in one way or the other: close the files
    if (!isGood || isOver)
        Call(ctx, base, file_copy_end, work);
    // It can't be done at all: throw away what is there. Otherwise somebody may go on with it later
    if (!isGood && Load8(Load32(work + 32)) != 0)
    {
        Call(ctx, base, file_delete, Load32(work));
        if (True(Call(ctx, base, file_exists, Load32(work + 8))))
            Call(ctx, base, file_delete, Load32(work + 8));
    }
    // Now the one who waits for it may look
    const uint32_t doneAt = Load32(work + 24);
    Barrier();
    Exchange(base, doneAt, isGood && isOver ? 1u : 0u);
    return isOver || !isGood || mustStop != 0 ? 1 : 0;
})

// Work in the background: puts a file in front of all others that wait.
//   In:  r3 work: +0 the name, +20 its new number
//   Out: r3 = 1 if it is done
H3_REPLACE_INT(823BAE68, transfers_put_first_work, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 912);
    Store8(frame.Address(0), 0);
    Call(ctx, base, memory_lock_try_one_second, frame.Address(8), 0u, 0u, frame.Address(0));
    const uint32_t isFree = Load8(frame.Address(0));
    // Only if nobody else uses the folder
    if (isFree != 0)
    {
        Call(ctx, base, upload_file_make_reference, frame.Address(16), work, kQueued);
        const uint32_t isRead = Call(ctx, base, file_read_header, frame.Address(16), frame.Address(288));
        // Its new number goes into the file
        if (True(isRead))
        {
            Store32(frame.Address(560), Load32(work + 20));
            Call(ctx, base, file_write_header, frame.Address(16), frame.Address(288));
        }
    }
    if (Load8(frame.Address(12)) != 0)
        Call(ctx, base, lock_release, Load32(frame.Address(8)));
    return (isFree != 0 ? 1u : 0u);
})

// Work in the background: deletes all files that belong to one that waited for being sent or fetched.
//   In:  r3 fileName: the name of the file, without its ending
//   Out: r3 = always 1
H3_REPLACE_INT(823BAF28, transfers_delete_file_work, {
    const uint32_t fileName = ctx.r3.u32;
    GuestFrame frame(ctx, base, 624);
    // The endings that such a file can have, one for each step on its way
    constexpr uint32_t kEndings[] = {kQueued, kCompressed, kUploading, kDownloading, kDownloaded};
    constexpr uint32_t kEndingCount = 5;
    const uint32_t endings = frame.Address(0), path = frame.Address(32), file = frame.Address(288);
    for (uint32_t i = 0; i < kEndingCount; ++i)
        Store32(endings + i * 4, kEndings[i]);
    // Folder, name and ending make the path. Not every one of these files is there
    for (uint32_t i = 0; i < kEndingCount; ++i)
    {
        const uint32_t ending = Load32(endings + i * 4);
        Store8(path, 0);
        Call(ctx, base, text_print_256, path, kQueueFileName, kQueueFolder, fileName, ending);
        Call(ctx, base, file_reference_make, file, path, 0u);
        if (True(Call(ctx, base, file_exists, file)))
            Call(ctx, base, file_delete, file);
    }
    // The list of files that the player sees must be made anew
    Store8(kFileShareIsKnown, 1);
    Store8(kFileShareIsOld, 1);
    return 1;
})

// Work in the background: writes 592 bytes into a file, and makes the folder for it if it isn't there.
//   In:  r3 work: +0 the bytes, +4 the path, +260 the answer goes there
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(823BB008, file_write_592_work, {
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4432);
    constexpr uint32_t kSize = 592, kRoom = 4096;
    const uint32_t file = frame.Address(16), writer = frame.Address(288);
    Call(ctx, base, file_reference_make, file, work + 4, 0u);
    Call(ctx, base, folder_make_all, file);
    bool isGood = false;
    if (True(Call(ctx, base, file_create, file)))
    {
        if (True(Call(ctx, base, file_open, file, 2u, frame.Address(0))))
        {
            // {the file, +4 the memory, +8 its size, +12 how much is in it}
            Store32(writer + 12, 0);
            Store32(writer, file);
            Store32(writer + 4, writer + 16);
            Store32(writer + 8, kRoom);
            isGood = True(Call(ctx, base, file_writer_write, writer, Load32(work), kSize)) && True(Call(ctx, base, write_buffer_flush, writer));
            Call(ctx, base, file_close, file);
        }
        // Half a file is worth nothing
        if (!isGood)
            Call(ctx, base, file_delete, file);
    }
    const uint32_t answerAt = Load32(work + 260);
    Barrier();
    Exchange(base, answerAt, isGood ? 1u : 0u);
    return 1;
})

// Begins to read in the background which of the files of a user are still on their way.
//   In:  r3 fileShare
H3_REPLACE_INT(823BB120, file_share_begin_reading_queue, {
    constexpr uint32_t kFileShareReadQueueWork = 0x823BB1F0;
    const uint32_t fileShare = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    // Only one thread at a time
    Call(ctx, base, lock_take, 29u);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Store32(frame.Address(8), fileShare);
    Store32(frame.Address(0), fileShare + 5148);
    const uint32_t isRead = fileShare + 5144;
    Store32(frame.Address(4), isRead);
    Store8(fileShare + 5148, 0);
    Barrier();
    const uint32_t isDone = fileShare + 5140;
    Exchange(base, isDone, 0u);
    Barrier();
    Exchange(base, isRead, 0u);
    // Begins
    const uint32_t work = Call(ctx, base, file_work_add, 5u, frame.Address(0), 9u, kFileShareReadQueueWork, isDone, 1u);
    Store32(fileShare + 5136, work);
    Store32(fileShare + 5132, 1);
    return Call(ctx, base, lock_release, 29u);
})

// Work in the background: reads which of the files of a user are still on their way, 16 at most.
//   In:  r3 work: {the list that is shown, +4 gets 1 when it is done, +8 the old list}
//   Out: r3 = always 1
H3_REPLACE_INT(823BB1F0, file_share_read_queue_work, {
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7184);
    constexpr uint32_t kAllFiles = 0x8203BAF8;
    constexpr uint32_t kMostFiles = 16, kFileBytes = 320, kNameBytes = 256, kHeadBytes = 17;
    const uint32_t answer = frame.Address(0), lock = frame.Address(8), head = frame.Address(16), reference = frame.Address(48),
        name = frame.Address(320);
    const uint32_t path = frame.Address(576), folder = frame.Address(832), search = frame.Address(1104), files = frame.Address(2016);
    // Only if nobody else uses the folder
    Store8(answer, 0);
    Call(ctx, base, memory_lock_try_one_second, lock, 0u, 0u, answer);
    if (Load8(answer) != 0)
    {
        Call(ctx, base, file_reference_make, folder, kQueueFolder, 1u);
        Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
        uint32_t count = 0;
        while (True(Call(ctx, base, file_search_next, search, reference, 0u)) && count < kMostFiles)
        {
            // Only those that say what is to be done
            Store8(name, 0);
            Call(ctx, base, file_reference_get_path, reference, 8u, path);
            Call(ctx, base, csstrncpy, name, path, kNameBytes);
            Store8(name + kNameBytes - 1, 0);
            if (Call(ctx, base, game_strncmp, name, kQueued, kNameBytes) != 0)
                continue;
            // A file that can't be read is deleted. In the others a head of 17 bytes says what is to be done
            const uint32_t file = files + count * kFileBytes;
            Store8(answer, 0);
            if (!True(Call(ctx, base, transfer_file_read_facts, reference, file + 24, head, answer)))
                Call(ctx, base, file_delete, reference);
            else if (Load8(answer) != 0)
            {
                Call(ctx, base, memory_copy, file, head, kHeadBytes);
                ++count;
            }
        }
        Call(ctx, base, file_search_end, search);
        Call(ctx, base, file_transfers_take_new_list, Load32(work + 8), files, count, Load32(work));
        // It is done. The other thread must see the list before it sees this
        const uint32_t isDoneAt = Load32(work + 4);
        Barrier();
        Exchange(base, isDoneAt, 1u);
    }
    if (Load8(lock + 4) != 0)
        Call(ctx, base, lock_release, Load32(lock));
    return 1;
})

// Finds a file in the list of a user's files on the server, and copies the facts about it.
//   In:  r3 fileShare: the list {.., +304 + 320 * n: whose file, .., +312 + 320 * n: which place, .., +5120 how many}
//        r4 owner: whose file (8 bytes)
//        r5 slotNumber: which place of that user
//        r6 facts: gets the facts (296 bytes)
//   Out: r3 = 1 if it is there, or 0
H3_REPLACE_INT(823BB708, file_share_find_slot, {
    constexpr uint32_t kOwner = 304, kPlace = 312, kFileBytes = 320, kFileCount = 5120;
    const uint32_t fileShare = ctx.r3.u32, slotNumber = ctx.r5.u32, facts = ctx.r6.u32;
    const uint64_t owner = ctx.r4.u64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 29u);
    const uint32_t fileCount = Load32(fileShare + kFileCount);
    uint32_t isFound = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(fileCount); ++i)
    {
        const uint32_t file = fileShare + i * kFileBytes;
        if (Load64(file + kOwner) == owner && Load32(file + kPlace) == slotNumber)
        {
            isFound = Call(ctx, base, file_share_get_slot, fileShare, i, facts);
            break;
        }
    }
    // Now the other threads may use it again
    Add(base, kLockCount, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock);
    return isFound;
})

// Goes on with reading the list of a user's files from the server: asks for it, or takes the answer.
//   In:  r3 catalogue: {the user (8 bytes), +8 whose files (8 bytes, 0 nobody's), +16 the number of the question, 0 before it is asked, +20 how it
//          went, +24 the answer}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823BB830, file_share_update_catalogue, {
    const uint32_t catalogue = ctx.r3.u32;
    constexpr uint32_t kCatalogueAddress = 0x82044BB0;  // "/gameapi/FilesGetCatalog.ashx?userId=%64x.."
    constexpr uint32_t kMostAnswer = 0x4000;
    enum : uint32_t { kIsUnderWay = 0, kHasCome = 1, kHasFailed = 2 };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1920);
    // Nobody's list, or it was read already
    if (Load64(catalogue + 8) == 0 || Load32(catalogue + 20) != kIsUnderWay)
        return catalogue;
    const uint32_t question = Load32(catalogue + 16);
    if (question == 0)
    {
        // Ask for it: the address on the server names both users and the language
        const uint32_t address = frame.Address(16), request = frame.Address(272);
        Store8(address, 0);
        const uint32_t language = Call(ctx, base, language_get_own_short_name);
        Call(ctx, base, text_print_256, address, kCatalogueAddress, h3::native::Whole{Load64(catalogue)}, h3::native::Whole{Load64(catalogue + 8)},
            language);
        Call(ctx, base, server_request_init, request, address, 0u);
        const uint32_t newQuestion = Call(ctx, base, server_queue_add_file, kWebQueue, 2u, request, catalogue + 24, uint32_t(kMostAnswer));
        Store32(catalogue + 16, newQuestion);
        return newQuestion;
    }
    // Has the answer come?
    const uint32_t sizeAt = frame.Address(0), state = Call(ctx, base, server_queue_read_file, kWebQueue, question, sizeAt, 0u, 0u);
    Store32(catalogue + 20, state);
    if (state != kHasCome && state != kHasFailed)
        return state;
    const uint32_t size = state == kHasCome ? Load32(sizeAt) : 0;
    Store32(catalogue + 16, 0);
    return int32_t(size) > 0 ? Call(ctx, base, file_share_read_catalogue, catalogue) : state;
})

// Reads the list of a user's files out of the text that the server has sent. Each line of that text is a name and a value.
//   In:  r3 catalogue: +24 the text; +16408 how many bytes the user may have, +16416 how many files, +16420 how many of them are shown,
//                      +16424 a number for their subscription, +16428 a message; the files go to +16944, 304 bytes each
//   Out: r3 = 1 if everything was there
// (name unconfirmed)
H3_REPLACE_INT(823BB960, file_share_read_catalogue, {
    constexpr uint32_t kTextQuotaBytes = 0x82044D40, kTextQuotaSlots = 0x82044D50, kTextSlotCount = 0x82044D60,
        kTextVisibleSlots = 0x82044D6C, kTextSubscriptionHash = 0x82044D7C, kTextMessage = 0x82044D90, kTextStartSlot = 0x82044D9C,
        kTextGuid = 0x82044DA8, kTextState = 0x82044DB4, kTextPartial = 0x82044DC0, kTextSizeBytes = 0x82044DD0, kTextReady = 0x82044DE0,
        kTextName = 0x82044DEC, kTextDescription = 0x82044DF8, kTextAuthor = 0x82044E08, kTextAuthorXuid = 0x82044E14,
        kTextAuthorXuidIsOnline = 0x82044E24, kTextFileType = 0x82044E3C, kTextSecondsPast19700101 = 0x82044E4C,
        kTextLengthSeconds = 0x82044E64, kTextCampaignID = 0x82044E78, kTextMapID = 0x82044E88, kTextGameEngineType = 0x82044E94,
        kTextCampaignDifficulty = 0x82044EA8, kTextGameID = 0x82044EC0, kTextGameVariantCtf = 0x82044ECC,
        kTextGameVariantSlayer = 0x82044EEC, kTextGameVariantOddball = 0x82044F10, kTextGameVariantKing = 0x82044F38,
        kTextGameVariantJuggernaut = 0x82044F58, kTextGameVariantTerritories = 0x82044F84, kTextGameVariantAssault = 0x82044FB4,
        kTextGameVariantInfection = 0x82044FDC, kTextGameVariantVip = 0x82045008, kTextMapVariant = 0x82045028, kTextFilm = 0x82045040,
        kTextFilmClip = 0x8204504C, kTextScreenshot = 0x82045060, kTextInvalid = 0x82045078;
    // A file: {state (1 only partly there, 2 ready, 3 useless), +4 its number as text, +64 name, +96 description, +224 author, +240 what kind,
    // +244 whether the author's number is that of an online account, +248 the author's number, +256 size, +264 when it was made, +272 how long
    // it plays, +276 campaign, +280 map, +284 kind of game, +288 difficulty, +296 the game from which it comes}
    constexpr uint32_t kFiles = 16944, kFileSize = 304, kMostFiles = 25, kIsPartial = 1, kIsReady = 2, kIsUseless = 3;
    // The kinds of files, numbered from 1 on in this order
    constexpr uint32_t kKinds[13] = {kTextGameVariantCtf, kTextGameVariantSlayer, kTextGameVariantOddball, kTextGameVariantKing,
        kTextGameVariantJuggernaut, kTextGameVariantTerritories, kTextGameVariantAssault, kTextGameVariantInfection, kTextGameVariantVip,
        kTextMapVariant, kTextFilm, kTextFilmClip, kTextScreenshot};
    const uint32_t catalogue = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4944);
    const uint32_t reader = frame.Address(0), number = frame.Address(12), engine = frame.Address(16), difficulty = frame.Address(20);
    const uint32_t campaign = frame.Address(28), map = frame.Address(32), mostSlots = frame.Address(76), shownSlots = frame.Address(84);
    const uint32_t subscription = frame.Address(92), mostBytes = frame.Address(144), state = frame.Address(160), plainGuid = frame.Address(192);
    const uint32_t stateRead = frame.Address(240), guid = frame.Address(272), guidRead = frame.Address(352), description = frame.Address(432);
    const uint32_t kind = frame.Address(688), kindRead = frame.Address(2736);

    // The reader: {where it is, +4 where the text begins, +8 how long it may be}
    Store32(reader + 8, 0x4000);
    Store32(reader, catalogue + 24);
    Store32(number, 0);
    Store32(reader + 4, catalogue + 24);
    Call(ctx, base, memory_fill, catalogue + kFiles, 0u, kMostFiles * kFileSize);

    // Each of these takes the next line, which must have this name, and gives 1 if it was good. Even after a bad line the others are read
    const auto Number = [&](uint32_t name, uint32_t to) { return Call(ctx, base, text_reader_get_number, reader, name, to); };
    const auto LongNumber = [&](uint32_t name, uint32_t to) { return Call(ctx, base, text_reader_get_long_number, reader, name, to); };
    const auto WideText = [&](uint32_t name, uint32_t to, uint32_t size) { return Call(ctx, base, text_reader_get_wide_text, reader, name,
        to, size); };
    const auto Text = [&](uint32_t name, uint32_t to, uint32_t size) { return Call(ctx, base, text_reader_get_text, reader, name, to,
        size); };
    const auto IsWord = [&](uint32_t word, uint32_t other, uint32_t size) { return Call(ctx, base, game_wcsncmp, word, other, size) == 0; };

    // First how much the user may have, and how many files follow
    uint32_t isGood = 1;
    isGood &= LongNumber(kTextQuotaBytes, mostBytes);
    isGood &= Number(kTextQuotaSlots, mostSlots);
    isGood &= Number(kTextSlotCount, number);
    isGood &= Number(kTextVisibleSlots, shownSlots);
    isGood &= Number(kTextSubscriptionHash, subscription);
    isGood &= Call(ctx, base, server_text_get, reader, kTextMessage, catalogue + 0x402C);
    const int32_t fileCount = int32_t(Load32(number));
    for (int32_t i = 0; i < fileCount; ++i)
    {
        // At which of the 25 places the file is
        Store32(number, kNone);
        isGood &= Number(kTextStartSlot, number);
        const uint32_t slot = Load32(number);
        if (isGood == 0 || slot >= kMostFiles)
            continue;
        const uint32_t file = catalogue + kFiles + slot * kFileSize;

        // Its number as text, 32 letters
        Store16(guid, 0);
        Store16(state, 0);
        const bool hasGuid = True(WideText(kTextGuid, guidRead, 33));
        if (hasGuid)
        {
            for (uint32_t letter = 0; letter < 33; ++letter)
            {
                Store16(guid + letter * 2, Load16(guidRead + letter * 2));
                if (Load16(guidRead + letter * 2) == 0)
                    break;
            }
            Store16(guid + 64, 0);
            // Kept with one byte for each letter; a question mark for those that don't fit into one
            Store8(plainGuid, 0);
            for (uint32_t letter = 0; letter < 33; ++letter)
            {
                const uint32_t wide = Load16(guid + letter * 2);
                Store8(plainGuid + letter, letter == 32 ? 0 : wide <= 127 ? wide : '?');
                if (wide == 0)
                    break;
            }
            Call(ctx, base, csstrncpy, file + 4, plainGuid, 33u);
            Store8(file + 36, 0);
        }
        // How far it is
        const bool hasState = True(WideText(kTextState, stateRead, 16));
        if (hasState)
            Call(ctx, base, text16_copy_16, state, stateRead);
        if (!hasGuid || !hasState)
        {
            isGood = 0;
            continue;
        }
        if (IsWord(state, kTextPartial, 16))
        {
            // Not all of it has arrived at the server: only its size follows
            Store32(file, kIsPartial);
            isGood &= LongNumber(kTextSizeBytes, file + 256);
        }
        else if (IsWord(state, kTextReady, 16))
        {
            // The usual values: no campaign, no map, no kind of game, no difficulty
            Store16(kind, 0);
            Store32(map, kNone);
            Store32(campaign, kNone);
            Store32(engine, kNone);
            Store32(difficulty, kNone);
            Store32(number, 0);
            Store32(file, kIsReady);
            isGood &= WideText(kTextName, file + 64, 16);
            isGood &= WideText(kTextDescription, description, 128);
            isGood &= Text(kTextAuthor, file + 224, 16);
            isGood &= LongNumber(kTextAuthorXuid, file + 248);
            isGood &= Number(kTextAuthorXuidIsOnline, number);
            isGood &= LongNumber(kTextSizeBytes, file + 256);
            isGood &= WideText(kTextFileType, kindRead, 1024);
            isGood &= LongNumber(kTextSecondsPast19700101, file + 264);
            isGood &= Number(kTextLengthSeconds, file + 272);
            isGood &= Number(kTextCampaignID, campaign);
            isGood &= Number(kTextMapID, map);
            isGood &= Number(kTextGameEngineType, engine);
            isGood &= Number(kTextCampaignDifficulty, difficulty);
            isGood &= LongNumber(kTextGameID, file + 296);
            Call(ctx, base, string16_to_utf8, description, file + 96, 128u);
            Store8(file + 244, Load32(number) != 0 ? 1 : 0);
            Store32(file + 276, Load32(campaign));
            Store32(file + 280, Load32(map));
            Store32(file + 284, Load32(engine));
            Store32(file + 288, Load32(difficulty));
            // Which kind is it? Compare the word with each of the known ones
            Call(ctx, base, wchar_string_copy_1024, kind, kindRead);
            uint32_t kindNumber = kNone;
            for (uint32_t known = 0; known < 13 && kindNumber == kNone; ++known)
            {
                if (IsWord(kind, kKinds[known], 1024))
                    kindNumber = known + 1;
            }
            Store32(file + 240, kindNumber);
        }
        else if (IsWord(state, kTextInvalid, 16))
        {
            Store32(file, kIsUseless);
        }
        // The line that ends the file
        isGood &= Call(ctx, base, text_reader_skip_slot, reader);
    }
    // Something was wrong: nothing counts
    if (isGood == 0)
    {
        Store64(catalogue + 16408, 0);
        Store32(catalogue + 16416, 0);
        Store32(catalogue + 16420, 0);
        Store32(catalogue + 16424, 0);
        return 0;
    }
    Store64(catalogue + 16408, Load64(mostBytes));
    Store32(catalogue + 16416, Load32(mostSlots));
    Store32(catalogue + 16420, Load32(shownSlots));
    Store32(catalogue + 16424, Load32(subscription));
    return isGood;
})

// Goes on with deleting a file on the server: asks for it, or takes the answer.
//   In:  r3 request: {the user (8 bytes), +8 whose files, +16 the place, +20 the file's number, +56 the number of the question, +60 how it went}
H3_REPLACE_INT(823BC240, file_share_update_deleting, {
    constexpr uint32_t kTextGameapiFilesDeleteAshxUserId64x = 0x82044B60;
    const uint32_t request = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1920);
    const uint64_t whoseFiles = Load64(request + 8);
    // Nothing to delete, or it is over already
    if (whoseFiles == 0)
        return request;
    if (Load32(request + 60) != 0)
        return request;
    const uint32_t question = Load32(request + 56);
    // Asks for it
    if (question == 0)
    {
        const uint32_t slotNumber = Load32(request + 16);
        const uint64_t userNumber = Load64(request);
        Store8(frame.Address(16), 0);
        Call(ctx, base, text_print_256, frame.Address(16), kTextGameapiFilesDeleteAshxUserId64x, h3::native::Whole{userNumber},
            h3::native::Whole{whoseFiles}, slotNumber,
            request + 20);
        Call(ctx, base, server_request_init, frame.Address(272), frame.Address(16), 0u);
        const uint32_t questionNow = Call(ctx, base, server_queue_add_file, kWebQueue, 2u, frame.Address(272), request + 64, 1024u);
        Store32(request + 56, questionNow);
        return questionNow;
    }
    // 0 it isn't there yet, 1 it is done, 2 it went wrong
    const uint32_t stateAfter = Call(ctx, base, server_queue_read_file, kWebQueue, question, frame.Address(0), 0u, 0u);
    Store32(request + 60, stateAfter);
    if (stateAfter != 1 && stateAfter != 2)
        return stateAfter;
    Store32(request + 56, 0);
    return stateAfter;
})

// Compares two files that wait, for sorting: the one with the higher number comes first. If the numbers are equal, the older one does.
//   In:  r3 one: the one file {.., +256 the time (8 bytes), .., +296 its number}
//        r4 other: the other one
//   Out: r3 = -1 if the first one comes first, 1 if the second one does, 0 if it doesn't matter
H3_REPLACE_INT(823BC708, transfers_compare, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32;
    constexpr uint32_t kComesFirst = kNone, kComesLater = 1, kIsEqual = 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t number = int32_t(Load32(one + 296)), otherNumber = int32_t(Load32(other + 296));
    if (number != otherNumber)
        return number > otherNumber ? kComesFirst : kComesLater;
    const uint64_t time = Load64(one + 256), otherTime = Load64(other + 256);
    if (time != otherTime)
        return time < otherTime ? kComesFirst : kComesLater;
    return kIsEqual;
})

// Writes a text with values in it, 48 letters at most.
//   In:  r3 text: goes here
//        r4 pattern
H3_REPLACE_INT(823BC810, text_print_48, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, text, 47u, pattern, values);
    Store8(text + 47, 0);
    return text;
})

// Writes a text with values in it, 17 letters at most.
//   In:  r3 text: goes here
//        r4 pattern
H3_REPLACE_INT(823BC878, text_print_17, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, text, 16u, pattern, values);
    Store8(text + 16, 0);
    return text;
})

// Lets this console play all that it has already heard of but not played, as fast as it can.
//   In:  r3 simulation: the exchange of the match
//        r4 mustCatchUp: 1 to do it, 0 only to note that it needn't
H3_REPLACE_INT(823BD538, simulation_catch_up, {
    const uint32_t simulation = ctx.r3.u32, mustCatchUp = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store8(simulation + 37, mustCatchUp);
    if (!True(mustCatchUp))
        return simulation;
    // One tick after the other, as long as there are some that are known but not played
    uint32_t ticksToPlay = Call(ctx, base, simulation_get_ticks_to_play, simulation, 0u, 0u);
    while (int32_t(ticksToPlay) > 0)
    {
        Call(ctx, base, game_tick);
        ticksToPlay = Call(ctx, base, simulation_get_ticks_to_play, simulation, 0u, 0u);
    }
    return ticksToPlay;
})
