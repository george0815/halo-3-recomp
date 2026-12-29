// Functions for the network: sending and unpacking the files that players share, looking for games, asking to join, reading packets
// about things and events, and what the lobby has chosen.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/bit_streams.h"
#include "game/shared_values.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820844F0, active_session_find);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208F2B0, network_get_last_error);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD9E0, file_rename);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE198, file_get_size);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821C2158, memory_lock_try_one_second);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821C2AC0, game_rules_are_same);
H3_GAME_FUNCTION(821E7FC0, content_file_begin_writing);
H3_GAME_FUNCTION(821E82E8, stored_file_read_head);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821E9CA8, stored_file_kind_get_name);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(821EBF98, data_stream_begin);
H3_GAME_FUNCTION(821EC090, zlib_pack_or_unpack);
H3_GAME_FUNCTION(822113D0, text_append_print_1024);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(822281D0, stored_work_is_running);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(822438B0, rules_are_valid_after_packing);
H3_GAME_FUNCTION(82283F08, content_catalogue_find_by_path);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(82399050, inflate_end);
H3_GAME_FUNCTION(823A10B0, network_get_console_number);
H3_GAME_FUNCTION(823A1250, random_number_make_not_zero);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A3070, server_get_for_job);
H3_GAME_FUNCTION(823A3490, server_connection_mark_used);
H3_GAME_FUNCTION(823A3530, server_connection_end);
H3_GAME_FUNCTION(823A7850, report_pack_and_send);
H3_GAME_FUNCTION(823AD410, file_write_content_block);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823ADFF0, bitstream_read_point_in_fixed_box);
H3_GAME_FUNCTION(823B6E90, file_reference_get_short_name);
H3_GAME_FUNCTION(823B7DC0, upload_file_make_reference);
H3_GAME_FUNCTION(823BB528, file_list_note_change);
H3_GAME_FUNCTION(823BC338, file_read_header);
H3_GAME_FUNCTION(823BC3A8, file_write_header);
H3_GAME_FUNCTION(823BC5C8, user_find_by_player_number);
H3_GAME_FUNCTION(823BC670, file_copy_end);
H3_GAME_FUNCTION(823BC810, text_print_48);
H3_GAME_FUNCTION(823BC878, text_print_17);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(823C41A0, http_stream_set_file);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823C8DA8, bitstream_read_player_choices);
H3_GAME_FUNCTION(823C9288, bitstream_read_player_look);
H3_GAME_FUNCTION(823D2988, session_search_get_state);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823ED080, shared_join_data_ask);
H3_GAME_FUNCTION(823FD310, sessions_find_by_id);
H3_GAME_FUNCTION(82405210, web_cache_find_file);
H3_GAME_FUNCTION(82406198, server_request_init);
H3_GAME_FUNCTION(824063F0, server_queue_add_file);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(82406590, server_queue_read_file);
H3_GAME_FUNCTION(82408A28, http_stream_open);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(82408BD8, http_stream_update);
H3_GAME_FUNCTION(8240C8E0, shared_object_read_description);
H3_GAME_FUNCTION(8240D178, shared_object_read_state);
H3_GAME_FUNCTION(8240EBD8, tag_read_from_message);
H3_GAME_FUNCTION(8242AE70, editor_request_get_fewest_bits);
H3_GAME_FUNCTION(8243C9D0, traffic_count_update);
H3_GAME_FUNCTION(8243CD30, gathering_state_clear);
H3_GAME_FUNCTION(8243F238, game_search_take_results);
H3_GAME_FUNCTION(8243F4F8, game_search_check_connections);
H3_GAME_FUNCTION(8243F5E0, game_search_count_states);
H3_GAME_FUNCTION(8243F7A8, game_search_begin_round);
H3_GAME_FUNCTION(82442190, socket_can_send);
H3_GAME_FUNCTION(82445380, online_game_search_begin);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(82479D50, player_message_show_with_name);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(82591BA8, game_atoi);
H3_GAME_FUNCTION(826099D8, XNetRandom);
H3_GAME_FUNCTION(82609D00, network_send);  // hkBsdSocket__vf5_helper

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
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

    // Places in the game's memory
    constexpr uint32_t kIsNew = 0x8280A39D;  // 1 when a game was found
    constexpr uint32_t kSearchGames = 0x8280A3B4;  // where they go
    constexpr uint32_t kJoinNumber = 0x8280A6E0;  // a random number for the wish to join, 8 bytes
    constexpr uint32_t kJoinStep = 0x8280A6E8;  // how far it is
    constexpr uint32_t kJoinSession = 0x8280A6EC;  // the session to join, 8 bytes
    constexpr uint32_t kJoinKey = 0x8280A6F4;  // its key, 16 bytes
    constexpr uint32_t kJoinAddress = 0x8280A704;  // the address of its leader, 36 bytes
    constexpr uint32_t kJoinReason = 0x8280A728;  // why it is joined
    constexpr uint32_t kJoinFlag = 0x8280A730;  // what else came with the wish
    constexpr uint32_t kSearchParty = 0x830BF178;  // the party for which it searches
    constexpr uint32_t kIsNewOnline = 0x830C89F1;  // 1 when a game was found
    constexpr uint32_t kOnlineRoom = 0x830C89F4;  // how many games fit
    constexpr uint32_t kOnlineGames = 0x830C89F8;  // where they go
}

// Work in the background: sends a file that a player shares to the server of the game, a step at each call. It asks for a place first; a
// file that was sent in part before goes on where it stopped. At the end the player gets a message.
//   In:  r3 work: {the waiting file, +4 the packed one, .., +12 1 if it is open, .., +24 tells that it is done, +28 tells that it must
//          stop, +32 tells that it can't be done at all, +36 the list of the files, +40 the step, +44 the stream to the server, +48 the
//          question, +52 the connection, +56 where to go on, +60 the size, +64 the number of the question, +68 the facts about the file,
//          +72 the answer, +76 room for the answer}
//   Out: r3 = 1 if this work is over
// (name unconfirmed)
H3_REPLACE_INT(823B90B0, transfers_upload_work, {
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4128);
    constexpr uint32_t kNumberFormat = 0x8203D10C, kFileNameFormat = 0x8203E2B4, kContentKind = 0x8203E2BC,
        kUploadPage = 0x820449C8, kProgressPage = 0x82044A70, kNewUploadPage = 0x82044AD0, kUploadingEnding = 0x82044C34, kUploadingName = 0x82044C74,
        kLongNumberFormat = 0x82044C84, kServerWord = 0x82044C90, kUserWord = 0x82044C9C, kShareWord = 0x82044CA4, kSlotWord = 0x82044CAC,
        kStartWord = 0x82044CB4, kJobName = 0x82044CC4, kLineFormat = 0x82045090;
    enum Step : uint32_t { kAskForPlace, kWaitForPlace, kAskHowMuch, kWaitForHowMuch, kOpenFile, kConnect, kSend };
    const auto F = [&](uint32_t offset) { return frame.Address(offset); };
    // Does somebody want this work to end? The barrier makes sure that the newest value is seen
    const uint32_t mustStop = Load32(Load32(work + 28));
    Barrier();
    const double nothing = Real(kZero);
    bool isDone = false;
    const auto GoTo = [&](Step step) { Store32(work + 40, step); return true; };
    // The file is damaged: this will never work
    const auto GiveUp = [&] { Store8(Load32(work + 32), 1); return false; };
    // The memory for the facts is shared with other work. Does something with it, if it can be had now
    const auto WithFacts = [&](const auto& todo, bool ifBusy)
    {
        Store8(F(16), 0);
        Call(ctx, base, memory_lock_try_one_second, F(24), 0u, 0u, F(16));
        const bool isFine = Load8(F(16)) != 0 ? todo() : ifBusy;
        if (Load8(F(28)) != 0)
            Call(ctx, base, lock_release, Load32(F(24)));
        return isFine;
    };
    const auto Ask = [&](uint32_t page, Step next)
    {
        Call(ctx, base, server_request_init, F(2400), page, 0u);
        Store32(work + 64, Call(ctx, base, server_queue_add_file, kWebQueue, 2u, F(2400), Load32(work + 72), Load32(work + 76)));
        return GoTo(next);
    };

    // What is the file? Ask the server for a place for it
    const auto AskForPlace = [&]
    {
        if (!True(Call(ctx, base, file_read_header, Load32(work), Load32(work + 68)))
            || !True(Call(ctx, base, stored_file_read_head, Load32(work + 4), F(608))))
            return GiveUp();
        Store8(F(1888), 0);
        Store32(F(16), 0);
        Store8(F(160), 0);
        Call(ctx, base, file_reference_get_short_name, work, F(160));
        if (!True(Call(ctx, base, file_get_size_by_name, Load32(work + 4), F(16))))
            return GiveUp();
        const uint32_t fileSize = Load32(F(16)), facts = Load32(work + 68);
        Store32(work + 60, fileSize);
        Store32(F(4), fileSize);
        // The question: whose file, in which of that player's places, how large, and what it is
        Call(ctx, base, text_print_256, F(1888), kNewUploadPage, h3::native::Whole{Load64(facts + 312)}, h3::native::Whole{Load64(facts + 320)},
            Load32(facts + 328), h3::native::Whole{Load64(F(608))}, Load32(F(792)), h3::native::Whole{Load64(F(808))});
        return Ask(F(1888), kWaitForPlace);
    };
    // The answer names the server. That is written into the file, and the file gets the ending "uploading"
    const auto NoteServer = [&]
    {
        const uint32_t server = F(192), shortName = F(64), newName = F(1632);
        Call(ctx, base, csstrncpy, server, Load32(work + 72), 33u);
        const uint32_t facts = Load32(work + 68);
        Store8(server + 32, 0);
        Call(ctx, base, csstrncpy, facts + 276, server, 33u);
        Store8(facts + 308, 0);
        if (!True(Call(ctx, base, file_write_header, Load32(work), Load32(work + 68))))
            return false;
        Store8(newName, 0);
        Store8(shortName, 0);
        Call(ctx, base, file_reference_get_short_name, work, shortName);
        Call(ctx, base, text_print_256, newName, kUploadingName, shortName);
        if (!True(Call(ctx, base, file_rename, Load32(work + 4), newName)))
            return false;
        Call(ctx, base, upload_file_make_reference, Load32(work + 4), shortName, kUploadingEnding);
        return GoTo(kOpenFile);
    };
    // The file was sent in part before. Ask that server how much of it has arrived
    const auto AskHowMuch = [&]
    {
        if (!True(Call(ctx, base, file_read_header, Load32(work), Load32(work + 68))))
            return GiveUp();
        Store32(F(16), 0);
        if (!True(Call(ctx, base, file_get_size_by_name, Load32(work + 4), F(16))))
            return GiveUp();
        const uint32_t fileSize = Load32(F(16)), facts = Load32(work + 68);
        Store8(F(1376), 0);
        Store32(work + 60, fileSize);
        // (The text has room for four values only; the last two are left over)
        Call(ctx, base, text_print_256, F(1376), kProgressPage, h3::native::Whole{Load64(facts + 312)}, h3::native::Whole{Load64(facts + 320)},
            Load32(facts + 328), facts + 276);
        return Ask(F(1376), kWaitForHowMuch);
    };
    // The answer is a number, as a text: put its end behind it, and read it. From there on the file is sent
    const auto NoteHowMuch = [&](uint32_t answerSize)
    {
        const uint32_t lastPlace = Load32(work + 76) - 1;
        Store8(Load32(work + 72) + (int32_t(answerSize) <= int32_t(lastPlace) ? answerSize : lastPlace), 0);
        const uint32_t sentBefore = Call(ctx, base, game_atoi, Load32(work + 72));
        Store32(work + 56, sentBefore);
        // More than the whole file can't be right
        return sentBefore <= Load32(work + 60) && GoTo(kOpenFile);
    };
    // Waits for the answer to a question: 0 it isn't there yet, 1 it has come, others: the server has refused
    const auto WaitForAnswer = [&](uint32_t sizeAt, uint32_t errorAt, const auto& answered)
    {
        const uint32_t question = Load32(work + 64);
        if (mustStop != 0)
        {
            Call(ctx, base, server_queue_remove, kWebQueue, question);
            return false;
        }
        Store32(F(24), 0);
        Store32(F(16), 0);
        const uint32_t state = Call(ctx, base, server_queue_read_file, kWebQueue, question, sizeAt, 0u, errorAt);
        if (state == 0)
            return true;
        if (state == 1)
            return answered();
        // Only error 2 means that it never will take the file
        Store8(Load32(work + 32), Load32(errorAt) == 2 ? 1 : 0);
        return false;
    };

    // Opens the file, and puts the question together with which it is sent
    const auto OpenFile = [&]
    {
        if (!True(Call(ctx, base, file_open, Load32(work + 4), 1u, F(24))))
            return false;
        const uint32_t settings = F(288), fullPath = F(608), fileName = F(864), user = F(128), share = F(96), slot = F(1120), start = F(240);
        Store8(fileName, 0);
        Call(ctx, base, network_address_initialize, settings);
        Store8(work + 12, 1);
        Call(ctx, base, file_reference_get_path, Load32(work + 4), 4u, fullPath);
        Call(ctx, base, text_print_256, fileName, kFileNameFormat, fullPath);
        // Which file is sent, what kind it is, and from which byte on (+308 of the settings)
        Call(ctx, base, http_stream_set_file, settings, Load32(work + 4));
        Call(ctx, base, csstrncpy, settings + 36, fileName, 260u);
        Store8(settings + 295, 0);
        Call(ctx, base, csstrncpy, settings + 4, kContentKind, 32u);
        const uint32_t stream = Load32(work + 48);
        Store8(settings + 35, 0);
        Store32(settings + 308, Load32(work + 56));
        Call(ctx, base, memory_copy, stream + 2828, settings, 312u);
        CallMethod(ctx, base, stream, 20);
        const uint32_t facts = Load32(work + 68);
        Store8(user, 0);
        Store8(share, 0);
        Store8(slot, 0);
        Call(ctx, base, text_print_17, user, kLongNumberFormat, h3::native::Whole{Load64(facts + 312)});
        Call(ctx, base, text_print_17, share, kLongNumberFormat, h3::native::Whole{Load64(Load32(work + 68) + 320)});
        Call(ctx, base, text_print_256, slot, kNumberFormat, Load32(Load32(work + 68) + 328));
        // What stands in front of the file: which server, whose, where, and from where on
        const auto AddLine = [&](uint32_t word, uint32_t value) { Call(ctx, base, text_append_print_1024, Load32(work + 48) + 1800, kLineFormat,
            word, value); };
        Store8(Load32(work + 48) + 1800, 0);
        AddLine(kServerWord, Load32(work + 68) + 276);
        AddLine(kUserWord, user);
        AddLine(kShareWord, share);
        AddLine(kSlotWord, slot);
        if (const uint32_t goOnAt = Load32(work + 56); goOnAt != 0)
        {
            Store8(start, 0);
            Call(ctx, base, text_print_48, start, kNumberFormat, goOnAt);
            AddLine(kStartWord, start);
        }
        return GoTo(kConnect);
    };
    const auto Connect = [&]
    {
        Store32(F(24), 0);
        Store16(F(16), 0);
        // 0 there is no connection yet, 1 it is there
        const uint32_t found = Call(ctx, base, server_get_for_job, kServerConnections, 2u, work + 52, F(24), F(16), kJobName);
        if (found != 1)
            return found == 0;
        const uint32_t address = Load32(F(24)), port = Load16(F(16));
        return True(Call(ctx, base, http_stream_open, Load32(work + 44), Load32(work + 48), address, port, kUploadPage, 1u)) && GoTo(kSend);
    };
    const auto Send = [&]
    {
        const auto EndConnection = [&](uint32_t isGood)
        {
            Call(ctx, base, server_connection_end, kServerConnections, Load32(work + 52), isGood);
            Store32(work + 52, kNone);
        };
        const uint32_t hasArrived = F(16), answerCode = F(24);
        Store8(hasArrived, 0);
        Store32(answerCode, 0);
        if (mustStop != 0 || !True(Call(ctx, base, http_stream_update, Load32(work + 44), hasArrived, 0u, 0u, answerCode)))
        {
            // It must stop, or it has failed. After the answer 400 there is no use in trying again
            EndConnection(0);
            Call(ctx, base, stream_end_current, Load32(work + 44));
            Call(ctx, base, file_close, Load32(work + 4));
            Store8(work + 12, 0);
            return Load32(answerCode) == 400 && GiveUp();
        }
        bool isFine = true;
        if (Load8(hasArrived) != 0)
        {
            // All of it has arrived: the file isn't needed any more
            EndConnection(1);
            const uint32_t isClosed = Call(ctx, base, file_close, Load32(work + 4));
            Store8(work + 12, 0);
            const uint32_t isDeleted = Call(ctx, base, file_delete, Load32(work + 4));
            isFine = (isClosed & isDeleted & 1) != 0;
            isDone = true;
        }
        // The question is on its way, or the answer is awaited: the connection still works, so it isn't closed for a while
        if (const uint32_t state = Load32(Load32(work + 44) + 4188); state >= 2 && state <= 4)
            Call(ctx, base, server_connection_mark_used, kServerConnections, Load32(work + 52));
        return isFine;
    };
    // How much of it is sent, from 0 to 1, for the screen
    const auto PartOfWhole = [&]
    {
        const uint32_t fileSize = Load32(work + 60), sentFile = Load32(Load32(work + 48) + 3128);
        Store64(F(24), uint64_t(fileSize));
        const uint32_t sentBytes = Load32(sentFile + 268);
        Store64(F(24), uint64_t(int64_t(int32_t(sentBytes))));
        const double part = Single(ToReal(sentBytes) / Single(double(fileSize))), whole = Real(kOne);
        return !(part > nothing) ? nothing : part < whole ? part : whole;
    };

    bool isFine = false;
    double part = nothing;
    switch (Load32(work + 40))
    {
    case kAskForPlace:
        isFine = mustStop == 0 && WithFacts(AskForPlace, true);
        break;
    case kWaitForPlace:
        isFine = WaitForAnswer(F(24), F(16), [&] { return WithFacts(NoteServer, false); });
        break;
    case kAskHowMuch:
        isFine = mustStop == 0 && WithFacts(AskHowMuch, true);
        break;
    case kWaitForHowMuch:
        isFine = WaitForAnswer(F(16), F(24), [&] { return NoteHowMuch(Load32(F(16))); });
        break;
    case kOpenFile:
        isFine = mustStop == 0 && OpenFile();
        break;
    case kConnect:
        isFine = mustStop == 0 && Connect();
        break;
    case kSend:
        isFine = Send();
        if (isFine)
            part = PartOfWhole();
    }

    // Tell the list: 4 it is being sent, 1 it waits
    const uint32_t path = F(32);
    Store8(path, 0);
    Call(ctx, base, file_reference_get_path, Load32(work), 4u, F(2144));
    Call(ctx, base, csstrncpy, path, F(2144), 17u);
    Store8(path + 16, 0);
    ctx.f1.f64 = isFine ? part : nothing;
    Call(ctx, base, file_list_note_change, Load32(work + 36), path, isFine ? 4u : 1u);
    // Over, in one way or another. The waiting file isn't needed any more when it was sent, or when it can't be
    if (!isFine || isDone)
        Call(ctx, base, file_copy_end, work);
    if (isDone || (!isFine && Load8(Load32(work + 32)) != 0))
        Call(ctx, base, file_delete, Load32(work));
    // Tell the one who waits for this work
    const bool isSent = isFine && isDone;
    const uint32_t doneAt = Load32(work + 24);
    Barrier();
    Exchange(base, doneAt, isSent ? 1u : 0u);
    if (isSent)
    {
        // The player hears that the file has been shared; the text depends on its kind
        const uint32_t facts = Load32(work + 68);
        uint32_t message = alerts::kOnlineFilesUploadCompleted;
        switch (Call(ctx, base, stored_kind_get_group, Load32(facts + 208)))
        {
        case 0:
        case 1:
            message = alerts::kToastFileUploadCompleteFilm;
            break;
        case 2:
            message = alerts::kToastFileUploadCompleteMap;
            break;
        case 3:
            message = alerts::kToastFileUploadCompleteScreenshot;
            break;
        case 4:
            message = alerts::kToastFileUploadCompleteGame;
        }
        Call(ctx, base, player_message_show_with_name, facts + 24, message);
    }
    return !isFine || isDone || mustStop != 0 ? 1 : 0;
})

// Work in the background: turns a file that was fetched from the server into a stored file of the player, a step at each call. Small
// parts are copied, packed ones are unpacked. At the end the player gets a message.
//   In:  r3 work: {the waiting file, +4 the fetched one, +8 the new one, +12 and +13 whether they are open, +16 whose it is, +20 its
//        place in the player's list, +24 tells that it is done, +28 tells that it must stop, +32 tells that it can't be done, +36 the
//        list of the files, +40 the step, +44 the size of the fetched one, +48 its size when unpacked, +52 and +56 size and place of the
//        packed part, .., +72 the facts about the file, +76 tells that the unpacking has begun, +80 its state}
//   Out: r3 = 1 if this work is over
// (name unconfirmed)
H3_REPLACE_INT(823BA368, transfers_unpack_work, {
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 25376);
    enum Step : uint32_t { kListFile, kWaitForList, kMakeFile, kNextPart, kUnpack, kEnd };
    constexpr uint32_t kPieceBytes = 8192, kPartHeadBytes = 12, kDescriptionBytes = 264;
    // Each part of a stored file begins with 12 bytes: 4 letters, the size, the version. These are the letters "_eof", "chdr" and "_cmp"
    constexpr uint32_t kEndOfFile = 0x5F656F66, kDescription = 0x63686472, kPacked = 0x5F636D70;
    const auto F = [&](uint32_t offset) { return frame.Address(offset); };
    const uint32_t partHead = F(56);
    // Does somebody want this work to end? The barrier makes sure that the newest value is seen
    const uint32_t mustStop = Load32(Load32(work + 28));
    Barrier();
    const double nothing = Real(kZero), whole = Real(kOne);
    const auto GoTo = [&](Step step) { Store32(work + 40, step); return true; };
    const auto ListOf = [](uint32_t user) { return user * 672 + kStoredFiles; };
    const auto Write = [&](uint32_t from, uint32_t bytes) { return True(Call(ctx, base, file_write, Load32(work + 8), bytes, from)); };

    // Whose file is it, and what kind? The player gets a new entry in the list, under a name that is still free
    const auto ListFile = [&]
    {
        if (!True(Call(ctx, base, file_read_header, Load32(work), Load32(work + 72))))
            return false;
        Store32(work + 48, uint32_t(Load64(Load32(work + 72) + 224)));
        if (!True(Call(ctx, base, file_open, Load32(work + 4), 1u, F(48))))
            return false;
        Store8(work + 12, 1);
        if (!True(Call(ctx, base, file_get_size_by_name, Load32(work + 4), work + 44)))
            return false;
        // The player must be signed in at one of the four controllers
        const uint32_t user = Call(ctx, base, user_find_by_player_number, h3::native::Whole{Load64(Load32(work + 72) + 8)});
        Store32(work + 16, user);
        if (user >= 4)
            return false;
        const uint32_t facts = Load32(work + 72), kind = Load32(facts + 208);
        const uint32_t kindName = Call(ctx, base, stored_file_kind_get_name, kind);
        const uint32_t listKind = Call(ctx, base, stored_kind_to_list_kind, kind);
        if (listKind > 14)
            return false;
        // Another file with this name? Then this one gets another name
        const uint32_t sameName = Call(ctx, base, content_catalogue_find_by_name, ListOf(user), facts + 32, listKind);
        if (const uint32_t now = Load32(work + 72); Load8(now + 16) == 0 && sameName != kNone)
            Call(ctx, base, stored_file_make_name_free, Load32(work + 16), Load32(now + 208), now + 32, 16u);
        const uint32_t isAdded = Call(ctx, base, content_file_begin_writing, Load32(work + 16), listKind, Load32(work + 72) + 32, kindName,
            Load32(work + 8), work + 20);
        return True(isAdded) && Load32(work + 20) != kNone && GoTo(kWaitForList);
    };
    // The memory for the facts is shared with other work. If it can't be had now, try again at the next call
    const auto ListFileIfPossible = [&]
    {
        Store8(F(32), 0);
        Call(ctx, base, memory_lock_try_one_second, F(40), 0u, 0u, F(32));
        const bool isFine = Load8(F(32)) == 0 || ListFile();
        if (Load8(F(44)) != 0)
            Call(ctx, base, lock_release, Load32(F(40)));
        return isFine;
    };
    // Wait until the player's list isn't used any more, and begin the new entry
    const auto WaitForList = [&]
    {
        const uint32_t list = ListOf(Load32(work + 16));
        if (True(Call(ctx, base, stored_work_is_running, list)))
            return true;
        const uint32_t entry = Load32(work + 20);
        return entry != kNone && True(Call(ctx, base, content_file_open, list, entry, 0u)) && GoTo(kMakeFile);
    };
    // Wait for that, and make the new file
    const auto MakeFile = [&]
    {
        if (True(Call(ctx, base, stored_work_is_running, ListOf(Load32(work + 16)))))
            return true;
        if (!True(Call(ctx, base, file_create, Load32(work + 8))) || !True(Call(ctx, base, file_open, Load32(work + 8), 2u, F(48))))
            return false;
        Store8(work + 13, 1);
        return GoTo(kNextPart);
    };

    // Reads from the fetched file, but never past its end
    const auto Read = [&](uint32_t to, uint32_t bytes)
    {
        const uint32_t fetched = Load32(work + 4);
        return Load32(work + 44) - Load32(fetched + 268) >= bytes && True(Call(ctx, base, file_read_bytes, fetched, bytes, 1u, to));
    };
    // Copies the rest of a part, 8 KB at a time
    const auto CopyPart = [&]
    {
        if (!Write(partHead, kPartHeadBytes))
            return false;
        uint32_t rest = Load32(partHead + 4) - kPartHeadBytes;
        while (int32_t(rest) > 0)
        {
            const uint32_t now = rest >= kPieceBytes ? kPieceBytes : rest;
            if (!Read(F(672), now) || !Write(F(672), now))
                return false;
            rest -= now;
        }
        return true;
    };
    // Notes where a packed part lies and how large it is, and prepares the unpacking. 12 bytes for the head and 5 more stand in front of the
    // packed bytes
    const auto BeginUnpacking = [&]
    {
        const uint32_t fetched = Load32(work + 4), packedAt = Load32(fetched + 268) + 5, partSize = Load32(partHead + 4);
        Store32(work + 60, Load32(Load32(work + 8) + 268));
        Store32(work + 52, partSize - 17);
        Store32(work + 56, packedAt);
        return True(Call(ctx, base, file_set_position, fetched, packedAt, 1u))
            && True(Call(ctx, base, data_stream_begin, 0u, Load32(work + 76), Load32(work + 64), Load32(work + 68), Load32(work + 80), kNone))
                && GoTo(kUnpack);
    };
    // The description of the file: the player's list gets it, too. If the name was changed because it was taken, the new name is written into it
    const auto StoreDescription = [&]
    {
        const uint32_t description = F(144), name = description + 24;
        Call(ctx, base, file_write_content_block, description);
        Call(ctx, base, memory_fill, description, 0u, kDescriptionBytes);
        Call(ctx, base, memory_copy, description, partHead, kPartHeadBytes);
        if (Load32(partHead + 4) < kDescriptionBytes)
            return false;
        if (!True(Call(ctx, base, file_read_bytes, Load32(work + 4), kDescriptionBytes - kPartHeadBytes, 1u, description + kPartHeadBytes)))
            return false;
        const uint32_t user = Load32(work + 16);
        if (Call(ctx, base, game_wcsncmp, name, Load32(work + 72) + 32, 16u) != 0)
        {
            const uint32_t newName = Load32(work + 72) + 32;
            SetToZero(name, 32);
            for (uint32_t i = 0; i <= 16; ++i)
            {
                const uint32_t letter = Load16(newName + i * 2);
                Store16(name + i * 2, letter);
                if (letter == 0)
                    break;
            }
            // A new number by chance: it is another file now
            Call(ctx, base, XNetRandom, F(48), 8u);
            Store64(description + 16, Load64(F(48)));
        }
        const uint32_t entry = Call(ctx, base, content_catalogue_find_by_path, ListOf(user), Load32(work + 8));
        if (entry == kNone)
            return false;
        Call(ctx, base, content_file_set_description, ListOf(user), entry, description + 16);
        return Write(description, kDescriptionBytes);
    };
    // The next part. Those that are of another version than the one known here are only copied
    const auto NextPart = [&]
    {
        if (!Read(partHead, kPartHeadBytes))
            return false;
        const uint32_t name = Load32(partHead), version = Load16(partHead + 8);
        if (name == kEndOfFile && version == 1)
            return GoTo(kEnd);
        if (name == kDescription && version == 9)
            return StoreDescription();
        if (name == kPacked && version == 1)
            return BeginUnpacking();
        return CopyPart();
    };

    // Unpacks the next 8 KB. It rests while the guide of the console is open
    const uint32_t packedIsOver = F(32);
    const auto Unpack = [&]
    {
        const uint32_t usedAt = F(36), madeAt = F(40), packed = F(8864), unpacked = F(17056);
        Store8(packedIsOver, 0);
        if (mustStop != 0)
            return false;
        if (Load8(kGuideIsOpen) != 0)
            return true;
        Store32(usedAt, 0);
        Store32(madeAt, 0);
        const uint32_t fetched = Load32(work + 4), position = Load32(fetched + 268);
        const uint32_t left = Load32(work + 56) + Load32(work + 52) - position, size = left <= kPieceBytes ? left : kPieceBytes;
        if (int32_t(size) > 0 && !True(Call(ctx, base, file_read_bytes, fetched, size, 0u, packed)))
            return false;
        // It tells how much it has used, how much it has made, and whether that was the end. Three of its values are handed on on the stack
        Store32(F(20), packedIsOver);
        Store32(F(4), madeAt);
        Store8(F(15), size == left ? 1 : 0);
        if (!True(Call(ctx, base, zlib_pack_or_unpack, 0u, 0u, Load32(work + 80), packed, size, usedAt, unpacked, kPieceBytes)))
            return false;
        // Not all was used: go back to there in the file
        const uint32_t used = Load32(usedAt);
        if (int32_t(used) < int32_t(size) && !True(Call(ctx, base, file_set_position, Load32(work + 4), position + used, 1u)))
            return false;
        const uint32_t made = Load32(madeAt);
        return int32_t(made) <= 0 || Write(unpacked, made);
    };
    // The last part of a stored file, 17 bytes, with the file's size
    const auto WriteEnd = [&]
    {
        const uint32_t end = F(80);
        Store16(end + 8, 1);
        Store16(end + 10, 1);
        Store32(end + 12, 0);
        Store8(end + 16, 0);
        Store32(end, kEndOfFile);
        Store32(end + 4, 17);
        Store32(end + 12, Call(ctx, base, file_get_size, Load32(work + 8)));
        return Write(end, 17);
    };
    // How much of the new file is made, from 0 to 1, for the screen. The original compares by way of the stack, and leaves its numbers there
    const auto PartOfWhole = [&](uint32_t wholeAt, uint32_t nothingAt, uint32_t wholeSizeAt, uint32_t newSizeAt, uint32_t partAt)
    {
        const uint32_t wholeSize = Load32(work + 48), newSize = Load32(Load32(work + 8) + 268);
        StoreFloat(wholeAt, whole);
        StoreFloat(nothingAt, nothing);
        Store64(wholeSizeAt, uint64_t(wholeSize));
        Store64(newSizeAt, uint64_t(newSize));
        const double part = Single(Single(double(newSize)) / Single(double(wholeSize)));
        StoreFloat(partAt, part);
        return !(part > nothing) ? nothing : part < whole ? part : whole;
    };

    bool isFine = false, isDone = false;
    double part = nothing;
    switch (Load32(work + 40))
    {
    case kListFile:
        isFine = mustStop == 0 && ListFileIfPossible();
        break;
    case kWaitForList:
        isFine = mustStop == 0 && WaitForList();
        break;
    case kMakeFile:
        isFine = mustStop == 0 && MakeFile();
        break;
    case kNextPart:
        isFine = mustStop == 0 && NextPart();
        if (isFine)
            part = PartOfWhole(F(48), F(36), F(40), F(56), F(40));
        break;
    case kUnpack:
        isFine = Unpack();
        if (isFine)
            part = PartOfWhole(F(36), F(40), F(56), F(48), F(48));
        // The packed part is over (or damaged): end the unpacking, and go on with the next part
        if (!isFine || Load8(packedIsOver) != 0)
        {
            const uint32_t hasBegunAt = Load32(work + 76);
            Call(ctx, base, inflate_end, Load32(work + 80));
            Store32(hasBegunAt, 0);
            if (isFine)
                GoTo(kNextPart);
        }
        break;
    case kEnd:
        isFine = isDone = WriteEnd();
    }

    // Over, in one way or another
    if (!isFine || isDone)
    {
        Call(ctx, base, file_copy_end, work);
        // It has failed: the new entry goes away
        if (const uint32_t entry = Load32(work + 20); entry != kNone && !isFine)
            Call(ctx, base, content_catalogue_remove, ListOf(Load32(work + 16)), entry);
        // The fetched files aren't needed any more
        if (isDone || mustStop == 0)
        {
            if (!True(Call(ctx, base, file_delete, Load32(work))))
                isFine = false;
            if (!True(Call(ctx, base, file_delete, Load32(work + 4))))
                isFine = false;
        }
        if (isDone)
            part = whole;
    }
    // Tell the list: 8 it is being stored, 5 it has failed
    const uint32_t path = F(112);
    Store8(path, 0);
    Call(ctx, base, file_reference_get_path, Load32(work), 4u, F(416));
    Call(ctx, base, csstrncpy, path, F(416), 17u);
    Store8(path + 16, 0);
    ctx.f1.f64 = isFine ? part : nothing;
    Call(ctx, base, file_list_note_change, Load32(work + 36), path, isFine ? 8u : 5u);
    if (!isFine)
        Store8(Load32(work + 32), 1);
    // Tell the one who waits for this work
    const bool isStored = isFine && isDone;
    const uint32_t doneAt = Load32(work + 24);
    Barrier();
    Exchange(base, doneAt, isStored ? 1u : 0u);
    if (isStored)
    {
        // The player hears that the file is there now; the text depends on its kind
        const uint32_t facts = Load32(work + 72);
        uint32_t message = alerts::kOnlineFilesDownloadCompleted;
        switch (Call(ctx, base, stored_kind_get_group, Load32(facts + 208)))
        {
        case 0:
        case 1:
            message = alerts::kToastFileDownloadCompleteFilm;
            break;
        case 2:
            message = alerts::kToastFileDownloadCompleteMap;
            break;
        case 3:
            message = alerts::kToastFileDownloadCompleteScreenshot;
            break;
        case 4:
            message = alerts::kToastFileDownloadCompleteGame;
        }
        Call(ctx, base, player_message_show_with_name, facts + 24, message);
    }
    return !isFine || isDone || mustStop != 0 ? 1 : 0;
})

// Begins to search for games that this console could join: in the local network, or at the online service. The memory for the list of
// games is taken when it is needed for the first time.
//   In:  r3 controller: which player asks
//   Out: r3 = 1 if it searches now
H3_REPLACE_INT(82402BC0, nearby_games_begin_search, {
    constexpr uint32_t kMemoryName = 0x82046BDC;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t games = Load32(kNearbyGames);
    uint32_t list = games;
    // No list yet: 5120 bytes for each game
    if (games == 0)
    {
        const uint32_t memory = Load32(kNearbyMemory);
        const uint32_t getMemory = Load32(Load32(memory));
        const uint32_t newList = CallIndirect(ctx, base, getMemory, memory, Load32(kNearbyMost) * 5120, kMemoryName);
        Store32(kNearbyGames, newList);
        if (newList == 0)
            return 0;
        list = newList;
    }
    const uint32_t most = Load32(kNearbyMost);
    const uint32_t where = Load32(kNearbyWhere);
    Store32(kNearbyCount, most);
    // The online service (1)
    if (where >= 1)
    {
        if (where != 1)
            return 1;
        const uint32_t flags = Load32(kNearbyKind);
        if (Load8(kOnlineSearchRuns) == 0)
        {
            Call(ctx, base, gathering_state_clear, kSearchParty);
            const uint32_t hasBegun = Call(ctx, base, online_game_search_begin, kOnlineSearch, controller, flags, 0u, kSearchParty);
            if (True(hasBegun))
            {
                Store8(kOnlineSearchRuns, 1);
                Store8(kIsNewOnline, 0);
                Store32(kOnlineRoom, most);
                Store32(kOnlineGames, list);
                // Forget the old games
                Call(ctx, base, memory_fill, list, 0u, most * 5120);
            }
        }
        return uint32_t(Load8(kOnlineSearchRuns));
    }
    // The local network, unless a search runs or the network isn't ready
    const uint32_t isSearching = Load8(kLocalSearchRuns);
    if (isSearching != 0)
        return isSearching;
    if (Load8(kNetworkCanBeUsed) == 0 || Load8(vars::kNetworkHasBegun) == 0)
        return isSearching;
    Store8(kLocalSearchRuns, 1);
    Store8(kIsNew, 0);
    Store32(kLocalSearchFound, 0);
    Call(ctx, base, random_number_make_not_zero);
    // A random number, so that the answers to this search are known from others
    const uint64_t notZero = ctx.r3.u64;
    Store64(kLocalSearchNumber, notZero);
    Store32(kLocalSearchRoom, most);
    Store32(kSearchGames, list);
    Call(ctx, base, memory_fill, list, 0u, most * 5120);
    return uint32_t(Load8(kLocalSearchRuns));
})

// Tells whether a file from the network lies on this console already.
//   In:  r3 list: {1 if it may be used, .., the files}
//        r4 name: its name
//        r5 checkNumber: the address of its check number (20 bytes), or 0
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82404EB0, network_list_has_file, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, checkNumber = ctx.r5.u32;
    constexpr uint32_t kLockOfFiles = 50;
    GuestFrame frame(ctx, base, 48);
    // Another thread may be writing the list
    Call(ctx, base, lock_take, uint32_t(kLockOfFiles));
    const bool hasIt = Load8(list) != 0 && Call(ctx, base, web_cache_find_file, list, name, checkNumber) != kNone;
    Call(ctx, base, lock_release, uint32_t(kLockOfFiles));
    return hasIt;
})

// A player wants to join another session. If this console may decide that alone, the wish is noted here and its own update does the rest; if
// other consoles are in the party, their leader is asked.
//   In:  r3 isAlone: 1 = only this console, whatever the party does
//        r4 flag: what else goes with the wish
//        r5 mustLead: 1 if it only counts when this console leads the party
//        r6 reason: why it is joined
//        r7 sessionId: the address of the session's number (8 bytes)
//        r8 sessionKey: of its key (16 bytes)
//        r9 address: of the address of its leader (36 bytes)
//   Out: r3 = 1 if the wish was noted or sent
// (name unconfirmed)
H3_REPLACE_INT(82406DF8, party_ask_to_join, {
    const uint32_t isAlone = ctx.r3.u32, flag = ctx.r4.u32, mustLead = ctx.r5.u32, reason = ctx.r6.u32, sessionId = ctx.r7.u32;
    const uint32_t sessionKey = ctx.r8.u32, address = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // This console is in that session already
    if (Call(ctx, base, sessions_find_by_id, Load32(kNetworkSessions), sessionId) != 0)
        return 0;
    // Is there a party now? With one console in it, it is this console alone
    const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kPartySession) : 0, party = session != 0 && Load32(session + 424440) != 0 ? session : 0;
    if (!True(isAlone))
    {
        if (True(mustLead) && !True(Call(ctx, base, network_session_is_host)))
            return 0;
        if (party == 0)
            return 0;  // nobody could be asked
    }
    if (True(isAlone) || Load32(party + 64) == 1)
    {
        // Note the wish
        Store32(kJoinReason, reason);
        Store64(kJoinSession, Load64(sessionId));
        Call(ctx, base, memory_copy, kJoinKey, sessionKey, 16u);
        Call(ctx, base, memory_copy, kJoinAddress, address, 36u);
        Call(ctx, base, random_number_make_not_zero);
        Store64(kJoinNumber, ctx.r3.u64);
        Store32(kJoinStep, 0);
        Store8(kJoinFlag, flag);
        return 1;
    }
    // Put the same into a message for the party's leader: {.., +16 the wish's number, +24 the step, +28 the session, +36 its key, +52 the
    // address, +88 the reason, .., +96 the flag, ..}
    const uint32_t wish = frame.Address(0);
    SetToZero(wish, 104);
    Store32(wish + 88, reason);
    Store64(wish + 28, Load64(sessionId));
    Call(ctx, base, memory_copy, wish + 36, sessionKey, 16u);
    Call(ctx, base, memory_copy, wish + 52, address, 36u);
    Call(ctx, base, random_number_make_not_zero);
    Store64(wish + 16, ctx.r3.u64);
    Store8(wish + 96, flag);
    Store32(wish + 24, 0);
    Call(ctx, base, shared_join_data_ask, party + 0x65818, wish);
    return 1;
})

// Sends the next pieces of what this console wants to tell a server, but not more than the connection should carry.
//   In:  r3 stream: {.., +48 the connection, +52 where the bytes come from, .., +4152 how many bytes of the answer came, .., +4168 and
//          +4176 the time now and the time before, +4184 how many bytes a second at most, or -1, +4188 the state}
//   Out: r3 = 1 if all is well
// (name unconfirmed)
H3_REPLACE_INT(82408CD0, stream_send_question, {
    const uint32_t stream = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4192);
    constexpr uint32_t kThousandth = 0x82000DC0, kTicksToMilliseconds = 0x820586F0, kPieceBytes = 4096;
    constexpr uint32_t kMustWait = 0x2733, kCantBeReached = 0x2751;  // numbers of the console for what went wrong
    const uint32_t number = frame.Address(0), piece = frame.Address(32);
    const uint32_t speed = Load32(stream + 4184);
    uint32_t allowed = kNone;
    Store32(number, kNone);
    if (speed != kNone)
    {
        // The time since the last call, times the speed
        const uint64_t timeNow = Load64(stream + 4168), timeBefore = Load64(stream + 4176);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(speed))));
        Store64(frame.Address(16), timeNow - timeBefore);
        const double milliseconds = double(int64_t(timeNow - timeBefore)) * std::bit_cast<double>(Load64(kTicksToMilliseconds));
        allowed = ToWhole((milliseconds * double(int32_t(speed))) * std::bit_cast<double>(Load64(kThousandth)));
        Store32(number, allowed);
    }
    // Gives a piece to the network. Tells how many bytes it took, -2 if it would have to wait, -1 if the other side can't be reached, and -3 for
    // anything else
    const auto SendPiece = [&](uint32_t size) -> int32_t
    {
        // Only over a connection that is open (bit 0)
        const uint32_t socket = Load32(stream + 48);
        if (Load8(kNetworkCanBeUsed) == 0 || Load8(vars::kNetworkHasBegun) == 0 || (Load32(socket + 8) & 1) == 0)
            return 0;
        const int32_t sent = int16_t(Call(ctx, base, network_send, Load32(socket), piece, Signed16(size), 0u));
        if (sent != -1)
            return sent;
        const uint32_t error = Call(ctx, base, network_get_last_error);
        return error == kMustWait ? -2 : error == kCantBeReached ? -1 : -3;
    };
    // Up to 4 KB at a time, as long as the connection takes them
    while (allowed == kNone || int32_t(allowed) > 0)
    {
        const uint32_t position = Load32(Load32(stream + 52) + 2824);
        Store32(number, 0);
        // It takes nothing now: later
        if (!True(Call(ctx, base, socket_can_send, Load32(stream + 48))))
            return 1;
        const uint32_t size = allowed == kNone || int32_t(allowed) >= int32_t(kPieceBytes) ? kPieceBytes : allowed;
        if (!True(CallMethod(ctx, base, Load32(stream + 52), 8, piece, size, number)))
            return 0;
        const uint32_t read = Load32(number);
        const int32_t sent = read != 0 ? SendPiece(read) : 0;
        // Not all of it went out: go back in the source, and send the rest the next time
        if (sent == -2 || (sent > 0 && sent < int32_t(Load32(number))))
        {
            Store32(Load32(stream + 52) + 2824, position + (sent > 0 ? uint32_t(sent) : 0));
            return 1;
        }
        if (sent <= 0)
            return 0;
        if (allowed != kNone)
            allowed -= uint32_t(sent);
        // That was all: now the answer is waited for (3)
        if (!True(CallMethod(ctx, base, Load32(stream + 52), 16)))
            continue;
        Store32(stream + 4152, 0);
        Store32(stream + 4188, 3);
        return 1;
    }
    return 1;
})

// Unpacks the session value "first-players" from a packet: the players and consoles with whom a match begins. Tests that no console and
// no player is in there twice, and that each player sits at a console that is there, too.
//   In:  r3 the packet
//        r4 players: gets it {1 if there is one, +4 which consoles are there, +8 their hardware numbers (6 bytes each), .., +112 the 16
//          players (296 bytes each)}
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82411E68, session_value_first_players_read, {
    const uint32_t packet = ctx.r3.u32, players = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kMost = 16, kNumberBytes = 6, kPlayerBytes = 296;
    const uint32_t isThere = Call(ctx, base, bitstream_read_bool, packet);
    Store8(players, isThere);
    if (!True(isThere))
        return 1;
    const auto ReadHardwareNumber = [&](uint32_t to)
    {
        Call(ctx, base, bitstream_read_bits_64, packet, 48u);
        const uint64_t number = ctx.r3.u64;
        for (uint32_t i = 0; i < kNumberBytes; ++i)
            Store8(to + i, uint32_t(number >> (40 - i * 8)));
    };
    const auto HasConsole = [&](uint32_t console) { return (ShiftBit(console) & Load32(players + 4)) != 0; };
    const auto IsConsole = [&](uint32_t console, uint32_t number) { return CompareBytes(players + 8 + console * kNumberBytes, number,
        kNumberBytes) == 0; };
    // Which of the 16 consoles are there, one bit for each, and their hardware numbers
    Store32(players + 4, Call(ctx, base, bitstream_read_bits, packet, 16u));
    bool isRight = true;
    for (uint32_t i = 0; i < kMost; ++i)
    {
        if (!HasConsole(i))
            continue;
        const uint32_t number = players + 8 + i * kNumberBytes;
        ReadHardwareNumber(number);
        // None of those before may have the same
        for (uint32_t j = 0; j < i; ++j)
            if (HasConsole(j) && IsConsole(j, number))
                isRight = false;
    }

    // Each player: {is there, +1 sits at none of the consoles, +2 controller, +4 user, +8 the hardware number of the console, +14 the player's
    // number, .., +24 what the others must know, .., +224 what the player has chosen}
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t player = players + 112 + i * kPlayerBytes;
        const uint32_t hasPlayer = Call(ctx, base, bitstream_read_bool, packet);
        Store8(player, hasPlayer);
        if (!True(hasPlayer))
            continue;
        const uint32_t isElsewhere = Call(ctx, base, bitstream_read_bool, packet);
        Store8(player + 1, isElsewhere);
        if (True(isElsewhere))
        {
            Store16(player + 2, kNone);
            Store32(player + 4, kNone);
        }
        else
        {
            ReadHardwareNumber(player + 8);
            Store16(player + 2, Call(ctx, base, bitstream_read_bits, packet, 2u));
            Store32(player + 4, Call(ctx, base, bitstream_read_bits, packet, 2u));
        }
        Call(ctx, base, bitstream_read_raw, packet, player + 14, 64u);
        const uint32_t propertiesAreRight = Call(ctx, base, bitstream_read_player_properties, packet, player + 24, 0u);
        const uint32_t choicesAreRight = Call(ctx, base, bitstream_read_player_choices, packet, player + 224, 0u);
        isRight = isRight && True(propertiesAreRight) && True(choicesAreRight);
        // Is the player's console one of those above?
        const bool isAtConsole = Load8(player + 1) == 0;
        if (isRight && isAtConsole)
        {
            isRight = false;
            for (uint32_t j = 0; j < kMost; ++j)
                isRight = isRight || (HasConsole(j) && IsConsole(j, player + 8));
        }
        // Nobody before may have the same number, or the same controller at the same console
        for (uint32_t j = 0; j < i && isRight; ++j)
        {
            const uint32_t other = players + 112 + j * kPlayerBytes;
            if (Load8(other) == 0)
                continue;
            isRight = CompareBytes(player + 14, other + 14, 8) != 0;
            if (isAtConsole && CompareBytes(player + 8, other + 8, kNumberBytes) == 0)
                isRight = isRight && Load16(player + 2) != Load16(other + 2) && Load32(player + 4) != Load32(other + 4);
        }
    }
    return isRight ? 1 : 0;
})

// Sets the rules of the match for the whole session; only the leading console may do it. The other consoles are only told when the rules
// really are others than before.
//   In:  r3 shared: the shared value: see game/shared_values.h; +44 1 if there are rules, +48 the rules
//        r4 rules: the new rules, or 0 for none
//   Out: r3 = 1 if they are set
H3_REPLACE_INT(82413140, shared_match_rules_set, {
    const uint32_t shared = ctx.r3.u32, rules = ctx.r4.u32;
    constexpr uint32_t kAreThere = 44, kRules = 48, kRulesBytes = 612;
    GuestFrame frame(ctx, base, 32);
    if (!True(Call(ctx, base, session_is_established_host, shared)))
        return 0;
    const auto TellOthers = [&] {
        h3::native::shared_values::NoteNewValue(shared);
        // The value's first function hears of the change
        CallMethod(ctx, base, shared, 0);
    };
    if (rules == 0)
    {
        // No rules any more
        if (Load8(shared + kAreThere) != 0)
        {
            Store8(shared + kAreThere, 0);
            Call(ctx, base, memory_fill, shared + kRules, 0u, uint32_t(kRulesBytes));
            TellOthers();
        }
        return 1;
    }
    // Rules that make no sense aren't taken
    if (Load32(rules) == 0 || !True(Call(ctx, base, rules_are_valid, rules)))
    {
        Call(ctx, base, rules_are_valid_after_packing, rules);
        return 0;
    }
    Store8(shared + kAreThere, 1);
    if (!True(Call(ctx, base, game_rules_are_same, rules, shared + kRules)) ||
        (Load32(shared + h3::native::shared_values::kBits) & h3::native::shared_values::kIsSet) == 0)
    {
        Call(ctx, base, game_rules_copy, shared + kRules, rules);
        TellOthers();
    }
    return 1;
})

// Unpacks the session value "playlist" from a packet: which kind of match is played, how many players and teams it has, what it demands
// of them, and its limits.
//   In:  r3 the packet
//        r4 playlist: gets it, 76 bytes: {its number, .., +3 it is ranked, .., +6 it has teams, .., +12 and +16 two fractions, .., +32
//        when it was chosen, +36 the most players of a party, .., +60, +64, +68 who may speak with whom before, in and after the match,
//        +72 only friends}. Not all of them are understood
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82414208, session_value_playlist_read, {
    const uint32_t packet = ctx.r3.u32, playlist = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The packet has only as many bits as each number needs
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, packet, bits); };
    const auto ReadMark = [&] { return Call(ctx, base, bitstream_read_bool, packet); };
    const auto ReadWord = [&] { return Call(ctx, base, bitstream_read_bits_64, packet, 32u); };
    Store16(playlist, Read(16));
    // Whether it is ranked, whether it has teams, and others
    Store8(playlist + 2, Read(5));
    Store8(playlist + 3, ReadMark());
    Store8(playlist + 4, ReadMark());
    Store8(playlist + 5, ReadMark());
    // +40 (one more than the setting +172 of the playlist's file) and +8 (its setting +496) are numbers that aren't understood
    Store32(playlist + 40, Read(10));
    Store8(playlist + 6, ReadMark());
    Store32(playlist + 8, Read(7));
    // Two fractions, as they are
    Store32(playlist + 12, ReadWord());
    Store32(playlist + 16, ReadWord());
    // Two large numbers, a mark, and the time (in seconds) at which the playlist was chosen
    Store32(playlist + 20, Read(30));
    Store32(playlist + 24, Read(30));
    Store8(playlist + 28, ReadMark());
    Store32(playlist + 32, ReadWord());
    // How large a party may be, and four numbers that aren't understood
    Store32(playlist + 36, Read(4) + 1);
    Store32(playlist + 44, Read(7));
    Store32(playlist + 48, Read(4));
    Store32(playlist + 52, Read(4));
    Store32(playlist + 56, Read(4));
    // Who may speak with whom: before, in and after the match
    for (uint32_t at = 60; at <= 68; at += 4)
        Store32(playlist + at, Read(2));
    Store8(playlist + 72, ReadMark());
    // These three choices must be 0 to 3
    if (IsBroken(packet))
        return 0;
    return Load32(playlist + 60) < 4 && Load32(playlist + 64) < 4 && Load32(playlist + 68) < 4 ? 1 : 0;
})

// Notes for one other console that something about a shared thing has changed, so that it is told in a later packet. Things of which
// nothing was noted yet also go into the list of those that have news.
//   In:  r3 view: what the other console knows {.., +12 its number, .., +24 the shared things, .., +40 for each thing 16 bytes: +2 its
//          state, +8 what has changed, .., +16564 how many things have news}
//        r4 thing: the handle of the thing
//        r5 changes: what has changed, one bit for each value
H3_REPLACE_INT(8241A780, shared_thing_note_change_for_console, {
    const uint32_t view = ctx.r3.u32, thing = ctx.r4.u32, changes = ctx.r5.u32;
    // 0x3FF: the lowest 10 bits of a handle are the place in the list
    const uint32_t entryOffset = (thing & 0x3FF) << 4;
    const uint32_t entry = entryOffset + view;
    // State 3: that console has the thing. Its bit at +70 there says that it needs no news
    if (Load16(entry + 42) == 3 && (uint32_t(Load16(((thing & 0x3FF) << 2) + Load32(view + 24) + 70)) & ShiftBit(Load32(view + 12))) == 0
        && Load32(entry + 48) == 0)
    {
        // The first news about it: count it, and set its bit
        Store32(view + 16564, Load32(view + 16564) + 1);
        // The list of those with news: one bit for each thing, 64 in a word, from +16424 on
        const uint32_t word = (thing & 0x3FF) >> 6;
        const uint32_t wordPlace = word + 2053;
        const uint32_t wordOffset = wordPlace << 3;
        Store64(wordOffset + view, (ppc::Sld(1, uint32_t(uint64_t(thing & 0x3FF) & 63))) | (Load64(wordOffset + view)));
    }
    Store32(entry + 48, changes | Load32(entry + 48));
    return ctx.r3.u32;
})

// Reads from a packet what a console says about its players when it wants to join: which kind of match, how many, their ranks and teams,
// and what they wish.
//   In:  r3 the packet
//        r4 players: gets it {the playlist, +2 .., +4 how many players, +8 which of them are there, +12 rank and team of each, .., +140
//          to +148 three skills, .., +156 to +192 limits and wishes}
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82423DB8, join_players_read, {
    const uint32_t packet = ctx.r3.u32, players = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kMostPlayers = 16;
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, packet, count); };
    // Which playlist, and which players sit at that console: the rank and the team of each
    Store16(players, Bits(16));
    Store8(players + 2, Call(ctx, base, bitstream_read_bool, packet));
    Store32(players + 4, Bits(4) + 1);
    Store32(players + 8, Bits(16));
    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        if ((ShiftBit(i) & Load32(players + 8)) == 0)
            continue;
        Store32(players + 12 + i * 8, Bits(5));
        Store32(players + 16 + i * 8, Bits(4));
    }
    bool isRight = int32_t(Load32(players + 4)) >= 1 && int32_t(Load32(players + 4)) <= int32_t(kMostPlayers);
    const auto Read = [&](uint32_t at, uint32_t bits, int32_t least, int32_t most)
    {
        Store32(players + at, Bits(bits));
        const int32_t number = int32_t(Load32(players + at));
        isRight = isRight && number >= least && number <= most;
    };
    // Three skills, from 1 to 50
    Read(140, 6, 1, 50);
    Read(144, 6, 1, 50);
    Read(148, 6, 1, 50);
    Store32(players + 152, Call(ctx, base, bitstream_read_bits_64, packet, 32u));
    // Numbers with limits, some of which describe the wish of the party. What each one means isn't known here
    Read(156, 4, 0, 13);
    Store32(players + 160, Bits(16));
    Store32(players + 164, Bits(16));
    Read(168, 5, 0, 15);
    Read(172, 2, 0, 3);
    Read(176, 3, 0, 4);
    Read(180, 7, 0, 107);
    Read(184, 4, 0, 11);
    Read(188, 2, 0, 3);
    Store8(players + 192, Bits(4));
    // Did the packet end too early?
    return isRight && !IsBroken(packet) ? 1 : 0;
})

// Tells how this kind of event is sent: a player wants to do something in the Forge.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent
//        r4 kind: the functions of this kind of event
//        r5 the event
//   Out: r3 = answerAt
H3_REPLACE_INT(82429C58, editor_request_get_importance, {
    const uint32_t answerAt = ctx.r3.u32, event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // The lowest 23 bits get the number of bits, bit 23 the mark; the others stay
    const uint32_t before = Load32(answerAt);
    Store32(answerAt, (before & 0x7FFFFF) | 0x800000);
    const uint32_t fewestBits = Call(ctx, base, editor_request_get_fewest_bits, 0u, event);
    Store32(answerAt, (((before & 0x7FFFFF) | 0x800000) & 0xFF800000) | (fewestBits & 0x7FFFFF));
    return answerAt;
})

// Reads the bytes of this kind of event from a packet: a piece of glass breaks.
//   In:  r5 event: gets them {which group of glass, +4 which piece, +8 a fraction or number, +12 where it was hit}
//        r6 stream: the packet
//   Out: r3 = 1
H3_REPLACE_INT(8242CCE0, breakable_surface_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // The packet has numbers from 0 on, so that 0 can mean none (-1)
    Store32(event, Call(ctx, base, bitstream_read_bits, stream, 12u) - 1);
    Store32(event + 4, Call(ctx, base, bitstream_read_bits, stream, 17u) - 1);
    Store32(event + 8, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    // Where it was hit, with 13 bits for each axis
    Call(ctx, base, bitstream_read_point, stream, event + 12, 13u, 0u);
    return 1;
})

// Reads from a packet which group of glass is meant.
//   In:  r5 description: gets it, 16 bytes
//        r6 stream: the packet
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(8242CF08, glass_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Store16(description, Call(ctx, base, bitstream_read_bits_64, stream, 16u));
    // 0xFFFF would be none
    return EndedTooEarly(stream) || Load16(description) == 0xFFFF ? 0 : 1;
})

// Reads from a packet which pieces of a group of glass are broken, if there is something new.
//   In:  r5 changes: gets which values were there, one bit for each
//        r7 state: gets the values
//        r8 stream: the packet
//   Out: r3 = 1
H3_REPLACE_INT(8242D040, glass_shared_read_state, {
    const uint32_t changes = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    // The packet begins with whether something is there. Then one bit for each piece
    if (!True(Call(ctx, base, bitstream_read_bool, stream)))
        return 1;
    Store32(state, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    Store32(changes, Load32(changes) | 1);
    return 1;
})

// Reads from a packet what this console must know to make the same character as another one: what kind it is, how it looks, and in which
// campaign team it is.
//   In:  r5 description: gets it, 56 bytes: {what kind of thing it is, .., +16 how it looks, .., +48 a word, +52 its team in the campaign, or -1}
//        r6 stream: the packet
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8242FD70, unit_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // What kind of thing it is, and how the player has made it look
    const bool isKindGood = True(Call(ctx, base, shared_object_read_description, description, stream));
    const bool isLookGood = True(Call(ctx, base, bitstream_read_player_look, stream, description + 16, 0u));
    Store32(description + 48, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    // The team, only if there is one
    const bool hasTeam = True(Call(ctx, base, bitstream_read_bool, stream));
    Store32(description + 52, hasTeam ? Call(ctx, base, bitstream_read_bits, stream, 5u) : kNone);
    return !EndedTooEarly(stream) && isKindGood && isLookGood ? 1 : 0;
})

// Reads from a packet what has changed about a character: who controls it, in which vehicle it sits, where it looks, which weapons and
// grenades it has, whether it can't be seen, and more. Each part stands behind a bit that says whether it is there. It tests on the way
// that everything is allowed.
//   In:  r4 thing: the number of the shared thing that the values belong to
//        r5 changes: gets which values were there, one bit for each
//        r7 state: gets the values
//        r8 stream: the packet
//        r9 hasSharedNumbers: 1 if other things are named by their number in the network, 0 by their handle
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82430738, unit_shared_read_state, {
    const uint32_t changes = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32, hasSharedNumbers = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kWeaponName = 0x82048868, kEquipmentName = 0x820488D4;
    // Which values were there
    enum Change : uint32_t
    {
        kOwner = 1u << 14,
        kSeat = 1u << 15,
        kAim = 1u << 16,
        kHands = 1u << 17,
        kFirstWeapon = 1u << 18,      // four of them
        kFirstAmmunition = 1u << 22,  // four, too
        kGrenades = 1u << 26,
        kHiding = 1u << 27,
        kEquipment = 1u << 28,
        kMarks = 1u << 29,
        kNumberA = 1u << 30,
        kNumberB = 1u << 31
    };
    bool isGood = True(Call(ctx, base, shared_object_read_state, 0u, changes, state, stream, hasSharedNumbers));
    const auto Has = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto Note = [&](uint32_t change) { Store32(changes, Load32(changes) | change); };

    // Who controls it: a player, or the AI
    if (Has())
    {
        // Each number is -1 if it isn't there. `end` is the first one that isn't allowed any more, or 0 if nothing is known about that
        const auto ReadNumber = [&](uint32_t at, uint32_t bits, int32_t end)
        {
            if (!Has())
            {
                Store16(at, kNone);
                return;
            }
            Store16(at, Bits(bits));
            isGood = isGood && Short(at) != -1 && (end == 0 || (Short(at) >= 0 && Short(at) < end));
        };
        const uint32_t player = state + 160, remoteControl = state + 162, squad = state + 164, group = state + 166, startingPlace = state + 168;
        ReadNumber(player, 4, 17);
        // The number of its place in the network's list of those who are controlled from another console
        ReadNumber(remoteControl, 4, 17);
        // A level has 335 squads at most
        ReadNumber(squad, 9, 335);
        ReadNumber(group, 5, 0);
        ReadNumber(startingPlace, 5, 0);
        // A player and a place in that list at the same time can't be right
        isGood = isGood && (Short(player) == -1 || Short(remoteControl) == -1);
        Note(kOwner);
    }
    // Its vehicle, and the seat there: no vehicle and no seat, or a vehicle and a seat from 0 to 63
    if (Has())
    {
        const uint32_t vehicleShared = state + 172, seat = state + 176, vehicle = state + 280;
        if (Has())
        {
            if (True(hasSharedNumbers))
            {
                const uint32_t low = Bits(10);
                Store32(vehicleShared, (Bits(4) << 28) | low);
            }
            else
                Store32(vehicle, Bits(32));
            Store16(seat, Bits(6));
        }
        else
        {
            Store32(vehicle, kNone);
            Store32(vehicleShared, kNone);
            Store16(seat, kNone);
        }
        Note(kSeat);
        const bool hasVehicle = Load32(True(hasSharedNumbers) ? vehicleShared : vehicle) != kNone;
        isGood = isGood && (hasVehicle ? Short(seat) >= 0 && Short(seat) < 64 : Short(seat) == -1);
    }
    // Where it looks, packed into 19 bits
    if (Has())
    {
        Call(ctx, base, vector3d_unpack_19_bits, Bits(19), state + 180);
        Note(kAim);
        isGood = isGood && True(Call(ctx, base, vector3d_is_unit, state + 180));
    }
    // Which weapons it holds: a hand can't hold the same one as the other
    const auto ReadHands = [&]
    {
        const uint32_t first = state + 194, second = state + 195;
        Store16(state + 192, Bits(5) - 1);
        Store8(first, Bits(3) - 1);
        Store8(second, Bits(3) - 1);
        isGood = isGood && (Byte(first) == -1 || Byte(first) != Byte(second));
    };
    if (Has())
    {
        ReadHands();
        Note(kHands);
    }
    // A number from 0 to 1
    const double whole = Real(kOne), nothing = Real(kZero);
    const auto ReadPart = [&](uint32_t bits)
    {
        const uint32_t packed = Bits(bits);
        ctx.f1.f64 = nothing;
        ctx.f2.f64 = whole;
        Call(ctx, base, real_dequantize, packed, 0u, 0u, bits, 1u);
        return ctx.f1.f64;
    };
    // Its four weapons, 16 bytes each
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t weapon = state + 196 + i * 16, look = weapon + 4;
        if (Has())
        {
            // What kind it is, which look it has (-1 to 8), and a number of 12 bits. Which weapons the hands hold may have changed with it
            Store32(weapon, Call(ctx, base, tag_read_from_message, kWeaponName, stream));
            Store16(look, Bits(4) - 1);
            Store16(weapon + 6, Bits(12));
            Note(kFirstWeapon << i);
            isGood = isGood && Short(look) >= -1 && Short(look) < 9;
            ReadHands();
        }
        if (!Has())
            continue;
        // What is loaded and what is left, and for weapons with a battery how much is in it
        Store16(weapon + 8, Bits(8));
        Store16(weapon + 10, Bits(11));
        StoreFloat(weapon + 12, ReadPart(7));
        Note(kFirstAmmunition << i);
    }
    // Its grenades, four kinds, less than 128 of each
    if (Has())
    {
        const uint32_t grenades = state + 260;
        Store32(grenades, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
        Note(kGrenades);
        for (uint32_t i = 0; i < 4; ++i)
            isGood = isGood && Load8(grenades + i) < 128;
    }
    // Whether it can't be seen, and how far that goes
    if (Has())
    {
        Store8(state + 264, Call(ctx, base, bitstream_read_bool, stream));
        StoreFloat(state + 268, ReadPart(6));
        StoreFloat(state + 272, ReadPart(6));
        StoreFloat(state + 276, ReadPart(6));
        Note(kHiding);
    }
    if (Has())
    {
        Store32(state + 284, Call(ctx, base, tag_read_from_message, kEquipmentName, stream));
        Note(kEquipment);
    }
    // Two marks and two numbers, whose meaning isn't known here
    if (Has())
    {
        Store8(state + 293, Call(ctx, base, bitstream_read_bool, stream));
        Store8(state + 294, Call(ctx, base, bitstream_read_bool, stream));
        Note(kMarks);
    }
    if (Has())
    {
        Store8(state + 292, Bits(8));
        Note(kNumberA);
    }
    if (Has())
    {
        Store8(state + 295, Bits(4));
        Note(kNumberB);
    }
    // Did the packet end too early?
    const bool isWhole = !EndedTooEarly(stream);
    return isGood && isWhole ? 1 : 0;
})

// Reads the bytes of this kind of event from a packet: a character picks something up.
//   In:  r5 event: gets them {how, +4 what, +8 which weapon, if it is one}
//        r6 stream: the packet
//   Out: r3 = 1
H3_REPLACE_INT(824334F8, unit_pickup_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kThingName = 0x82048B08, kWeapon = 1;
    // Which way of picking up, and what
    Store16(event, Call(ctx, base, bitstream_read_bits, stream, 3u));
    Store32(event + 4, Call(ctx, base, tag_read_from_message, kThingName, stream));
    // A weapon: which of them
    if (Load16(event) == kWeapon)
        Store16(event + 8, Call(ctx, base, bitstream_read_bits_64, stream, 16u));
    return 1;
})

// Reads from a packet what this console must know to make the same thing as another one.
//   In:  r5 description: gets what kind of thing it is
//        r6 stream: the packet
//   Out: r3 = 1 if it is good
H3_REPLACE_INT(82434AE8, generic_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all things have
    const bool isKindGood = True(Call(ctx, base, shared_object_read_description, description, stream));
    Store32(description + 16, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    return !EndedTooEarly(stream) && isKindGood ? 1 : 0;
})

// Reads the bytes of this kind of event from a packet: a shot sticks to something, or to the level.
//   In:  r5 event: gets them {1 if to a thing, +4 which part of it, +8 .., +12 where, +24 its direction, packed, or -1}
//        r6 stream: the packet
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82436918, projectile_attached_read, {
    const uint32_t event = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isOnThing = Call(ctx, base, bitstream_read_bool, stream);
    Store8(event, isOnThing);
    if (True(isOnThing))
    {
        // To a thing: the place is measured from it, in a small box
        Store32(event + 4, Call(ctx, base, bitstream_read_bits, stream, 8u));
        const uint32_t boxKind = Call(ctx, base, bitstream_read_bits, stream, 1u);
        Store32(event + 8, boxKind);
        Call(ctx, base, bitstream_read_point_in_fixed_box, stream, event + 12, boxKind, 13u);
    }
    else
    {
        // To the level: the place in the level
        Store32(event + 4, kNone);
        Store32(event + 8, 0);
        Call(ctx, base, bitstream_read_point, stream, event + 12, 13u, 0u);
    }
    // Its direction, packed into one number, or -1
    Store32(event + 24, Call(ctx, base, bitstream_read_bits_64, stream, 32u));
    return 1;
})

// Counts one more packet and its bytes, both for the present part of the count and for all time.
//   In:  r3 count: {packets (8 bytes), +8 bytes (8 bytes), .., +20 and +24 the present part, ..}
//        r4 size: how many bytes
//   Out: r3 = what the update leaves
H3_REPLACE_INT(8243C960, traffic_count_add, {
    const uint32_t count = ctx.r3.u32, size = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // First begin a new part of the count if the present one is over
    const uint32_t update = Call(ctx, base, traffic_count_update, count);
    // For all time
    Store64(count, Load64(count) + 1);
    Store64(count + 8, Load64(count + 8) + uint64_t(int64_t(int32_t(size))));
    // For the present part
    Store32(count + 20, Load32(count + 20) + 1);
    Store32(count + 24, Load32(count + 24) + size);
    return update;
})

// Goes through the players that were found and notes those who have left too many matches of the kind that is played, both for the
// player and for the player's party.
//   In:  r3 session: the session {.., +4748 how many matches a player has begun, +4752 how many of them the player has ended, 312 bytes each}
//        r4 playlist: {.., +164 how many percent may be broken off, +168 how large a party may be for this to count}
//        r5 gathering: the players {.., +8 which are there, +16 their parties, .., +192 what was noted, .., +472 how large each party
//        is, .., +500 what was noted for it}
//   Out: r3 = 18, that means all is well
// (name unconfirmed)
H3_REPLACE_INT(8243E110, gathering_check_quitters, {
    const uint32_t session = ctx.r3.u32, playlist = ctx.r4.u32, gathering = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kMost = 16, kPartyBytes = 32, kAllIsWell = 18;
    enum Mark : uint32_t
    {
        kLeavesTooOften = 1,
        kSkillDiffers = 2
    };
    const double hundred = Real(kHundred);
    for (uint32_t i = 0; i < kMost; ++i)
    {
        // Is somebody in this place?
        if ((ShiftBit(i) & Load32(gathering + 8)) == 0)
            continue;
        const uint32_t skill = gathering + 200 + i * 16, matches = session + 4748 + i * 312;
        // The party: {how large it is, .., +28 (byte) what was noted, ..}
        const uint32_t party = gathering + 472 + Load32(gathering + 16 + i * 8) * kPartyBytes;
        const auto Note = [&](uint32_t mark)
        {
            Store8(gathering + 192, Load8(gathering + 192) | mark);
            Store8(party + 28, Load8(party + 28) | mark);
        };
        // The skill, and the number behind it that should be the same, aren't
        if (Load32(skill + 12) != Load32(skill))
            Note(kSkillDiffers);
        // Leaving only counts for small parties
        if (int32_t(Load32(party)) > int32_t(Load32(playlist + 168)))
            continue;
        // 100 minus the percent of matches that the player has ended
        const uint32_t begun = Load32(matches), ended = Load32(matches + 4);
        const uint32_t broken = int32_t(begun) > 0 ? ToWhole(-Single(Single(ToReal(ended) / ToReal(begun)) * hundred - hundred)) : 0;
        if (int32_t(broken) > int32_t(Load32(playlist + 164)))
            Note(kLeavesTooOften);
    }
    return kAllIsWell;
})

// One tick of the search for games: takes over what the service has found, tests the connections to these games, counts them, and begins
// the next round when it is time.
//   In:  r3 search: the state of the search: its first byte are bits {4 results are awaited, 0x10 connections are tested, 0x20 it has
//          waited for another search, 0x40 it stands still}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8243ED60, game_search_update, {
    const uint32_t search = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    enum Mark : uint32_t
    {
        kAwaitsResults = 4,
        kTestsConnections = 0x10,
        kHasWaited = 0x20,
        kStandsStill = 0x40
    };
    constexpr uint32_t kIsBusy = 1;
    const uint32_t marks = Load8(search);
    if ((marks & kStandsStill) != 0)
        return search;
    uint32_t last = search;
    // Nothing is under way: begin the next round
    if ((marks & (kAwaitsResults | kTestsConnections)) == 0)
    {
        last = Call(ctx, base, session_search_get_state);
        if (last == kIsBusy)
            // The service is still busy with an old search: note it, and only look after what is there
            Store8(search, marks | kHasWaited);
        else
        {
            if ((marks & kHasWaited) != 0)
                Store8(search, marks & ~uint32_t(kHasWaited));
            last = Call(ctx, base, game_search_begin_round, search);
        }
    }
    // Look after both: the results, and the connections to the games that were found
    if ((Load8(search) & kAwaitsResults) != 0)
        last = Call(ctx, base, game_search_take_results, search);
    if ((Load8(search) & kTestsConnections) == 0)
        return last;
    Call(ctx, base, game_search_check_connections, search);
    return Call(ctx, base, game_search_count_states, search);
})

// Sends a report about a player of this console to the server of the game, with up to 5 entries of 48 bytes. The report is marked
// "lche".
//   In:  r3 player: 56 bytes about the player
//        r4 the entries
//        r5 count: how many
//   Out: r3 = 1 if it is on its way
// (name unconfirmed)
H3_REPLACE_INT(82445178, event_report_send_local, {
    constexpr uint32_t kReportKind = 0x82049ED8;
    const uint32_t player = ctx.r3.u32, entries = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 848);
    const uint32_t mayReport = Call(ctx, base, console_is_online);
    if (True(mayReport))
    {
        // What it says: this console, the player, the entries
        Call(ctx, base, memory_fill, frame.Address(8), 0u, 252u);
        Call(ctx, base, network_get_console_number);
        const uint64_t ownNumber = ctx.r3.u64;
        Store64(frame.Address(0), ownNumber);
        Call(ctx, base, memory_copy, frame.Address(204), player, 56u);
        Store32(frame.Address(8), count);
        if (int32_t(count) > 0)
            Call(ctx, base, memory_copy, frame.Address(12), entries, count * 48);
        // Around it: the marks "bnwe" and "enwe" for the beginning and the end, and the version of the game
        Call(ctx, base, memory_fill, frame.Address(272), 0u, 532u);
        Store16(frame.Address(278), 0);
        Store32(frame.Address(272), 0x626E7765);
        Store16(frame.Address(276), 2);
        Store32(frame.Address(280), 0x2E4F);
        Store32(frame.Address(800), 0x656E7765);
        // "lche", then the report itself
        Store32(frame.Address(284), 0x6C636865);
        Call(ctx, base, memory_copy, frame.Address(288), frame.Address(0), 260u);
        return Call(ctx, base, report_pack_and_send, 3u, frame.Address(272), 532u, kReportKind);
    }
    return 0;
})

// Sends a report about a player of another console to the server of the game, with up to 5 entries of 48 bytes. The report is marked
// "rche".
//   In:  r4 player: 56 bytes about the player
//        r5 the entries
//        r6 count: how many
//   Out: r3 = 1 if it is on its way
// (name unconfirmed)
H3_REPLACE_INT(82445278, event_report_send_remote, {
    constexpr uint32_t kReportKind = 0x82049ED8;
    const uint32_t player = ctx.r4.u32, entries = ctx.r5.u32, count = ctx.r6.u32;
    const uint64_t otherNumber = ctx.r3.u64;
    GuestFrame frame(ctx, base, 864);
    // (This function is a question of its own; here it only decides whether the report may go out)
    const uint32_t mayReport = Call(ctx, base, console_is_online);
    if (True(mayReport))
    {
        // What it says: this console, the other one, the player, the entries
        Call(ctx, base, memory_fill, frame.Address(8), 0u, 260u);
        Call(ctx, base, network_get_console_number);
        const uint64_t ownNumber = ctx.r3.u64;
        Store64(frame.Address(0), ownNumber);
        Store64(frame.Address(8), otherNumber);
        Call(ctx, base, memory_copy, frame.Address(212), player, 56u);
        Store32(frame.Address(16), count);
        if (int32_t(count) > 0)
            Call(ctx, base, memory_copy, frame.Address(20), entries, count * 48);
        // Around it: the marks "bnwe" and "enwe" for the beginning and the end, and the version of the game
        Call(ctx, base, memory_fill, frame.Address(272), 0u, 532u);
        Store16(frame.Address(278), 0);
        Store32(frame.Address(272), 0x626E7765);
        Store16(frame.Address(276), 2);
        Store32(frame.Address(280), 0x2E4F);
        Store32(frame.Address(800), 0x656E7765);
        // "rche", then the report itself
        Store32(frame.Address(284), 0x72636865);
        Call(ctx, base, memory_copy, frame.Address(288), frame.Address(0), 268u);
        return Call(ctx, base, report_pack_and_send, 3u, frame.Address(272), 532u, kReportKind);
    }
    return 0;
})

// Gives the online account of a player in the lobby, if the player is signed in there or sits at this console.
//   In:  r3 player: the number of the player's place
//   Out: r3 = its number (8 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT64(8246C890, lobby_player_get_account, {
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, squad_session_is_ready, frame.Address(0));
    if (!True(hasSession))
        return 0;
    const uint32_t session = Load32(frame.Address(0));
    const uint32_t members = session + 32;
    // Is somebody in this place?
    if ((ShiftBit(player & 0x1F) & (Load32(((uint32_t(int32_t(player) >> 5) + 1131) << 2) + members))) == 0)
        return 0;
    const uint32_t playerOffset = player * 312;
    const uint32_t playerAt = playerOffset + members;
    // Not signed in to the online service, and at another console
    if (Load8(playerAt + 4632) == 0 && Load32(session + 19092) != Load32(playerAt + 4540))
        return 0;
    return Load64(playerAt + 4624);
})

// Gives the difficulty that the lobby has chosen for the campaign.
//   Out: r3 = 0 to 3, or kNone if there is no lobby or no campaign
// (name unconfirmed)
H3_REPLACE_INT(8246D740, lobby_get_difficulty, {
    GuestFrame frame(ctx, base, 16);
    // Which session this console is in at the moment
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, active_session_find, frame.Address(0));
    if (!True(hasSession))
        return kNone;
    const uint32_t session = Load32(frame.Address(0));
    const uint32_t state = Load32(session + 424440);
    const uint32_t isOpen = state < 4 || state >= 10 ? 0u : 1u;
    // It must be a session that stands
    if (True(isOpen) && (Load32(session + 31104) & 1) != 0)
    {
        const uint32_t difficultyAt = (Load32(session + 31104) & 1) != 0 ? session + 0x7984 : 0;
        return Load32(difficultyAt);
    }
    return kNone;
})

// Gives the gold skulls that the lobby has turned on for the campaign.
//   Out: r3 = one bit for each
H3_REPLACE_INT(8246D7F8, lobby_get_gold_skulls, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, active_session_find, frame.Address(0));
    if (!True(hasSession))
        return 0;
    const uint32_t session = Load32(frame.Address(0));
    const uint32_t state = Load32(session + 424440);
    const uint32_t isOpen = state < 4 || state >= 10 ? 0u : 1u;
    // It must be a session that stands
    if (True(isOpen) && (Load32(session + 31156) & 1) != 0)
    {
        const uint32_t skullsAt = (Load32(session + 31156) & 1) != 0 ? session + 0x79B8 : 0;
        return Load32(skullsAt);
    }
    return 0;
})

// Gives the silver skulls that the lobby has turned on for the campaign.
//   Out: r3 = one bit for each
H3_REPLACE_INT(8246D8B0, lobby_get_silver_skulls, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    const uint32_t hasSession = Call(ctx, base, active_session_find, frame.Address(0));
    if (!True(hasSession))
        return 0;
    const uint32_t session = Load32(frame.Address(0));
    const uint32_t state = Load32(session + 424440);
    const uint32_t isOpen = state < 4 || state >= 10 ? 0u : 1u;
    // It must be a session that stands
    if (True(isOpen) && (Load32(session + 31208) & 1) != 0)
    {
        const uint32_t skullsAt = (Load32(session + 31208) & 1) != 0 ? session + 0x79EC : 0;
        return Load32(skullsAt);
    }
    return 0;
})
