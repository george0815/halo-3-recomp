// Functions for files that are sent to and fetched from the server, for what this console knows about a network match, and for voices.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821C2158, memory_lock_try_one_second);
H3_GAME_FUNCTION(821CEF80, map_variant_match_with_level);
H3_GAME_FUNCTION(821E3058, film_end);
H3_GAME_FUNCTION(821E4F80, write_buffer_flush);
H3_GAME_FUNCTION(82205DB8, file_writer_load_block);
H3_GAME_FUNCTION(82244720, match_statistics_match_players);
H3_GAME_FUNCTION(82244B10, match_statistics_note_teams);
H3_GAME_FUNCTION(8224CE10, hs_runtime_initialize_for_new_map);
H3_GAME_FUNCTION(8224CFE8, script_forget_level_values);
H3_GAME_FUNCTION(82274110, clean_up_lists_make_empty);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(8229F968, match_round_begin);
H3_GAME_FUNCTION(82331A98, objects_place_automatic);
H3_GAME_FUNCTION(82331DE0, objects_place_for_parts);
H3_GAME_FUNCTION(8239FF30, simulation_view_delete);
H3_GAME_FUNCTION(823AF058, entities_forget_shared);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823B70E8, transfers_dispose);
H3_GAME_FUNCTION(823B75F0, local_users_are_all_ready);
H3_GAME_FUNCTION(823BD140, simulation_tell_ready);
H3_GAME_FUNCTION(823BD2C8, simulation_set_next_step);
H3_GAME_FUNCTION(823BD538, simulation_catch_up);
H3_GAME_FUNCTION(823BEF68, session_slots_clear);
H3_GAME_FUNCTION(823BF0A0, simulation_forget_player_updates);
H3_GAME_FUNCTION(823BF1C8, simulation_host_has_failed);
H3_GAME_FUNCTION(823BF2D0, simulation_free_waiting_steps);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFBB0, simulation_set_wait_state);
H3_GAME_FUNCTION(823BFD00, simulation_wait_for_consoles_begin);
H3_GAME_FUNCTION(823BFDE0, simulation_wait_for_host_begin);
H3_GAME_FUNCTION(823C0B90, network_player_get_controller);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0CC8, network_player_get_player);
H3_GAME_FUNCTION(823C1088, network_player_profile_update);
H3_GAME_FUNCTION(823C2598, microphone_begin);
H3_GAME_FUNCTION(823C2A98, voice_sources_begin);
H3_GAME_FUNCTION(823C3D10, text_reader_get_wide_text);
H3_GAME_FUNCTION(823C41F8, http_post_stream_construct);
H3_GAME_FUNCTION(823C9E28, session_find_console_by_secure_address);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823D6B50, block_list_add);
H3_GAME_FUNCTION(823D71E8, simulation_view_send);
H3_GAME_FUNCTION(823D7410, simulation_view_set_state);
H3_GAME_FUNCTION(823D7510, simulation_view_send_state);
H3_GAME_FUNCTION(823D7F60, simulation_view_update_state);
H3_GAME_FUNCTION(823D81F0, simulation_view_give_up);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(82408968, http_stream_construct);
H3_GAME_FUNCTION(82409530, shared_things_reset);
H3_GAME_FUNCTION(82419D68, event_sender_reset);
H3_GAME_FUNCTION(8241A690, thing_sender_reset);
H3_GAME_FUNCTION(8241DE58, voice_engine_begin);
H3_GAME_FUNCTION(8241F8E0, voices_initialize);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace simulation_world = h3::native::simulation_world;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPer4096 = 0x8200215C;  // 0.000244141
    constexpr uint32_t kTextCache1UploadQueue = 0x82044BFC;  // the text "cache1:\\upload_queue"
    constexpr uint32_t kTextSSS = 0x82044C14;  // the text "%s\\%s.%s"
    constexpr uint32_t kFunctions451B0 = 0x820451B0;  // the functions of a kind of object
    constexpr uint32_t kNumber7_62939eMinus06 = 0x82058628;  // 0.000007629395: 7.62939e-06
    constexpr uint32_t kDataBC708 = 0x823BC708;  // numbers at a fixed place
    constexpr uint32_t kVoice09F24 = 0x82809F24;  // a part of the memory for voices
    constexpr uint32_t kPlayerMutes = 0x82809F3C;  // whom each player doesn't want to hear, one bit each
    constexpr uint32_t kVoice0A160 = 0x8280A160;  // a part of the memory for voices
    constexpr uint32_t kVoice0A164 = 0x8280A164;  // a part of the memory for voices
    constexpr uint32_t kMutedInGuide = 0x8280A16E;  // whom each user has made silent in the console's menu, one bit each
    constexpr uint32_t kFileTransfer877A4 = 0x830877A4;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877AA = 0x830877AA;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877AC = 0x830877AC;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877B0 = 0x830877B0;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877B4 = 0x830877B4;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877B8 = 0x830877B8;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877BC = 0x830877BC;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer877C0 = 0x830877C0;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer88820 = 0x83088820;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer895F0 = 0x830895F0;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer895F4 = 0x830895F4;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer896F4 = 0x830896F4;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer89CF4 = 0x83089CF4;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer89CF8 = 0x83089CF8;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A0F8 = 0x8308A0F8;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A100 = 0x8308A100;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A104 = 0x8308A104;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A108 = 0x8308A108;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A10C = 0x8308A10C;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A114 = 0x8308A114;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A118 = 0x8308A118;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A11C = 0x8308A11C;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A120 = 0x8308A120;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8A128 = 0x8308A128;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8B3A8 = 0x8308B3A8;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8B3AC = 0x8308B3AC;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8B3B0 = 0x8308B3B0;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8B608 = 0x8308B608;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8B60C = 0x8308B60C;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA3C = 0x8308CA3C;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA40 = 0x8308CA40;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA44 = 0x8308CA44;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA48 = 0x8308CA48;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA50 = 0x8308CA50;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA54 = 0x8308CA54;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA7C = 0x8308CA7C;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA80 = 0x8308CA80;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8CA84 = 0x8308CA84;  // a part of the memory for sending and fetching files
    constexpr uint32_t kFileTransfer8EEF0 = 0x8308EEF0;  // a part of the memory for sending and fetching files
}

// Takes 307,200 bytes for sending and fetching files, when the program is of kind 1.
//   In:  r3 kind: the kind of program
//   Out: r3 = the memory, or a leftover
// (name unconfirmed)
H3_REPLACE_INT(823B6EE8, saved_films_allocate_buffer, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Only this kind of program sends and fetches files
    if (kind != 1)
        return kind;
    const uint32_t buffer = Call(ctx, base, physical_memory_take_piece, 4u, 0u, 0x4B000u, 0u);
    // Note where it is and how big
    Store32(kFileTransfer877B8, buffer);
    Store32(kFileTransfer877BC, 0x4B000);
    return buffer;
})

// Stops the sending and fetching of files, and gives its memory back.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(823B6F48, saved_films_free_buffer, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, transfers_dispose, kFileTransfers);
    if (Load32(kFileTransfer877B8) == 0)
        return result;
    Store32(kFileTransfer877B8, 0);
    Store32(kFileTransfer877BC, 0);
    return result;
})

// Sets up the memory for sending and fetching files at the start of the program: nothing runs.
//   Out: r3 = the memory
H3_REPLACE_INT(823B6F98, file_transfer_construct, {
    GuestFrame frame(ctx, base, 32);
    // +0 of everything: "may files be sent at all?" No
    Store8(kFileTransfers, 0);
    Store32(kFileTransfer877A4, 0);
    Store8(kFileShareIsKnown, 0);
    Store8(kFileTransferHasFailed, 0);
    Store8(kFileTransfer877AA, 0);
    Store32(kFileTransfer877AC, 0);
    Store32(kFileTransfer877B0, 0);
    Store32(kFileTransfer877B4, 0);
    // What fetches files, and what sends them
    Call(ctx, base, http_stream_construct, kFileTransfer877C0);
    Call(ctx, base, http_post_stream_construct, kFileTransfer88820);
    // No texts (addresses and answers of the server) yet
    Store8(kFileTransfer895F4, 0);
    Store8(kFileTransfer896F4, 0);
    Store32(kFileTransfer89CF4, 0);
    Store8(kFileTransfer89CF8, 0);
    Store32(kFileTransfer8A0F8, 0);
    Store32(kFileTransfer895F0, kFunctions451B0);
    // No request runs; -1 stands for "no file", "no user"
    Store32(kFileTransfer8A100, kNone);
    Store32(kFileTransfer8A104, 0);
    Store32(kFileTransfer8A108, 0);
    Store32(kFileTransfer8A10C, 0);
    Store32(kFileTransfer8A114, kNone);
    Store32(kFileTransfer8A118, 0);
    Store32(kFileTransfer8A11C, kNone);
    Store32(kFileTransfer8A120, 0);
    Store32(kFileTransfer8B3A8, kNone);
    Store32(kFileTransfer8B3AC, 0);
    Store32(kFileTransfer8B3B0, 0);
    // Nothing is known about any file
    Call(ctx, base, memory_fill, kFileTransfer8A128, 0u, 4736u);
    // The list of the player's own files on the server isn't known
    Store32(kFileTransfer8B608, 0);
    // Clear 8 words
    SetToZero(kFileTransfer8B60C, 32);
    // The first version of the list; it isn't old yet
    Store32(kFileShareVersion, 1);
    Store8(kFileShareIsOld, 0);
    Store32(kFileTransfer8CA3C, 0);
    Store32(kFileTransfer8CA40, kNone);
    Store32(kFileTransfer8CA44, 0);
    Store32(kFileTransfer8CA48, 0);
    Store32(kFileTransfer8CA50, 0);
    // Clear 8 words
    SetToZero(kFileTransfer8CA54, 32);
    // Nothing was counted yet
    Store32(kFileTransfer8CA7C, 0);
    Store32(kFileTransfer8CA80, 0);
    Store32(kFileTransfer8CA84, 0);
    return kFileTransfers;
})

// Says whether files may be sent now: only in the main menu, when all users are ready and there is something to send.
//   In:  r3 transfer: the state of the transfers
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823B7A18, file_transfer_may_run, {
    const uint32_t transfer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(transfer) == 0)
        return 0;
    constexpr uint32_t kMainMenu = 3;
    if (!True(Call(ctx, base, game_in_progress)) || Load32(TlsSlot(ctx, kGame) + 16) != kMainMenu)
        return 0;
    // +4216: how many files wait
    return True(Call(ctx, base, local_users_are_all_ready)) && int32_t(Load32(transfer + 4216)) > 0 ? 1 : 0;
})

// Tells the players that sending or fetching a file went wrong.
//   In:  r3 transfer: the state of the transfers
//        r4 isGivenUp: 1 if it isn't tried again
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823B7AA0, file_transfer_show_result, {
    const uint32_t transfer = ctx.r3.u32, isGivenUp = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t left = 0;
    // It will be tried again: say so, but only once
    if (Load8(transfer + 10) == 0 && !True(isGivenUp))
        left = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesTransferFailed, 0u, 0u, 255u, 0u, 0u);
    else
    {
        left = transfer;
        // The file is given up: that is said every time
        if (True(isGivenUp))
        {
            left = Call(ctx, base, player_message_show, kPlayerMessages, alerts::kOnlineFilesTransferFailedCancelling, 0u, 0u,
                255u, 0u, 0u);
        }
    }
    // +9: it went wrong, +10: the players were told
    Store8(transfer + 9, 1);
    Store8(transfer + 10, 1);
    return left;
})

// Makes the path of a file that waits to be sent: folder, name and ending.
//   In:  r3 reference: gets the path
//        r4 name: the name of the file
//        r5 ending: its ending
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823B7DC0, upload_file_make_reference, {
    const uint32_t reference = ctx.r3.u32, name = ctx.r4.u32, ending = ctx.r5.u32;
    GuestFrame frame(ctx, base, 272);
    Store8(frame.Address(0), 0);
    Call(ctx, base, text_print_256, frame.Address(0), kTextSSS, kTextCache1UploadQueue, name, ending);
    return Call(ctx, base, file_reference_make, reference, frame.Address(0), 0u);
})

// Notes in the list of the files that wait that one of them has changed, and sorts the list again. If another thread uses the list, that
// is only noted for later.
//   In:  r3 the list: 320 bytes for each file, +5120 how many
//        r4 path: the path of the file
//        r5 state: its new state
//   Out: r3 = a leftover
H3_REPLACE_INT(823BB528, file_list_note_change, {
    constexpr uint32_t kFileSize = 320, kLetters = 256;
    const uint32_t list = ctx.r3.u32, path = ctx.r4.u32, state = ctx.r5.u32;
    const double progress = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t isTaken = frame.Address(0), lock = frame.Address(8), name = frame.Address(16);
    // Not for longer than a second
    Store8(isTaken, 0);
    uint32_t answer = Call(ctx, base, memory_lock_try_one_second, lock, 0u, 0u, isTaken);
    if (Load8(isTaken) == 0)
        Store8(list + 5128, 1);
    else
    {
        // Look for the file by its path. Each file {the path, .., +300 its state, .., +316 how much of it is done}
        const auto IsThisOne = [&](uint32_t file) {
            Call(ctx, base, csstrncpy, name, file, kLetters);
            Store8(name + kLetters - 1, 0);
            return Call(ctx, base, game_strncmp, name, path, kLetters) == 0;
        };
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + 5120)); ++i)
        {
            const uint32_t file = list + i * kFileSize;
            if (!IsThisOne(file))
                continue;
            // (it is asked again whether there are so many files)
            if (int32_t(i) < int32_t(Load32(list + 5120)))
            {
                StoreFloat(file + 316, progress);
                Store32(file + 300, state);
            }
            break;
        }
        // Keep the list in order
        answer = Call(ctx, base, crt_sort, list, Load32(list + 5120), kFileSize, kDataBC708);
    }
    // Others may use it again
    return Load8(lock + 4) != 0 ? Call(ctx, base, lock_release, Load32(lock)) : answer;
})

// Copies the facts about one of the 16 places for files that a player shares.
//   In:  r3 share: the places of the player
//        r4 slot: which place
//        r5 facts: gets the facts (296 bytes)
//   Out: r3 = 1, or 0 if there is no such place
H3_REPLACE_INT(823BB638, file_share_get_slot, {
    const uint32_t share = ctx.r3.u32, slot = ctx.r4.u32, facts = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 29u);
    uint32_t isFound = 0;
    // There are only 16 places. Each takes 320 bytes, and its facts begin at +24
    if (slot <= 15)
    {
        Call(ctx, base, memory_copy, facts, slot * 320 + share + 24, 296u);
        if (slot != 0)
        {
            const uint32_t kind = Load32(facts + 276);
            // A file at any other place than the first one isn't being sent now: what goes on becomes "waits" (1) or "is over" (5)
            switch (kind)
            {
            case 2:
            case 3:
            case 4:
                Store32(facts + 276, 1);
                break;
            case 6:
            case 7:
            case 8:
                Store32(facts + 276, 5);
                break;
            }
            StoreFloat(facts + 292, Real(kZero));
        }
        isFound = 1;
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, 29u);
    return isFound;
})

// Stops a request to the server, and clears its state.
//   In:  r3 the request: +16 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823BB7C0, file_request_cancel, {
    const uint32_t request = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t number = Load32(request + 16);
    // Nothing runs
    if (number == 0)
        return request;
    // Take it out of the list of requests to the server
    const uint32_t wasRemoved = Call(ctx, base, server_queue_remove, kWebQueue, number);
    // No number, no answer; 3 = "stopped"
    Store32(request + 16, 0);
    Store64(request, 0);
    Store64(request + 8, 0);
    Store32(request + 20, 3);
    Store64(request + 16408, 0);
    Store32(request + 16416, 0);
    Store32(request + 16420, 0);
    return wasRemoved;
})

// Reads the first 592 bytes of a file.
//   In:  r3 the file
//        r4 header: gets the bytes
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823BC338, file_read_header, {
    const uint32_t file = ctx.r3.u32, header = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kForReading = 1, kHeadSize = 592;
    // Open the file. If that isn't possible there is nothing to read
    Store32(frame.Address(0), 0);
    if (!True(Call(ctx, base, file_open, file, kForReading, frame.Address(0))))
        return 0;
    // All 592 bytes at once, or it counts as not read
    const uint32_t wasRead = Call(ctx, base, file_read_bytes, file, kHeadSize, 1u, header);
    Call(ctx, base, file_close, file);
    return True(wasRead) ? 1 : 0;
})

// Writes the first 592 bytes of a file.
//   In:  r3 the file
//        r4 header: the bytes
//   Out: r3 = 1 if it went well
H3_REPLACE_INT(823BC3A8, file_write_header, {
    const uint32_t file = ctx.r3.u32, header = ctx.r4.u32;
    constexpr uint32_t kReadAndWrite = 3, kHeaderBytes = 592, kBufferBytes = 4096;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4160);
    const uint32_t errorAt = frame.Address(0), writer = frame.Address(16), buffer = frame.Address(32);
    Store32(errorAt, 0);
    if (!True(Call(ctx, base, file_open, file, kReadAndWrite, errorAt)))
        return 0;
    // Files are written in whole blocks. {the file, a buffer on the stack, its size, how much is in it}
    Store32(writer, file);
    Store32(writer + 4, buffer);
    Store32(writer + 8, kBufferBytes);
    Store32(writer + 12, 0);
    // (The second function writes what is still in the buffer)
    const bool isDone = True(Call(ctx, base, file_writer_write, writer, header, kHeaderBytes)) && True(Call(ctx, base, write_buffer_flush, writer));
    Call(ctx, base, file_close, file);
    return isDone ? 1 : 0;
})

// Ends the copying of a file: closes both files, and gives the picture that was shown for it back.
//   In:  r3 copy: the state of the copying
//   Out: r3 = a leftover
H3_REPLACE_INT(823BC670, file_copy_end, {
    const uint32_t copy = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t left = copy;
    // +12: the first file is open
    if (Load8(copy + 12) != 0)
    {
        const uint32_t leftFirst = Call(ctx, base, file_close, Load32(copy + 4));
        Store8(copy + 12, 0);
        left = leftFirst;
    }
    // +13: the second one is open
    if (Load8(copy + 13) != 0)
    {
        const uint32_t leftSecond = Call(ctx, base, file_close, Load32(copy + 8));
        Store8(copy + 13, 0);
        left = leftSecond;
    }
    const uint32_t picture = Load32(copy + 20);
    if (picture == kNone)
        return left;
    // (Each user has 672 bytes about their stored files)
    const uint32_t leftFree = Call(ctx, base, content_file_let_go, Load32(copy + 16) * 672 + kStoredFiles, picture, 0u);
    Store32(copy + 20, kNone);
    return leftFree;
})

// Writes what is left in the buffer, and gives the file its exact size. Files are written in whole blocks; if the size doesn't end with
// a block, the last one is read again so that it can be written later.
//   In:  r3 writer: +0 the file, +4 the buffer, +8 the size of a block, +12 how much is in the buffer
//        r4 size: the wanted size
//   Out: r3 = 1 if it went well
// (name unconfirmed)
H3_REPLACE_INT(823BC748, file_writer_finish, {
    const uint32_t writer = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t isGood = 1;
    // Write the last block, even if it isn't full
    if (int32_t(Load32(writer + 12)) > 0)
    {
        const uint32_t wasWritten = Call(ctx, base, file_write, Load32(writer), Load32(writer + 8), Load32(writer + 4));
        Store32(writer + 12, 0);
        isGood = wasWritten;
    }
    if (!True(isGood))
        return 0;
    const uint32_t blockSize = Load32(writer + 8);
    const uint32_t file = Load32(writer);
    // Now the file is as long as whole blocks. +268 is how long it is
    if (Load32(file + 268) == size)
        return 1;
    // (A block is 2, 4, 8, .. bytes; so "& ~(size - 1)" rounds down to whole blocks)
    const uint32_t blockMask = blockSize - 1;
    const uint32_t wholeBlocks = size & ~blockMask;
    const uint32_t wasSet = Call(ctx, base, file_set_position, file, wholeBlocks, 1u);
    if (!True(wasSet))
        return 0;
    // A part of a block follows: have it in the buffer again
    if (wholeBlocks == size)
        return 1;
    const uint32_t wasRead = Call(ctx, base, file_writer_load_block, writer);
    if (True(wasRead))
    {
        Store32(writer + 12, size - wholeBlocks);
        return 1;
    }
    return 0;
})

// Looks for a text in an answer of the server, and gives it with two bytes for each letter.
//   In:  r3 answer: the answer of the server
//        r4 name: the name of the text
//        r5 text: gets the text (256 letters)
//   Out: r3 = 1 if it is there
H3_REPLACE_INT(823BC8E0, server_text_get, {
    const uint32_t answer = ctx.r3.u32, name = ctx.r4.u32, text = ctx.r5.u32;
    GuestFrame frame(ctx, base, 544);
    // At most 256 letters
    const uint32_t isFound = Call(ctx, base, text_reader_get_wide_text, answer, name, frame.Address(0), 256u);
    if (True(isFound))
    {
        Call(ctx, base, wide_string_copy_256, text, frame.Address(0));
        return 1;
    }
    return 0;
})

// Sets up what this console knows about all consoles of a match. The kind follows from whether the match is on a network, and whether
// this console is the host.
//   In:  r3 world: gets the facts: +8 the kind
//        r4 networkKind: the kind of the network match
//        r5 playbackKind: 0, or the kind of the film that is played
//        r6 forgetsTime: 1 to begin with step 0
//        r7 shared: handed on to the parts for a match that the host decides
//        r8 watcher: who gets the news
//        r9 distributed: the memory for shared things, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(823BC948, simulation_world_begin, {
    // How the consoles of a match work together. "Synchronous": every console calculates the whole match from the players' buttons
    // (campaign and firefights). "Distributed": the host decides, and tells the others what happens to each object (multiplayer)
    using h3::native::simulation_world::kLocal, h3::native::simulation_world::kLocalFilm, h3::native::simulation_world::kSynchronousHost;
    using h3::native::simulation_world::kSynchronousClient, h3::native::simulation_world::kFilmHost, h3::native::simulation_world::kFilmClient;
    using h3::native::simulation_world::kDistributedHost, h3::native::simulation_world::kDistributedClient;
    const uint32_t world = ctx.r3.u32, networkKind = ctx.r4.u32, playbackKind = ctx.r5.u32, forgetsTime = ctx.r6.u32;
    const uint32_t shared = ctx.r7.u32, watcher = ctx.r8.u32, distributed = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Clear = [](uint32_t begin, uint32_t end) {
        for (uint32_t at = begin; at < end; at += 4)
            Store32(at, 0);
    };
    const auto KindOf = [&]() -> uint32_t {
        if (playbackKind != 0)
            return playbackKind == 1 ? kLocalFilm : playbackKind == 2 ? kFilmHost : kFilmClient;
        switch (networkKind)
        {
        case h3::native::simulation::kLocal: return kLocal;
        case h3::native::simulation::kSynchronousClient: return kSynchronousClient;
        case h3::native::simulation::kSynchronousServer: return kSynchronousHost;
        case h3::native::simulation::kClient: return kDistributedClient;
        default: return kDistributedHost;
        }
    };
    Store32(world, watcher);
    Store32(world + 8, KindOf());

    // Nothing has happened yet
    Store32(world + 24, 0);
    Store8(world + 36, 0);
    Store8(world + 37, 0);
    Store8(world + 54, 0);
    Store8(world + 48, 0);
    if (True(forgetsTime))
    {
        Store32(world + 40, 0);
        Store32(world + 44, kNone);
    }
    Store8(world + 51, 0);
    Store8(world + 52, 0);
    Store8(world + 55, 0);
    Store8(world + 53, 0);
    Store32(world + 56, 0);
    const uint32_t now = Now(ctx, base);
    const uint32_t kind = Load32(world + 8);
    Store32(world + 60, now);
    Store32(world + 64, 0);
    Store32(world + 68, 0);
    Store32(world + 76, 0);
    Store32(world + 72, 128);
    Store32(world + 80, kNone);

    // Distributed: the parts that send, and that know the objects and the events. They lie one after the other in one piece of memory,
    // and point to each other: {+0 address of "objects", +4 the 15 other senders, +68 which numbers are used, +4168 "queue",
    // +4248 "objects", +45224 "events"}
    if (h3::native::simulation_world::IsDistributed(kind))
    {
        // All places for senders are free, and no number is used yet
        Store32(world + 4, distributed);
        Store32(distributed, 0);
        Store32(distributed + 64, 0);
        Clear(distributed + 4, distributed + 64);
        Call(ctx, base, memory_fill, distributed + 68, 0u, 4096u);
        Store32(distributed + 4164, 0);

        // What waits to be sent
        const uint32_t owner = Load32(world + 4), queue = owner + 4168;
        Store32(queue, owner);
        Store32(queue + 4, 0);
        Store32(queue + 8, 0);
        Call(ctx, base, memory_fill, queue + 12, 0u, 60u);
        Store32(queue + 72, 0);
        Store32(queue + 76, 0);

        // What the consoles know about the objects of the match {(byte) 1: it is ready, .., +4 the world, +8 its owner, +12 shared}
        const uint32_t owner2 = Load32(world + 4), objects = owner2 + 4248;
        Store8(objects + 1, 0);
        Store32(objects + 4, world);
        Store32(objects + 12, shared);
        Store32(objects + 8, owner2);
        Store32(owner2, objects);
        Call(ctx, base, shared_things_reset, objects);
        Store8(objects, 1);

        // And what has happened to them: shots, damage, sounds {the same, but +8 the queue, +16 the objects}
        const uint32_t owner3 = Load32(world + 4), events = owner3 + 45224;
        Store32(events + 4, world);
        Store32(events + 12, shared);
        Store32(events + 8, owner3 + 4168);
        Store32(events + 16, owner3 + 4248);
        Store32(owner3 + 4172, events);
        Store8(events, 1);
    }

    // Synchronous, or a film: the ticks that come from elsewhere and wait here until they are calculated
    const uint32_t kindNow = Load32(world + 8);
    if (h3::native::simulation_world::IsSynchronous(kindNow))
        Store32(world + 5012, kNone);
    if (!h3::native::simulation_world::RepeatsSteps(kindNow))
    {
        // Two lists of messages for the next tick {1 (byte): they are open, +4 six numbers}
        Clear(world + 5048, world + 5072);
        Store8(world + 5044, 1);
        Clear(world + 5076, world + 5100);
        Store8(world + 5072, 1);
    }
    if (h3::native::simulation_world::RepeatsSteps(Load32(world + 8)))
    {
        Clear(world + 5028, world + 5044);
        Call(ctx, base, simulation_free_waiting_steps, world);
    }
    // Nobody is there yet: wait for the host
    Store32(world + 84, 0);
    Call(ctx, base, memory_fill, world + 88, 0u, 60u);
    Store8(world + 12, 0);
    Store32(world + 20, kNone);
    return Call(ctx, base, simulation_wait_for_host_begin, world);
})

// At the end of a level: takes back everything that was not yet sent, and forgets the shared things.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = a leftover
H3_REPLACE_INT(823BCC90, simulation_world_reset, {
    constexpr uint32_t kSenders = 15;  // so many kinds of shared things, and so many kinds of events: each has its own sender
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = Load32(world + 8);
    // Nothing was asked, and nobody waits
    for (const uint32_t mark : {37u, 48u, 51u, 52u, 53u})
        Store8(world + mark, 0);
    // Kinds that send the whole state of the match
    if (h3::native::simulation_world::IsDistributed(kind))
    {
        const uint32_t distributed = Load32(world + 4);
        for (uint32_t i = 0; i < kSenders; ++i)
            if (const uint32_t sender = Load32(distributed + 4 + i * 4); sender != 0)
                Call(ctx, base, thing_sender_reset, sender);
        // Forget which things there are
        Call(ctx, base, memory_fill, distributed + 68, 0u, 4096u);
        Store32(distributed + 4164, 0);
        const uint32_t eventSenders = Load32(world + 4) + 4180;
        for (uint32_t i = 0; i < kSenders; ++i)
            if (const uint32_t sender = Load32(eventSenders + i * 4); sender != 0)
                Call(ctx, base, event_sender_reset, sender);
        Call(ctx, base, shared_things_reset, Load32(world + 4) + 4248);
        Call(ctx, base, entities_forget_shared);
        Call(ctx, base, simulation_forget_player_updates, world);
    }
    // Consoles that decide themselves: no message waits any more. The others: no step waits any more
    uint32_t answer = world;
    if (!simulation_world::RepeatsSteps(Load32(world + 8)))
        answer = Call(ctx, base, message_list_empty, world + 5072);
    // Back to the first state
    if (Load8(world + 36) != 0)
        Store8(world + 36, 0);
    if (simulation_world::RepeatsSteps(Load32(world + 8)))
        answer = Call(ctx, base, simulation_free_waiting_steps, world);
    return answer;
})

// Ends a network match: all other consoles are forgotten, and all messages that wait are thrown away.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823BCDE8, simulation_world_end, {
    constexpr uint32_t kOthers = 84;                                // how many other consoles; behind it the list of them
    constexpr uint32_t kImportantQueue = 5044, kOtherQueue = 5072;  // events that wait. The first byte of each: 1 in use
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, session_stop, world);
    // Take one console after the other away, the last one first
    while (int32_t(Load32(world + kOthers)) > 0)
        Call(ctx, base, simulation_view_delete, Load32(world + kOthers + Load32(world + kOthers) * 4));
    Call(ctx, base, session_slots_clear, world);
    Call(ctx, base, simulation_forget_player_updates, world);

    uint32_t answer = world;
    // 7 and 8: a match in which the consoles share the things of the level
    if (const uint32_t kind = Load32(world + 8); h3::native::simulation_world::IsDistributed(kind))
    {
        // Two lists {(byte) in use, .., +4, +8, +12}: what was sent to the others, and the shared things
        const auto Close = [](uint32_t list) {
            Store32(list + 4, 0);
            Store32(list + 8, 0);
            Store32(list + 12, 0);
            Store8(list, 0);
        };
        const uint32_t sent = Load32(world + 4) + 45224;
        Store32(Load32(sent + 8) + 4, 0);
        Close(sent);
        const uint32_t sharedThings = Load32(world + 4) + 4248;
        Call(ctx, base, shared_things_reset, sharedThings);
        Store32(Load32(sharedThings + 8), 0);
        Close(sharedThings);
        answer = Call(ctx, base, entities_forget_shared);
    }

    if (simulation_world::RepeatsSteps(Load32(world + 8)))
        answer = Call(ctx, base, simulation_free_waiting_steps, world);  // steps that wait
    else
        for (const uint32_t queue : {world + kImportantQueue, world + kOtherQueue})
        {
            if (Load8(queue) == 0)
                continue;
            answer = Call(ctx, base, message_list_empty, queue);
            Store8(queue, 0);
        }
    // No session, no kind: there is no match any more
    Store32(world, 0);
    Store32(world + 4, 0);
    Store32(world + 8, 0);
    return answer;
})

// Tells all other consoles that the film goes on at another place.
//   In:  r3 world: what this console knows about the match
//        r4 first, r5 second, r6 third: the three numbers of the message
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823BD1F8, simulation_tell_film_jump, {
    const uint32_t world = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, kind = Load32(world + 8);
    constexpr uint32_t kFilmJumps = 39, kClients = 1 << 2, kMessageBytes = 12;  // (the second one: a kind of view)
    GuestFrame frame(ctx, base, 80);
    // Only the host tells it
    if (kind == simulation_world::kSynchronousClient || kind == simulation_world::kFilmClient || kind == simulation_world::kDistributedClient)
        return world;
    const uint32_t viewAt = frame.Address(0), walk = frame.Address(8), message = frame.Address(16);
    Store32(walk, kClients);
    Store32(walk + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, walk, viewAt)))
    {
        Store32(message, first);
        Store32(message + 4, second);
        Store32(message + 8, third);
        Call(ctx, base, simulation_view_send, Load32(viewAt), kFilmJumps, kMessageBytes, message, 0u);
    }
    return ctx.r3.u32;
})

// Sets which step of the match comes next. If other steps were waiting already, they are thrown away when that is wanted or needed.
//   In:  r3 world: what this console knows about the match
//        r4 step: the number of the step
//        r5 forgets: 1 to throw waiting steps away
//   Out: r3 = a leftover
H3_REPLACE_INT(823BD2C8, simulation_set_next_step, {
    constexpr uint32_t kFirstWaiting = 5036;  // the list of steps that wait
    constexpr uint32_t kListBegins = 5016;    // from which step on the list goes
    const uint32_t world = ctx.r3.u32, step = ctx.r4.u32, forgets = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = Load32(world + 8);
    Store32(world + 40, step);
    uint32_t answer = world;
    // Only a console that repeats what others (or a film) have decided has steps that wait
    if (simulation_world::RepeatsSteps(kind))
    {
        bool mayStay = false;
        if (const uint32_t first = True(forgets) ? 0 : Load32(world + kFirstWaiting); first != 0)
        {
            // The first one holds the whole state of the match, or it is just the step that comes next: it can be used
            mayStay = Load32(first) != 0 || Load32(first + 4) == step;
            if (!mayStay)
                Call(ctx, base, simulation_tell_ready, world, 0u);
        }
        if (!mayStay)
        {
            answer = Call(ctx, base, simulation_free_waiting_steps, world);
            Store32(world + 5020, kNone);  // which steps came last: none
            Store32(world + 5024, kNone);
        }
        Store32(world + kListBegins, step);
    }
    // The number of the next step is known now
    Store8(world + 36, 1);
    return answer;
})

// Forgets all other consoles of a match.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = a leftover
H3_REPLACE_INT(823BD5A0, simulation_delete_all_views, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kAllKinds = kNone;  // one bit for each kind of connection
    const uint32_t found = frame.Address(0), search = frame.Address(8);
    Store32(search, kAllKinds);
    Store32(search + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, search, found)))
        Call(ctx, base, simulation_view_delete, Load32(found));
    return 0;
})

// Gives one bit for each of the 16 players who take part in the match.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_INT(823BD7A8, simulation_get_players_in_match, {
    const uint32_t world = ctx.r3.u32;
    constexpr uint32_t kPlayers = 148, kPlayerSize = 160, kTakesPart = 33, kMostPlayers = 16;  // {who (-1: nobody), .., +33 1 if they take part}
    uint32_t bits = 0;
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if (const uint32_t player = world + kPlayers + i * kPlayerSize; Load32(player) != kNone && Load8(player + kTakesPart) != 0)
            bits |= ShiftBit(i);
    return bits;
})

// Looks how many steps the slowest of the other consoles is behind.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = the number of steps
H3_REPLACE_INT(823BD860, simulation_get_steps_behind, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Go through all clients
    Store32(frame.Address(8), 4);
    Store32(frame.Address(12), 0);
    uint32_t most = 0;
    while (True(Call(ctx, base, masked_entry_next, world, frame.Address(8), frame.Address(0))))
    {
        const uint32_t view = Load32(frame.Address(0));
        // +124: it has told how far it is, +136: which step it has done last
        if (Load8(view + 124) == 0)
            continue;
        const uint32_t viewStep = Load32(view + 136);
        if (viewStep == kNone)
            continue;
        const uint32_t step = Load32(world + 40);
        const uint32_t difference = step - viewStep;
        const uint32_t behind = difference - 1;
        if (int32_t(behind) > int32_t(most))
            most = behind;
    }
    return most;
})

// Gets a message with one step of a match, and puts it at the end of the steps that wait. The second kind of message ends a film.
//   In:  r3 world: what this console knows about the match
//        r4 kind: 0 a step, 1 the end of the film
//        r5 first: a number that belongs to the step
//        r6 step: the number of the step
//   Out: r3 = 1 if all is well
// (name unconfirmed)
H3_REPLACE_INT(823BDC90, simulation_step_receive, {
    const uint32_t world = ctx.r3.u32, kind = ctx.r4.u32, first = ctx.r5.u32, step = ctx.r6.u32;
    constexpr uint32_t kStep = 0, kEndOfFilm = 1, kBlockBytes = 5320, kGoesOn = 4;  // (the last one: a state of the world)
    GuestFrame frame(ctx, base, 48);
    if (kind == kEndOfFilm)
    {
        // Is a film being watched, and not over yet?
        const uint32_t game = TlsSlot(ctx, kGame);
        const bool isRunning = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
        if (isRunning && True(Call(ctx, base, game_is_playback)) && !True(Call(ctx, base, game_is_playback_not_3)))
            Call(ctx, base, film_end);
        return 1;
    }
    if (kind != kStep)
        return 0;
    // It can't be used: say which step we want
    if (True(Call(ctx, base, simulation_host_has_failed, world)) || Load32(world + 24) != kGoesOn || Load8(world + 36) == 0)
    {
        Call(ctx, base, simulation_tell_ready, world, 0u);
        return 0;
    }
    // Make an entry for it {1 = it comes from a message, .., +5304 0, +5308 the number that belongs to it, +5312 which step, +5316 the next one}
    const uint32_t entry = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), kBlockBytes);
    if (entry == 0)
    {
        // No memory: from now on this console doesn't know everything any more
        Store8(kSimulationLostEvents, 1);
        return 0;
    }
    // Put it behind the last one that waits
    const uint32_t last = Load32(world + 5040);
    Store32(last == 0 ? world + 5036 : last + 5316, entry);
    Store32(entry + 5304, 0);
    Store32(entry + 5316, 0);
    Store32(entry + 5308, first);
    Store32(entry + 5312, step);
    Store32(entry, 1);
    Store32(world + 5040, entry);
    Store32(world + 5020, 1);
    Store32(world + 5024, step);
    Store32(world + 5028, Load32(world + 5028) + 1);
    return 1;
})

// The host begins to bring another console into the match, or takes it out again.
//   In:  r3 world: what this console knows about the match
//        r4 view: what is known about the other console: +48 how far it is, +52 the number of the attempt
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823BED30, simulation_view_begin_joining, {
    const uint32_t world = ctx.r3.u32, view = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Load32(view + 48);
    // 1: waits, 2: is joining. It is joining already
    if (state == 2)
        return world;
    // It waits and is ready (1 at +56): let it in. Every attempt has a number
    if (!(state != 1 || Load32(view + 56) != 1))
    {
        const uint32_t attempt = Load32(world + 64);
        Store32(world + 64, attempt + 1);
        // The numbers are used up
        if (int32_t(attempt) < 0)
            return Call(ctx, base, simulation_view_give_up, view, 7u);
        if (Load32(view + 48) == 2 && Load32(view + 52) == attempt)
            return world;
        Store32(view + 48, 2);
        Store32(view + 52, attempt);
        Call(ctx, base, simulation_view_send_state, view);
        return Call(ctx, base, simulation_view_update_state, view);
    }
    if (state == 1)
        return world;
    // Otherwise: back to waiting
    Store32(view + 48, 1);
    Store32(view + 52, kNone);
    Call(ctx, base, simulation_view_send_state, view);
    return Call(ctx, base, simulation_view_update_state, view);
})

// At the start of a round: all other consoles that are in the match must report again.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823BEEB0, simulation_begin_round_for_views, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // 4: the match runs
    if (Load32(world + 24) != 4)
        return world;
    Store32(frame.Address(0), 0);
    Store32(frame.Address(8), 20);
    Store32(frame.Address(12), 0);
    while (True(Call(ctx, base, masked_entry_next, world, frame.Address(8), frame.Address(0))))
    {
        const uint32_t view = Load32(frame.Address(0));
        // Without a fault, and 5 = plays: back to 4
        if (Load32(view + 44) == 0 && Load32(view + 48) == 5)
            Call(ctx, base, simulation_view_set_state, view, 4u, Load32(view + 52));
    }
    return Call(ctx, base, simulation_wait_for_consoles_begin, world, Load32(Load32(world) + 28));
})

// Forgets the last news about all 16 players.
//   In:  r3 world: what this console knows about the match
// (name unconfirmed)
H3_REPLACE_INT(823BF0A0, simulation_forget_player_updates, {
    const uint32_t world = ctx.r3.u32;
    constexpr uint32_t kNews = 2708, kNewsSize = 144, kMostPlayers = 16;  // {who (-1: nothing known), the step, bits}
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if (const uint32_t news = world + kNews + i * kNewsSize; Load32(news) != kNone)
        {
            Store32(news, kNone);
            Store32(news + 4, kNone);
            Store32(news + 8, 0);
        }
    return ctx.r3.u32;
})

// On a console that isn't the host: says whether the connection to the host has a fault.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823BF1C8, simulation_host_has_failed, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = Load32(world + 8);
    // Only for those that follow a host and calculate everything themselves: find the connection to it
    if (kind != h3::native::simulation_world::kSynchronousClient && kind != h3::native::simulation_world::kFilmClient)
        return 0;
    Store32(frame.Address(0), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(8), 10);
    Call(ctx, base, masked_entry_next, world, frame.Address(8), frame.Address(0));
    if (Load32(frame.Address(0)) == 0)
        return 0;
    Store32(frame.Address(0), 0);
    Store32(frame.Address(8), 10);
    Store32(frame.Address(12), 0);
    Call(ctx, base, masked_entry_next, world, frame.Address(8), frame.Address(0));
    // +156: -1 as long as nothing has gone wrong
    return ((Load32(Load32(frame.Address(0)) + 156) + 1) != 0 ? 1u : 0u);
})

// Throws all steps of the match away that wait to be calculated.
//   In:  r3 world: what this console knows about the match: +5036 the first step that waits
H3_REPLACE_INT(823BF2D0, simulation_free_waiting_steps, {
    // A step {what kind it is, .., +5236 and +5264 lists of messages: 1 (byte) when they are open, .., +5316 the next one}
    constexpr uint32_t kFirst = 5036, kNext = 5316, kOwnsLists = 0;
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t size = frame.Address(0);
    for (uint32_t step = Load32(world + kFirst); step != 0;)
    {
        const uint32_t next = Load32(step + kNext);
        if (Load32(step) == kOwnsLists)
            for (const uint32_t messages : {step + 5236, step + 5264})
                if (Load8(messages) != 0)
                {
                    Call(ctx, base, message_list_empty, messages);
                    Store8(messages, 0);
                }
        // Give its memory back. The heap is an object of its own: function 1 tells how big a piece is (the original asks, but does
        // nothing with it), and function 0 takes it back. +4 counts the pieces in use
        const uint32_t heap = Load32(Load32(kNetworkHeap));
        if (!True(CallMethod(ctx, base, heap, 4, step, size)))
            Store32(size, kNone);
        const uint32_t heapNow = Load32(kNetworkHeap), object = Load32(heapNow);
        CallMethod(ctx, base, object, 0, step, kNone);
        Store32(heapNow + 4, Load32(heapNow + 4) - 1);
        step = next;
    }
    // Nothing waits any more: no first step, no last one, and no numbers of ticks
    Store32(world + kFirst, 0);
    Store32(world + 5040, 0);
    Store32(world + 5028, 0);
    Store32(world + 5032, 0);
    Store32(world + 5020, kNone);
    Store32(world + 5024, kNone);
    Store32(world + 5016, 0);
    return ctx.r3.u32;
})

// Looks for what is known about another console, by its number.
//   In:  r3 world: what this console knows about the match
//        r4 console: the number of the console
//   Out: r3 = the facts, or 0
H3_REPLACE_INT(823BF4A8, simulation_find_view, {
    const uint32_t world = ctx.r3.u32, console = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kToClients = 20, kNumber = 32;  // kinds of connections, one bit each; and the number of a console
    const uint32_t found = frame.Address(0), search = frame.Address(8);
    Store32(search, kToClients);
    Store32(search + 4, 0);
    while (True(Call(ctx, base, masked_entry_next, world, search, found)))
        if (const uint32_t view = Load32(found); Load32(view + kNumber) == console)
            return view;
    return 0;
})

// Sets the rules, the scripts and the results of a match to their beginning, on a console of a network game.
//   In:  r3 leftover: only returned
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823BFA48, simulation_begin_match_again, {
    constexpr uint32_t kMultiplayer = 2, kDistributedClient = 4, kDistributedHost = 5, kPlacesToSpawn = 0x10538, kVariant = 120;
    GuestFrame frame(ctx, base, 32);
    const auto MatchIsRunning = [&] { return True(Call(ctx, base, game_engine_is_running)); };
    // Only where the host decides and tells the others what happens
    const uint32_t simulation = Load8(TlsSlot(ctx, kGame) + 20);
    if (simulation != kDistributedClient && simulation != kDistributedHost)
        return ctx.r3.u32;
    const bool hasRules = Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && MatchIsRunning();
    // The scripts of the level begin again, and its objects are placed again
    Call(ctx, base, script_forget_level_values);
    Call(ctx, base, hs_runtime_initialize_for_new_map);
    Call(ctx, base, objects_place_automatic, Load32(TlsSlot(ctx, kGame) + 16), 1u);
    Call(ctx, base, objects_place_for_parts, 0u);
    if (hasRules)
    {
        // The objects that the forged map adds or takes away
        Call(ctx, base, clean_up_lists_make_empty, TlsSlot(ctx, tls::kGameEngineGlobals) + kPlacesToSpawn);
        Call(ctx, base, map_variant_match_with_level, TlsSlot(ctx, tls::kGameEngineGlobals) + kVariant);
    }
    if (MatchIsRunning())
        Call(ctx, base, match_round_begin);
    // The results are written anew, but not while a film is watched
    if (MatchIsRunning() && !True(Call(ctx, base, game_is_playback)))
    {
        Store8(kKeepsStatistics, 1);
        Store8(kStatisticsAreFixed, 0);
        Call(ctx, base, match_statistics_match_players);
        Call(ctx, base, match_statistics_note_teams);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// Begins to wait for other consoles, and notes the time.
//   In:  r3 world: what this console knows about the match
//        r4 consoles: which consoles (one bit each)
//   Out: r3 = the time
H3_REPLACE_INT(823BFD00, simulation_wait_for_consoles_begin, {
    const uint32_t world = ctx.r3.u32, consoles = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kWaits = 3, kSince = 28, kFor = 32;
    Call(ctx, base, simulation_set_wait_state, world, kWaits);
    // The present time; it may be held still
    const uint32_t now = Now(ctx, base);
    Store32(world + kFor, Load32(world + kFor) | consoles);
    Store32(world + kSince, now);
    return now;
})

// Lets the match run, after all consoles are ready.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823BFD70, simulation_run_begin, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isSet = Load8(world + 36);
    Store32(world + 56, 0);
    // +36: the next step is known already, so first do what was missed
    if (isSet != 0)
    {
        Call(ctx, base, simulation_catch_up, world, 0u);
        const uint32_t left = Call(ctx, base, simulation_set_wait_state, world, 4u);
        Store32(world + 28, 0);
        return left;
    }
    // Otherwise begin with the step at +40
    Call(ctx, base, simulation_set_next_step, world, Load32(world + 40), 1u);
    const uint32_t leftNow = Call(ctx, base, simulation_set_wait_state, world, 4u);
    Store32(world + 28, 0);
    return leftNow;
})

// Begins to wait for the host, and notes the time.
//   In:  r3 world: what this console knows about the match
//   Out: r3 = the time, or a leftover if it waits already
H3_REPLACE_INT(823BFDE0, simulation_wait_for_host_begin, {
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Waits already
    if (Load32(world + 24) == 2)
        return world;
    Call(ctx, base, simulation_set_wait_state, world, 2u);
    // While the clock is held for the whole picture, take that time
    const uint32_t now = Now(ctx, base);
    Store32(world + 28, now);
    return now;
})

// Takes memory for an event that shall be sent. Events that aren't so important are left out when too much waits already.
//   In:  r3 world: what this console knows about the match
//        r4 kind: the kind of event
//        r5 size: how many bytes
//        r6 blockAt: gets the memory, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(823BFE40, simulation_queue_make_room, {
    // One bit for each kind of event: 7 to 10 are important and have a queue of their own; 4 to 6 always go into the other one
    constexpr uint32_t kImportant = 0x780, kAlways = 0x70;
    constexpr uint32_t kImportantQueue = 5044, kOtherQueue = 5072;
    const uint32_t world = ctx.r3.u32, kind = ctx.r4.u32, size = ctx.r5.u32, blockAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // 2, 4, 5 and 6: this console only plays what others (or a film) decide, and sends no events
    const uint32_t worldKind = Load32(world + 8);
    if (h3::native::simulation_world::RepeatsSteps(worldKind))
        return world;
    Store32(blockAt, 0);
    const uint32_t kindBit = ShiftBit(kind);
    const auto Add = [&](uint32_t queue) {
        const uint32_t answer = Call(ctx, base, block_list_add, world + queue, size, blockAt);
        // Each block begins with the kind of its event
        if (const uint32_t block = Load32(blockAt); block != 0)
            Store32(block, kind);
        return answer;
    };
    if ((kindBit & kImportant) != 0)
        return Add(kImportantQueue);
    // The rest only while there is enough room: neither too many bytes (+5080) nor too many events (+5076) may wait. Else the event is forgotten
    const auto IsTooFull = [&] {
        return Single(ToReal(Load32(world + 5080)) * Real(kNumber7_62939eMinus06)) > Real(kQueueMostFirst) ||
            Single(ToReal(Load32(world + 5076)) * Real(kPer4096)) > Real(kQueueMostSecond);
    };
    if ((kindBit & kAlways) == 0 && IsTooFull())
        return world;
    return Add(kOtherQueue);
})

// Gives the memory of an event back that was not put into the queue.
//   In:  r3 world: what this console knows about the match {.., +8 its kind, .., +5044 and +5072 a queue for important events and one for
//          the others: {(byte) 1 = open, .., +4 how many events, +8 how many bytes}}
//        r4 block: the memory {the kind of event, .., +8 the size}
//   Out: r3 = a leftover
H3_REPLACE_INT(823BFF68, simulation_queue_free_block, {
    const uint32_t world = ctx.r3.u32, block = ctx.r4.u32;
    constexpr uint32_t kImportantKinds = 0x780, kHeadBytes = 16;  // (one bit for each kind)
    // A console that only repeats steps has no queues
    if (simulation_world::RepeatsSteps(Load32(world + 8)))
        return block;
    const bool isImportant = (ShiftBit(Load32(block)) & kImportantKinds) != 0;
    const uint32_t queue = world + (isImportant ? 5044 : 5072);
    if (Load8(queue) == 0)
        return block;
    const uint32_t size = Load32(block + 8), bytes = Load32(queue + 8);
    Store32(queue + 4, Load32(queue + 4) - 1);
    Store32(queue + 8, bytes - size - kHeadBytes);
    return Call(ctx, base, network_memory_free, block);
})

// Does nothing.
H3_REPLACE_INT(823C0014, unused_function_823c0014, {
    return ctx.r3.u32;
})

// Puts something that has changed in the match at the end of a queue. The queue is sent to the other consoles later.
//   In:  r3 world: what this console knows about the match {.., +8 which part it plays, .., +5044 the queue for important kinds, +5072 the
//          other one}
//        r4 block: what has changed {the kind, +4 the next one in the queue, +8 its size}
//   Out: nothing (r3 stays as it is)
H3_REPLACE_INT(823C0018, simulation_queue_add, {
    constexpr uint32_t kImportantKinds = 0x780, kHeadSize = 16;
    const uint32_t world = ctx.r3.u32, block = ctx.r4.u32;
    // Only some parts need the queues: not 2, and not 4 to 6
    const uint32_t part = Load32(world + 8);
    if (h3::native::simulation_world::RepeatsSteps(part))
        return ctx.r3.u32;
    // A queue: {(byte) 1 if it is used, .., +12 how many, +16 how many bytes, +20 the first, +24 the last}
    const uint32_t queue = world + ((ShiftBit(Load32(block)) & kImportantKinds) != 0 ? 5044 : 5072);
    if (Load8(queue) == 0)
        return ctx.r3.u32;
    if (const uint32_t last = Load32(queue + 24); last != 0)
        Store32(last + 4, block);  // behind the one that was the last
    else
        Store32(queue + 20, block);  // it is the only one
    Store32(queue + 24, block);
    Store32(queue + 12, Load32(queue + 12) + 1);
    Store32(queue + 16, Load32(queue + 16) + Load32(block + 8) + kHeadSize);
    return ctx.r3.u32;
})

// Sets up all memory for voices: nobody speaks, and no microphone is known.
H3_REPLACE_INT(823C0148, voice_initialize, {
    GuestFrame frame(ctx, base, 64);
    // Nobody speaks
    Call(ctx, base, memory_fill, kVoices, 0u, 956u);
    Store32(kVoices, kNone);
    Store32(kVoiceConnectionKind, 0);
    Store32(kVoiceRules, 0);
    Store32(kVoiceSessionKind, 0);
    // 36 bytes about each player of the network
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t player = kVoice09F24 - 8 + i * 36;
        SetToZero(player, 36);
        FillWords(player + 8, kNone, 3);
    }
    // 20 bytes about each user of this console: the player, .., whether they are muted, and bits. (After the last user, number 3, comes NONE)
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
    {
        const uint32_t offset = user * 20;
        for (const uint32_t at : {kVoiceUserPlayers, kVoice0A160, kVoice0A164, kVoiceUserIsMuted, kVoiceUsers})
            Store32(at + offset, 0);
        Store32(kVoiceUserPlayers + offset, kNone);
    }
    // The sound engine for voices
    Call(ctx, base, voice_sources_begin);
    Call(ctx, base, voice_engine_begin);
    Call(ctx, base, memory_fill, kMicrophoneListeners, 0u, 64u);
    Store8(kMicrophonesAreReady, 1);
    Store8(kVoiceRouterIsReady, 1);
    // The queues with parts of voices that shall be sent, 432 bytes each
    for (uint32_t i = 0; i < 16; ++i)
    {
        // {(byte) 1: it is ready, +4 .., +8 .., +12 its number, +16 the parts, +304 128 bytes more}: empty
        const uint32_t queue = kFileTransfer8EEF0 - 4 + i * 432;
        Store32(queue + 12, i);
        Store8(queue, 1);
        Store32(queue + 4, 0);
        Store16(queue + 8, 0);
        Call(ctx, base, memory_fill, queue + 16, 0u, 288u);
        Call(ctx, base, memory_fill, queue + 304, 0u, 128u);
    }
    Store8(kVoicePacketsAreReady, 1);
    Call(ctx, base, voices_initialize);
    // The four microphones
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
        Call(ctx, base, microphone_begin, user, 0u);
    Store8(kVoicesAreReady, 1);
    return ctx.r3.u32;
})

// A player of this console wants to hear another player no longer, or hear them again.
//   In:  r3 player: the player of this console
//        r4 other: the other player
//        r5 isMuted: 1 to hear them no longer
//   Out: r3 = a leftover
H3_REPLACE_INT(823C0408, network_player_set_mute, {
    const uint32_t player = ctx.r3.u32, other = ctx.r4.u32, isMuted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoicesAreReady) == 0)
        return player;
    // Bit 0: is there such a player? Bit 1: do they sit at this console?
    if ((uint32_t(Load8(kVoicePlayers + other * 36)) & 1) == 0)
        return player;
    const uint32_t offset = player * 36;
    if ((uint32_t(Load8(kVoicePlayers + offset)) & 2) == 0)
        return player;
    const uint32_t controller = Call(ctx, base, network_player_get_controller, player);
    // One bit for each player who isn't heard
    const uint32_t mutes = Load16(kPlayerMutes + offset);
    if (True(isMuted))
    {
        const uint32_t otherBit = ShiftBit(other);
        Store16(kPlayerMutes + offset, otherBit | mutes);
        return Call(ctx, base, network_player_profile_update, controller);
    }
    const uint32_t otherBit2 = ShiftBit(other);
    Store16(kPlayerMutes + offset, mutes & ~otherBit2);
    return Call(ctx, base, network_player_profile_update, controller);
})

// Says whether one of the players at this console doesn't want to hear a player.
//   In:  r3 the player
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823C0510, network_player_is_muted_here, {
    const uint32_t player = ctx.r3.u32;
    constexpr uint32_t kEntrySize = 36, kEntries = 16;
    enum { kDoesNotHearAll = 1, kIsHere = 2 };
    // Look at the players of this console: {-12 who, 0 (byte) bits, +4 (2 bytes) whom they don't want to hear, one bit each}
    if (Load8(kVoicesAreReady) == 0)
        return 0;
    for (uint32_t entry = kVoicePlayers; entry < kVoicePlayers + kEntries * kEntrySize; entry += kEntrySize)
    {
        const uint32_t bits = Load8(entry);
        if ((bits & kIsHere) != 0 && (bits & kDoesNotHearAll) != 0 && Load32(entry - 12) != kNone && (Load16(entry + 4) & ShiftBit(player)) != 0)
            return 1;
    }
    return 0;
})

// Tells whether a player of this console has made another player silent in the console's own menu (the Guide).
//   In:  r3 player: the player of this console
//        r4 other: the other player
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823C05A8, network_player_is_muted_in_guide, {
    const uint32_t player = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoicesAreReady) == 0)
        return 0;
    const uint32_t bits = Load8(kVoicePlayers + player * 36);
    // Is there such a player, and do they sit at this console?
    if ((bits & 1) == 0)
        return 0;
    if (((bits >> 1) & 1) == 0)
        return 0;
    const uint32_t controller = Call(ctx, base, network_player_get_controller, player);
    return ((uint32_t(Load16(kMutedInGuide + controller * 20)) & ShiftBit(other)) != 0 ? 1u : 0u);
})

// Gives one bit for each console of the session to which voices can be sent directly.
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_INT(823C0A58, voice_get_reachable_consoles, {
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kIsParty = 2, kPeerSize = 280;
    if (Load8(kVoicesAreReady) == 0 || Load32(kVoiceSessionKind) != kIsParty)
        return 0;
    // The session of the match, and the connections of the party
    const uint32_t matchAt = frame.Address(0), partyAt = frame.Address(4);
    Store32(partyAt, 0);
    Store32(matchAt, 0);
    if (!True(Call(ctx, base, network_game_get_session, matchAt)) || !True(Call(ctx, base, party_session_find, partyAt)))
        return 0;
    // The list of consoles, if it is known: {which there are, a bit each, .., +36 which are connected, +40 280 bytes for each}
    const uint32_t session = Load32(matchAt), party = Load32(partyAt);
    const uint32_t members = Load32(session + 424440) != 0 && Load32(session + 40) != kNone ? session + 32 : 0;
    uint32_t bits = 0;
    for (uint32_t peer = Call(ctx, base, bit_vector16_first_set, members); peer != kNone; peer = Call(ctx, base, bit_vector16_next_set, members,
        peer))
    {
        // Is it connected, and does the party know it, too?
        const uint32_t connected = Load32(members + 36 + uint32_t(int32_t(peer) >> 5) * 4);
        if ((connected & ShiftBit(peer & 31)) != 0
            && Call(ctx, base, session_find_console_by_secure_address, party + 32, members + 40 + peer * kPeerSize) != kNone)
            bits |= ShiftBit(peer);
    }
    return bits;
})

// Gives the number of the current voice group.
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(823C0B70, voice_get_group, {
    if (Load8(kVoicesAreReady) == 0)
        return kNone;
    return Load32(kVoiceOwnConsole);
})

// Gives the player of the match who belongs to a player of the network.
//   In:  r3 number: the number of the player
//   Out: r3 = the player, or kNone
H3_REPLACE_INT(823C0CC8, network_player_get_player, {
    const uint32_t number = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoicesAreReady) == 0)
        return kNone;
    const uint32_t isFlagged = Call(ctx, base, network_player_is_flagged, number);
    if (!True(isFlagged))
        return kNone;
    if (number == kNone)
        return kNone;
    // A handle: the salt from the table of players (its first two bytes) in the upper half, the number in the lower one
    return std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * number + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | number;
})

// Gives the data of the player of the match who belongs to a player of the network.
//   In:  r3 number: the number of the player
//   Out: r3 = the data, or 0
H3_REPLACE_INT(823C0D58, network_player_get_data, {
    const uint32_t number = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Call(ctx, base, network_player_get_player, number);
    if (player != kNone)
        return TlsElement(ctx, kPlayers, player, 880);
    return 0;
})
