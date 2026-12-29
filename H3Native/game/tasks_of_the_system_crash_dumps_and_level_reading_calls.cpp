// Functions for tasks of the console's system, points of the campaign, memory dumps after crashes, checked files, and the reading of
// level data.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084DD0, io_queue_update);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82101960, map_reader_begin_piece);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82149370, video_get_aspect_ratio);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(8219A6C0, text_append);
H3_GAME_FUNCTION(821AD0F0, crash_show_text);
H3_GAME_FUNCTION(821AD2D8, crash_report_get_folder);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AECC0, file_reference_set_name);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821C1DD8, wait_list_enter);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(8220E938, async_task_wait);
H3_GAME_FUNCTION(8220EC38, async_task_find);
H3_GAME_FUNCTION(8220ED20, memory_note_free_space);
H3_GAME_FUNCTION(8220FA18, movie_draw_picture);
H3_GAME_FUNCTION(82210CB8, text_1024_set);
H3_GAME_FUNCTION(822111A8, file_upload_show_window);
H3_GAME_FUNCTION(82211288, file_upload_close_window);
H3_GAME_FUNCTION(822113D0, text_append_print_1024);
H3_GAME_FUNCTION(82218A58, level_get_value_for_time);
H3_GAME_FUNCTION(82218F58, campaign_check_score_achievements);
H3_GAME_FUNCTION(82219AFC, crash_dump_get_game_state_end);
H3_GAME_FUNCTION(82219CC0, sprintf_30);
H3_GAME_FUNCTION(8221A850, loader_read_piece_begin);
H3_GAME_FUNCTION(8221A998, loader_read_piece_now);
H3_GAME_FUNCTION(8221AEC0, slot_table_initialize);
H3_GAME_FUNCTION(8221AFB8, content_check_signature);
H3_GAME_FUNCTION(8221B050, packed_file_wait_all);
H3_GAME_FUNCTION(8221B1D8, packed_file_read_pieces);
H3_GAME_FUNCTION(8221B438, packed_file_write_piece);
H3_GAME_FUNCTION(8221C560, signal_open_fully);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822A6200, layout_place_parts);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(822A7050, crash_file_write);
H3_GAME_FUNCTION(822AA838, jobs_make_pages);
H3_GAME_FUNCTION(822AAA40, free_list_initialize);
H3_GAME_FUNCTION(822AAB20, stream_cache_initialize);
H3_GAME_FUNCTION(822AD860, cache_control_initialize);
H3_GAME_FUNCTION(822AEEF0, resource_tables_make);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C41A0, http_stream_set_file);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824834A0, progress_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(82582338, CreateFileA);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E3B0, GlobalMemoryStatus);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(8259FA48, QueryPerformanceCounter);
H3_GAME_FUNCTION(8259FA68, CreateIoCompletionPort);
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    constexpr uint32_t kMovieUsed = 0x829E7E58;  // how much of it is used
    constexpr uint32_t kMovieSize = 0x829E7E5C;  // how large it is

    constexpr uint32_t kMovieWidth = 0x829E7D30, kMovieHeight = 0x829E7D34;  // how large the film's pictures are

    // Reads a number that another thread writes
    uint32_t Answer(uint32_t at)
    {
        const uint32_t answer = Load32(at);
        Barrier();
        return answer;
    }

    // The state of sending a file, such as a picture or a film, to the server of the makers of the game
    namespace upload
    {
        // The request comes first, 312 bytes: {what it sends: 2 a file, +4 the kind of its contents, 32 letters, +36 the name that the file gets, 260
        // letters, .., +300 the file, +304 how large it is}
        constexpr uint32_t kContentKind = 4, kContentLetters = 32, kName = 36, kNameLetters = 260, kRequestSize = 312;
        // Then the connection that carries it: {.., +300 its own copy of the request, +612 (byte) it has one, +613 the lines at its head, ..}
        constexpr uint32_t kConnection = 312, kRequestCopy = 300, kHasRequest = 612;
        constexpr uint32_t kUser = 3016, kIsSending = 3020, kShownAt = 3024;  // who sends, is it going on, and when its window was opened
        // The address at the server: {the text, 256 letters, .., +256 to +268 numbers whose meaning isn't known}
        constexpr uint32_t kAddress = 3028;
        constexpr uint32_t kFile = 3300, kPlace = 3304, kPlaceSize = 264, kWindowIsOpen = 3576;  // the stored file: its number and where it is
    }
}

// Sends a number to those who wait for events of the multiplayer rules: takes a free message, fills it in and puts it into the list.
//   In:  r4 event: the number of the event
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220CD78, engine_event_send, {
    const uint32_t event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Take a message that nobody uses. If there is none, wait until somebody gives one back
    uint32_t message = 0;
    while (message == 0)
    {
        message = Call(ctx, base, __imp__InterlockedPopEntrySList, kButtonMessagesFree);
        Barrier();
    }
    // {the next one of the list, +4 (2 bytes) 0, +6 (byte) the event, +7 (byte) 0}
    Store8(message + 6, event);
    Store8(message + 7, 0);
    Store16(message + 4, 0);
    Barrier();
    return Call(ctx, base, InterlockedPushEntrySList, kButtonMessages, message);
})

// Writes a text with numbers, as printf does, into a place of 32 letters.
//   In:  r3 out: gets the text
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(8220D018, sprintf_32, {
    const uint32_t out = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, out, 31u, format, moreArguments);
    Store8(out + 31, 0);
    return out;
})

// Gives up a task that the console's system does for the game.
//   In:  r3 task: the number of the task
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220E770, system_task_cancel, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 24u);
    const uint32_t entry = Call(ctx, base, async_task_find, task);
    if (entry != 0)
        Call(ctx, base, async_task_wait, entry);
    Add(base, kTasksLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
})

// Marks a task of the console's system so that it cleans up after itself when it is over; nobody waits for it any more.
//   In:  r3 task: the number of the task
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220E7E8, system_task_let_run_alone, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 24u);
    const uint32_t entry = Call(ctx, base, async_task_find, task);
    if (entry != 0)
        Store8(entry + 36, 1);
    Add(base, kTasksLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
})

// Waits for all tasks of the console's system that aren't over yet, and ends them. This happens when the game ends.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8220E860, system_tasks_dispose, {
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kTasks = 64, kTaskSize = 40, kRecord = 28, kState = 6, kRuns = 2;
    for (uint32_t i = 0; i < kTasks; ++i)
    {
        const uint32_t task = kSystemTasks + i * kTaskSize;
        // From here on, no other thread may change the list
        Call(ctx, base, __imp__RtlEnterCriticalSection, kTasksLock);
        Exchange(base, kTasksLockOwner, TlsSlot(ctx, tls::kThreadIndex));
        Add(base, kTasksLockDepth, 1);
        if (const uint32_t record = Load32(task + kRecord); record != 0 && Load16(record + kState) == kRuns)
            Call(ctx, base, async_task_wait, task);
        Add(base, kTasksLockDepth, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kTasksLock);
    }
    return ctx.r3.u32;
})

// Gives out a piece of the memory for films, and looks how much memory the console has left. When no piece is in use any more, it begins
// at the front again.
//   In:  r3 size: how many bytes
//   Out: r3 = where the piece is, or 0
// (name unconfirmed)
H3_REPLACE_INT(8220F328, movie_memory_take, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kMostPieces = 16, kGap = 0x30000, kStatusSize = 32, kFreeMemory = 12;
    // The console's description of its memory: {how large this description is, .., +12 how many bytes are free, ..}
    const uint32_t status = frame.Address(0);
    SetToZero(status, kStatusSize);
    Store32(status, kStatusSize);
    Call(ctx, base, GlobalMemoryStatus, status);
    Store32(kMemoryLeft, Load32(status + kFreeMemory));

    uint32_t count = Load32(kMoviePieceCount);
    const auto AreAllFree = [&] {
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (Load32(vars::kMoviePieces + i * 4) != 0)
                return false;
        return true;
    };
    if (int32_t(count) > 0 && AreAllFree())
    {
        count = 0;
        Store32(kMoviePieceCount, 0);
        Store32(kMovieUsed, 0);
    }
    // Is there room for one more?
    const uint32_t used = Load32(kMovieUsed), end = used + size, memory = Load32(kMovieMemory);
    if (Load32(kMovieSize) < end || int32_t(count) >= int32_t(kMostPieces) || memory == 0)
        return 0;
    // It fits: clear it and note it
    const uint32_t piece = memory + used;
    Store32(kMovieUsed, end);
    Call(ctx, base, memory_fill, piece, 0u, size);
    Store32(vars::kMoviePieces + count * 4, piece);
    Store32(kMoviePieceCount, count + 1);
    Call(ctx, base, memory_note_free_space);
    // Leave a gap behind it, if there is still so much
    const uint32_t usedNow = Load32(kMovieUsed) + kGap;
    Store32(kMovieUsed, usedNow);
    if (const uint32_t all = Load32(kMovieSize); int32_t(usedNow) > int32_t(all))
        Store32(kMovieUsed, all);
    return piece;
})

// Begins to send a file, such as a picture or a film, to the server of the makers of the game: opens the file, puts together who sends
// it and what, and shows a window with how far it is.
//   In:  r3 upload: the state of the sending, see namespace upload
//        r4 user: who sends it
//        r5 file: the number of the file in the list of all stored ones
//        r6 reference: where it is
//   Out: r3 = 1 when it has begun
// (name unconfirmed)
H3_REPLACE_INT(82210E78, file_upload_begin, {
    const uint32_t user = ctx.r4.u32, file = ctx.r5.u32, reference = ctx.r6.u32;
    GuestFrame frame(ctx, base, 1616);
    namespace state = upload;
    constexpr uint32_t kUserSize = 2512, kUserFilesSize = 672, kAccountSize = 392, kMostAccounts = 4;
    constexpr uint32_t kReadQuietly = 17, kFileNamePart = 4;
    // Texts of the game: "/gameapi/FilesUploadBlind.ashx", "%s.blf", "application/x-halo3sharedfile", "userID: "%016I64x"", "gameID: "%d""
    constexpr uint32_t kServerPath = 0x82045414, kNameFormat = 0x8203E2B4, kSharedFileKind = 0x8203E2BC, kUserLine = 0x8203E2DC,
        kGameLine = 0x8203E2F4;
    const uint32_t upload = ctx.r3.u32, userAt = user * kUserSize + kConsoleUsers;
    // Not while another one is on its way, and only for somebody who is here and has an account at the online service
    if (Load32(upload + state::kIsSending) != 0 || !True(Call(ctx, base, console_is_online)))
        return 0;
    Store32(upload + state::kUser, user);
    if (!True(Call(ctx, base, user_is_present, userAt)))
        return 0;
    const uint32_t files = uint32_t(int32_t(userAt - kConsoleUsers) / int32_t(kUserSize)) * kUserFilesSize + kStoredFiles;
    if (!True(Call(ctx, base, allocation_is_live, files)) || !True(Call(ctx, base, user_account_can_go_online, userAt)))
        return 0;
    // Hold the file, and see whether it can be read
    const uint32_t place = upload + state::kPlace;
    Store32(upload + state::kFile, file);
    Call(ctx, base, memory_copy, place, reference, state::kPlaceSize);
    if (!True(Call(ctx, base, content_file_open, files, file, 1u)) || !True(Call(ctx, base, file_open, place, kReadQuietly, frame.Address(0))))
        return 0;

    const uint32_t name = frame.Address(16), ownName = frame.Address(272), lines = frame.Address(528);
    Store8(name, 0);
    Store8(lines, 0);
    // Where it goes
    const uint32_t address = upload + state::kAddress;
    Call(ctx, base, text_print_256, address, kServerPath);
    Store32(address + 260, 0);
    Store32(address + 256, 2);
    Store32(address + 268, 1);
    // What is sent: the whole file, under its own name
    Call(ctx, base, file_reference_get_path, place, kFileNamePart, ownName);
    Call(ctx, base, text_print_256, name, kNameFormat, ownName);
    const uint32_t connection = upload + state::kConnection;
    Call(ctx, base, wanted_file_end, connection);
    Call(ctx, base, http_stream_set_file, upload, place);
    Call(ctx, base, csstrncpy, upload + state::kName, name, state::kNameLetters);
    Store8(upload + state::kName + state::kNameLetters - 1, 0);
    Call(ctx, base, csstrncpy, upload + state::kContentKind, kSharedFileKind, state::kContentLetters);
    Store8(upload + state::kContentKind + state::kContentLetters - 1, 0);
    Call(ctx, base, memory_copy, connection + state::kRequestCopy, upload, state::kRequestSize);
    Store8(connection + state::kHasRequest, 1);
    // Two lines for the head of the request: which account sends it, and a 0
    const uint32_t account = Load16(userAt + 2);
    const uint64_t accountNumber = account < kMostAccounts ? Load64(kOwnUserAccounts + account * kAccountSize) : 0;
    Call(ctx, base, text_append_print_1024, lines, kUserLine, h3::native::Whole{accountNumber});
    Call(ctx, base, text_append_print_1024, lines, kGameLine, 0u);
    Call(ctx, base, text_1024_set, connection, lines);
    Call(ctx, base, file_upload_show_window, upload);
    Store32(upload + state::kIsSending, 1);
    return 1;
})

// Opens the window that shows how far the sending of a file is. If there is one already, it is closed first.
//   In:  r3 upload: the state of the sending, see namespace upload
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822111A8, file_upload_show_window, {
    GuestFrame frame(ctx, base, 16);
    namespace state = upload;
    constexpr uint32_t kAnyUser = 4, kWindowSize = 76, kFunctions = 0x8204E4CC;
    const uint32_t upload = ctx.r3.u32;
    const auto NoteTime = [&] {
        const uint32_t now = Load32(kMenuTime);
        Barrier();
        return now;
    };
    Call(ctx, base, file_upload_close_window, upload);
    // It is still to be seen while it goes away: that will do
    if (const uint32_t openOne = Call(ctx, base, slot_list_find_last, kMenus, kAnyUser, menu::kInProgressMini); openOne != 0)
    {
        const uint32_t last = Call(ctx, base, widget_set_alternative_look, openOne, 1u);
        Store32(upload + state::kShownAt, NoteTime());
        return last;
    }
    // Without memory for it there is no window
    const uint32_t window = Call(ctx, base, menu_memory_allocate, kWindowSize);
    if (window == 0)
        return 0;
    Call(ctx, base, progress_request_construct, window, menu::kInProgressMini, Load32(upload + state::kUser), 0u, menu::kBlindUploadTitle,
        menu::kBlindUploadMessage);
    // It is a special form of the usual window, with functions of its own
    Store8(window + 72, 0);
    Store32(window, kFunctions);
    const uint32_t last = Call(ctx, base, menu_message_post, window);
    const uint32_t now = NoteTime();
    Store8(upload + state::kWindowIsOpen, 1);
    Store32(upload + state::kShownAt, now);
    return last;
})

// Gives a player one of the gold skulls that they have found: notes it in their profile and unlocks the achievement for it. Nothing happens
// while a film is played.
//   In:  r3 unit: the unit of the player
//        r4 skull: which of the 9 skulls
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82217890, campaign_metagame_award_primary_skull, {
    const uint32_t unit = ctx.r3.u32, skull = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kUnitKinds = 0x1003;  // characters, vehicles and giants, one bit for each kind of object
    constexpr uint32_t kPlayer = 380, kMostSkulls = 9, kFirstAchievement = 22, kUserSize = 2512;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm) || unit == kNone || (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kUnitKinds) == 0)
        return isFilm;
    // Who is it, and at which controller of this console?
    const uint32_t playerHandle = Load32(Data(ctx, unit) + kPlayer);
    if (playerHandle == kNone)
        return isFilm;
    const uint32_t controller = Load32(((playerHandle & 0xFFFF) + 13) * 4 + TlsSlot(ctx, tls::kPlayerMappingGlobals));
    if (controller == kNone)
        return isFilm;
    const uint32_t userOffset = controller * kUserSize, found = Load32(kUserGoldSkulls + userOffset);
    if (int16_t(skull) < 0 || int16_t(skull) >= int16_t(kMostSkulls))
        return isFilm;
    // A new one? Then the profile has to be written
    if (const uint32_t now = found | ShiftBit(Signed16(skull)); now != found)
    {
        Call(ctx, base, user_settings_note_change, userOffset + kUserSettingsKept, 1u);
        Store32(kUserGoldSkulls + userOffset, now);
    }
    // Each skull has an achievement of its own; their numbers follow each other
    const uint32_t achievements = frame.Address(0);
    for (uint32_t i = 0; i < kMostSkulls; ++i)
        Store32(achievements + i * 4, kFirstAchievement + i);
    return Call(ctx, base, user_unlock_achievement, controller, Load32(achievements + Signed16(skull) * 4), 0u);
})

// Adds up the points of a mission of the campaign for each player, once at its end: counts what they have killed and their medals, and
// multiplies the points with a factor for the time.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82218DA8, campaign_metagame_add_up, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The state: four players, 1,008 bytes each, then {+9260 bits: 4 it is added up, +9264 the factor for the time, +9268 the points of all}
    constexpr uint32_t kPlayers = 4, kPlayerSize = 1008, kBits = 9260, kTimeFactor = 9264, kAllPoints = 9268, kIsAddedUp = 4;
    // In a player: {.., +116 points for something extra, +124 points, .., +128 how often each kind of enemy was killed in each of 8 ways, .., +1024
    // the
    // medals, .., +1080 the kills for each way (2 bytes each), +1096 all kills, +1100 all medals, +1104 (byte) it is added up, +1108 the result}
    constexpr uint32_t kExtra = 116, kPoints = 124, kKills = 128, kMedals = 1024, kKillsByWay = 1080, kAllKills = 1096, kAllMedals = 1100,
        kIsDone = 1104, kResult = 1108;
    constexpr uint32_t kEnemyKinds = 28, kWays = 8, kMedalKinds = 8, kUncountedMedal = 2;
    constexpr uint32_t kTotalsPoints = 28, kTotalsSize = 24;  // in what was noted before this mission: the points of each player
    const uint32_t state = TlsSlot(ctx, tls::kCampaignScore);
    if ((Load32(state + kBits) & kIsAddedUp) != 0)
        return ctx.r3.u32;
    // The faster the mission was finished, the larger the factor
    Call(ctx, base, level_get_value_for_time, Load32(kCampaignTotalPoints), frame.Address(0));
    StoreFloat(state + kTimeFactor, ctx.f1.f64);
    double sum = Real(kZero);
    for (uint32_t i = 0; i < kPlayers; ++i)
    {
        const uint32_t player = state + i * kPlayerSize;
        uint32_t allKills = 0, medals = 0;
        for (uint32_t way = 0; way < kWays; ++way)
        {
            uint32_t kills = 0;
            for (uint32_t kind = 0; kind < kEnemyKinds; ++kind)
                kills = Signed16(kills + Load32(player + kKills + (kind * kWays + way) * 4));
            Store16(player + kKillsByWay + way * 2, kills);
            allKills = Signed16(allKills + kills);
        }
        Store8(player + kIsDone, 1);
        Store32(player + kAllKills, allKills);
        // One of the 8 numbers doesn't count
        for (uint32_t medal = 0; medal < kMedalKinds; ++medal)
            if (medal != kUncountedMedal)
                medals = Signed16(medals + Load32(player + kMedals + medal * 4));
        Store32(player + kAllMedals, medals);
        // Only what they have earned in this mission is multiplied. (The original leaves these numbers on the stack)
        const uint32_t points = Load32(player + kPoints) - Load32(kCampaignTotalPoints + kTotalsPoints + i * kTotalsSize) + Load32(player + kExtra);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(points))));
        const uint32_t result = ToWhole(Single(ToReal(points) * Real(state + kTimeFactor)));
        Store32(frame.Address(0), result);
        Store32(player + kResult, result);
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(result))));
        sum = Single(ToReal(result) + sum);
    }
    StoreFloat(state + kAllPoints, sum);
    Store32(state + kBits, Load32(state + kBits) | kIsAddedUp);
    return Call(ctx, base, campaign_check_score_achievements);
})

// Writes a memory dump after a crash: the numbers in the processor, the kind of error, and the pieces of memory that are worth looking at. A
// debugger can read it.
//   In:  r3 kinds: what goes into it, bits: 1 (what it means isn't known), 2 without the memory of the game, 4 shows how far it is
//        r4 path: the name of the file
//        r6 crash: the copy of what the processor held: {.., +4 which thread, +8 its registers, .., +2632 the kind of error, +2636 its bits, +2640
//        where, +2644 how many more numbers about it, +2648 those}
//   Out: r3 = kNone
// (name unconfirmed)
H3_REPLACE_INT(822197D0, crash_dump_write, {
    const uint32_t kinds = ctx.r3.u32, path = ctx.r4.u32, crash = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 864);
    constexpr uint32_t kWithoutMemory = 2, kShowsProgress = 4, kUsualKinds = 5;
    constexpr uint32_t kThread = 4, kRegisters = 8, kErrorKind = 2632, kErrorBits = 2636, kErrorPlace = 2640, kMoreCount = 2644, kMoreNumbers = 2648;
    // The functions that name pieces of memory: crash_dump_get_game_state, shared_memory_get_rest, crash_dump_get_loader_memory,
    // cache_file_get_memory
    constexpr uint32_t kPieceFunctions[] = {0x82219A80, 0x82219B30, 0x82219B68, 0x82219BC0};
    constexpr uint32_t kProgressFunction = 0x82219C38;  // crash_dump_show_progress
    constexpr uint32_t kHelperFunctions = 0x82001D70, kEndedHelperFunctions = 0x8203E3C0;
    // What this function has on its stack
    const uint32_t piece = frame.Address(0), whatHappened = frame.Address(8), threadAndError = frame.Address(16), functions = frame.Address(32);
    const uint32_t helper = frame.Address(48), error = frame.Address(80), writer = frame.Address(160);
    // What writes the file: {.., +12 a helper, +16 with the memory of the game, +20 0, +24 whom to tell how far it is, +28 eight threads, 12 bytes
    // each, +124 up to 64 pieces of memory: {where, how many bytes}, .., +644 how many pieces}
    constexpr uint32_t kHelper = 12, kHasMemory = 16, kTells = 24, kThreads = 28, kPieces = 124, kPieceCount = 644, kMostPieces = 64;
    SetToZero(writer, 16);
    SetToZero(writer + kThreads, kPieceCount + 4 - kThreads);
    Store32(threadAndError + 4, 0);
    Store32(whatHappened + 4, 0);
    Call(ctx, base, memory_fill, error + 4, 0u, 76u);
    const uint32_t parts = Load8(kCrashReportsAreFull) != 0 ? kUsualKinds : kinds;
    const bool hasMemory = (parts & kWithoutMemory) == 0;
    for (uint32_t i = 0; i < 4; ++i)
        Store32(functions + i * 4, kPieceFunctions[i]);
    if (!hasMemory && Load8(kMayUseFileMemory) != 0)
        Store8(kMayUseFileMemory, 0);

    // What has happened, in the form that the console uses: {the kind, its bits, 0, where, how many more numbers, up to 15 of them}
    const uint32_t moreCount = Load32(crash + kMoreCount);
    Store32(threadAndError, whatHappened);
    Store32(error + 12, Load32(crash + kErrorPlace));
    Store32(error + 16, moreCount);
    Store32(whatHappened + 4, crash + kRegisters);
    Store32(error, Load32(crash + kErrorKind));
    Store32(whatHappened, error);
    Store32(error + 4, Load32(crash + kErrorBits));
    if (moreCount != 0 && moreCount * 4 <= 60)
        Call(ctx, base, memory_copy, error + 20, crash + kMoreNumbers, moreCount * 4);
    Store32(writer + 20, 0);
    Store32(writer + kTells, (parts & kShowsProgress) != 0 ? kProgressFunction : 0);
    Store32(threadAndError + 4, Load32(crash + kThread));
    Store32(writer + kHasMemory, hasMemory ? 1 : 0);
    // Ask the four functions for pieces of memory
    if (hasMemory)
        for (uint32_t i = 0; i < 4; ++i)
        {
            Store32(piece, 0);
            const uint32_t getPiece = Load32(functions + i * 4);
            Store32(piece + 4, 0);
            if (!True(CallIndirect(ctx, base, getPiece, piece)) || Load32(piece) == 0 || Load32(piece + 4) == 0)
                continue;
            if (const uint32_t count = Load32(writer + kPieceCount); int32_t(count) < int32_t(kMostPieces))
            {
                Store64(writer + kPieces + count * 8, Load64(piece));
                Store32(writer + kPieceCount, Load32(writer + kPieceCount) + 1);
            }
        }

    // The time is only looked at, perhaps for a message about how long this takes that the finished game doesn't have
    const auto LookAtTime = [&] {
        if (Call(ctx, base, QueryPerformanceCounter, functions) == 0)
            Call(ctx, base, system_milliseconds);
    };
    LookAtTime();
    const uint32_t held = Call(ctx, base, graphics_chip_take);
    Store32(helper, kHelperFunctions);
    Store32(writer + kHelper, helper);
    Call(ctx, base, crash_file_write, writer, path, threadAndError);
    Store32(writer + kHelper, 0);
    Store32(helper, kEndedHelperFunctions);
    LookAtTime();
    Call(ctx, base, graphics_chip_release, held);
    return kNone;
})

// Tells the memory dump where the state of the game lies: 15.9 MB.
//   In:  r3 out: gets where it begins and how long it is
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82219A80, crash_dump_get_game_state, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t heldState = Call(ctx, base, graphics_chip_take);
    Store32(frame.Address(0), heldState);
    Store32(out + 4, 0xFE0000);
    Store32(out, Load32(kGameMemory));
    // Let go of it: this piece of the function finds the held state through r12, the end of our stack frame
    ctx.r12.u64 = frame.Address(32);
    Call(ctx, base, crash_dump_get_game_state_end);
    return 1;
})

// Tells the memory dump which memory the loader of level data uses.
//   In:  r3 out: gets where it begins and how long it is
//   Out: r3 = 1 when there is a loader
// (name unconfirmed)
H3_REPLACE_INT(82219B68, crash_dump_get_loader_memory, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kMemory = 176300;
    // Between two levels there is none
    const uint32_t loader = Load32(kDataLoader);
    if (loader == 0)
        return 0;
    const uint64_t range = Load64(loader + kMemory);
    Store32(out, uint32_t(range >> 32));
    Store32(out + 4, uint32_t(range));
    return 1;
})

// Shows on the screen how far the writing of the memory dump is.
//   In:  f1 share: how far it is
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82219C38, crash_dump_show_progress, {
    const double share = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 24624);
    constexpr uint32_t kProgressFormat = 0x8203E3A0;  // "writing report... %.2f"
    constexpr uint32_t kApology = 0x8203B488;         // "Oops, something bad happened!  Visit http://www.bungie.net for more .."
    constexpr uint32_t kTextSize = 0x6000;
    const uint32_t line = frame.Address(0), text = frame.Address(32);
    Store8(line, 0);
    Call(ctx, base, sprintf_30, line, kProgressFormat, h3::native::Whole{std::bit_cast<uint64_t>(double(share))});
    Store8(text, 0);
    Call(ctx, base, text_append, text, line, kTextSize);
    Call(ctx, base, time_get_seconds, 0u);  // the time isn't used
    Call(ctx, base, text_append, text, kApology, kTextSize);
    return Call(ctx, base, crash_show_text, text);
})

// Writes a text with numbers, as printf does, into a place of 30 letters.
//   In:  r3 out: gets the text
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(82219CC0, sprintf_30, {
    const uint32_t out = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, out, 29u, format, moreArguments);
    Store8(out + 29, 0);
    return out;
})

// Tells where the file for the memory dump is.
//   In:  r4 out: gets the description of the file
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8221A4B8, crash_dump_get_file, {
    const uint32_t out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    constexpr uint32_t kFormat = 0x8203AF48, kDumpName = 0x8203CFF8;  // "%s%s%s" and "minidump.sdmp"
    const uint32_t drive = frame.Address(0), folder = frame.Address(32), path = frame.Address(64);
    Call(ctx, base, crash_report_get_folder, drive);
    Call(ctx, base, sprintf_path, path, kFormat, drive, folder, kDumpName);
    Call(ctx, base, file_reference_make, out, path, 0u);
    return 1;
})

// Opens a file whose bytes are tested while they are read, and notes it in a list. When it can't be opened, the program ends.
//   In:  r4 index: its place in the list
//        r6 path: its name
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8221A688, checked_file_open, {
    const uint32_t index = ctx.r4.u32, path = ctx.r6.u32;
    GuestFrame frame(ctx, base, 832);
    constexpr uint32_t kFileMark = 0x66696C6F, kLetters = 256;                // "filo" begins each description of a file
    constexpr uint32_t kErrorText = 0x8203E444;                               // "failed to open '%s', GetLastError()==%d"
    constexpr uint32_t kOpenBits = 0x8275DEB4, kOpenFiles = 0x8275DEB8;       // the list: a bit for each place, {the file, how much is read, ..}
    constexpr uint32_t kRead = 0x80000000, kOthersMayUseIt = 3, kMustExist = 3, kDirectAndLater = 0x70000000;  // how it is opened
    const uint32_t file = frame.Address(0), fullPath = frame.Address(272), message = frame.Address(528);
    // Describe the file: {the mark, .., +6 (2 bytes) where, +8 the path, .., +264 the open file or kNone}
    Call(ctx, base, memory_fill, file, 0u, 272u);
    Store32(file, kFileMark);
    Store16(file + 6, kNone);
    Store32(file + 264, kNone);
    Call(ctx, base, file_reference_set_name, file, path);
    const uint32_t where = Load16(file + 6);
    Store8(fullPath, 0);
    Call(ctx, base, path_make_full, where, file + 8, fullPath, kLetters);
    // Open it for reading in the background, without the memory that the console keeps for its drives
    const uint32_t opened = Call(ctx, base, CreateFileA, fullPath, kRead, kOthersMayUseIt, 0u, kMustExist, kDirectAndLater);
    if (opened == kNone)
    {
        Store8(message, 0);
        const uint32_t error = Call(ctx, base, get_last_error_thunk);
        Call(ctx, base, text_print_256, message, kErrorText, fullPath, error);
        return Call(ctx, base, game_stop_for_bad_disc);
    }
    // The console tells in this queue when something was read, and names the place in the list
    Call(ctx, base, CreateIoCompletionPort, opened, Load32(kFileQueue), index);
    const uint32_t entry = kOpenFiles + index * 12, word = kOpenBits + uint32_t(int32_t(index) >> 5) * 4;
    Store32(entry, opened);
    Store32(entry + 4, 0);
    Store32(word, ShiftBit(index & 31) | Load32(word));
    return 1;
})

// Begins to read a piece of a file into memory: works out how large it is and where it goes, and starts the reading.
//   In:  r3 the reader
//        r4 the file
//        r5 notes: who is told about it, may be 0
//        r6 piece: what is to be read
//        r7 done: how many bytes were read before
//        r8 most: at most so many
//        r9 memory: where it goes, or 0 for the place in the piece
//        r10 size: gets how many are read
//   Out: r3 = 1 when it has begun
// (name unconfirmed)
H3_REPLACE_INT(8221A850, loader_read_piece_begin, {
    const uint32_t stackArgument84 = Load32(ctx.r1.u32 + 84);
    const uint32_t reader = ctx.r3.u32, file = ctx.r4.u32, notes = ctx.r5.u32, piece = ctx.r6.u32, done = ctx.r7.u32, most = ctx.r8.u32;
    const uint32_t memory = ctx.r9.u32, size = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // A copy of the piece, moved on by what is already done
    Copy(frame.Address(16), piece, 56);
    Store32(frame.Address(32), Load32(frame.Address(32)) + done);
    uint32_t target = 0;
    if (memory == 0)
    {
        const uint32_t room = Load32(piece + 4);
        const uint32_t roomLeft = room - done;
        const uint32_t roomHere = most <= roomLeft ? most : roomLeft;
        const uint64_t range = Load64(piece);
        Store32(frame.Address(4), roomHere);
        Store64(frame.Address(8), range);
        Store32(frame.Address(0), Load32(frame.Address(8)) + done);
        target = frame.Address(0);
    }
    else
    {
        // Where it goes: a place that was given, or the one that belongs to the piece
        target = memory;
    }
    // At most so much at once
    const uint32_t wanted = Load32(piece + 20);
    Store64(frame.Address(16), Load64(target));
    const uint32_t left = wanted - done;
    const uint32_t toRead = most <= left ? most : left;
    Store32(frame.Address(36), toRead);
    if (memory != 0)
        Store32(size, toRead);
    // Begin to read
    Copy(frame.Address(80), frame.Address(16), 56);
    const uint32_t hasBegun = Call(ctx, base, map_reader_begin_piece, reader, file, frame.Address(80), stackArgument84);
    // Tell how much is on its way, or that nothing is
    if (notes != 0)
        CallMethod(ctx, base, notes, 12, toRead, 1u);
    if (!True(hasBegun) && notes != 0)
        CallMethod(ctx, base, notes, 12, 0u, 0u);
    return hasBegun;
})

// Reads a piece of a file and waits until it is there.
//   In:  r3 the reader
//        r4 the file
//        r5 notes: who is told about it, may be 0
//        r6 piece: what is to be read
//        r7 done: how many bytes were read before
//        on the stack: where all bytes that were read are counted
//   Out: r3 = 0 when it worked, 2 when not, 5 when it couldn't even begin
// (name unconfirmed)
H3_REPLACE_INT(8221A998, loader_read_piece_now, {
    constexpr uint32_t kMostBytes = 0x20000000, kGetProgress = 12, kBlockSize = 4096;
    enum Result : uint32_t { kGood = 0, kReadFailed = 2, kNotBegun = 5 };
    enum State : uint32_t { kHasWorked = 1, kIsReading = 2 };
    const uint32_t allBytes = Load32(ctx.r1.u32 + 84), reader = ctx.r3.u32, file = ctx.r4.u32, notes = ctx.r5.u32, piece = ctx.r6.u32,
        done = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    // The reading: {.., +20 how many bytes came, +24 how far it is}. It is handed over on the stack
    const uint32_t reading = frame.Address(16), size = reading + 20, state = reading + 24;
    Store32(frame.Address(4), reading);
    Store32(state, 0);
    if (!True(Call(ctx, base, loader_read_piece_begin, reader, file, notes, piece, done, kMostBytes, 0u, 0u)))
        return kNotBegun;
    while (Answer(state) == kIsReading)
    {
        // See what the console has read meanwhile
        Call(ctx, base, io_queue_update, reader, 0u);
        if (notes != 0)
            CallMethod(ctx, base, notes, kGetProgress, 0u, 1u);
    }
    const uint32_t end = Answer(state);
    // Without somebody who is told, whole blocks are counted
    const uint32_t bytes = notes != 0 ? Load32(size) : (Load32(size) + kBlockSize - 1) & ~(kBlockSize - 1);
    Store32(allBytes, bytes + Load32(allBytes));
    return end == kHasWorked ? kGood : kReadFailed;
})

// Begins to read one of the parts of a piece of level data.
//   In:  r3 source: what is read
//        r5 done: how many bytes were read before
//        r6 size: gets how many are read
//        r7 part: which part
//   Out: r3 = 1 when it has begun
// (name unconfirmed)
H3_REPLACE_INT(8221AAA8, loader_piece_read_begin_part, {
    const uint32_t source = ctx.r3.u32, done = ctx.r5.u32, size = ctx.r6.u32, part = ctx.r7.u32;
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t target = ctx.r4.u64;
    GuestFrame frame(ctx, base, 48);
    Store64(callersPlace + 24, target);
    const uint32_t file = Load32(source + 68);
    const uint32_t reader = Load32(source + 64);
    const uint32_t notes = Load32(source + 72);
    const uint32_t piece = Load32(source + 76);
    const uint32_t room = Load32(callersPlace + 28);
    Store32(frame.Address(4), part * 28 + source + 4);
    const uint32_t hasBegun = Call(ctx, base, loader_read_piece_begin, reader, file, notes, piece, done, room, callersPlace + 24, size);
    if (!True(hasBegun))
        return hasBegun;
    const uint32_t allBytes = Load32(source + 80);
    Store32(allBytes, Load32(allBytes) + Load32(size));
    // This part is on its way now
    Store32(source + 60, ShiftBit(part) | Load32(source + 60));
    return hasBegun;
})

// Looks whether a part of a piece of level data has come.
//   In:  r3 source: what is read: {.., +4 its parts, 28 bytes each: {.., +20 how many bytes came, +24 how far it is}, +60 bits: which are asked for}
//        r4 part: which part
//        r5 size: gets how many bytes came
//        r6 isGood: gets whether it worked
//   Out: r3 = 1 when it is over
// (name unconfirmed)
H3_REPLACE_INT(8221AB38, loader_piece_read_is_over, {
    const uint32_t source = ctx.r3.u32, part = ctx.r4.u32, size = ctx.r5.u32, isGood = ctx.r6.u32;
    constexpr uint32_t kParts = 4, kPartSize = 28, kAsked = 60;
    enum State : uint32_t { kHasWorked = 1, kIsReading = 2 };
    // Nobody has asked for this part
    if ((ShiftBit(part) & Load32(source + kAsked)) == 0)
        return 0;
    const uint32_t reading = source + kParts + part * kPartSize, state = reading + 24;
    if (Answer(state) == kIsReading)
        return 0;
    // It is over, but has it worked?
    const bool hasWorked = Answer(state) == kHasWorked;
    if (hasWorked)
        Store32(size, Load32(reading + 20));
    Store8(isGood, hasWorked ? 1 : 0);
    return 1;
})

// Reads all blocks of a list, one after the other. Those that are packed are unpacked while the next part is being read, so that no time
// is lost.
//   In:  r3 the reader
//        r4 the file
//        r5 unpacker: gives the place for a packed block (function 0), and hears when it is there (function 4)
//        r6 list: which blocks (functions: 0 begins, 4 gives the next one, 8 hears how it went)
//        r7 fifth: some memory to work with: {how much, where}, both in one register
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221ABB8, loader_read_blocks, {
    const uint32_t reader = ctx.r3.u32, file = ctx.r4.u32, unpacker = ctx.r5.u32, list = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    constexpr uint32_t kBegin = 0, kNext = 4, kTell = 8, kBlockIsThere = 4;
    enum Result : uint32_t { kGood = 0, kIsBroken = 3, kIsForged = 4, kNotBegun = 5 };
    constexpr uint32_t kSourceFunctions = 0x8203E46C, kPieceBits = 29;  // pieces of 512 MB
    const h3::native::Whole fifth{ctx.r7.u64};
    const uint32_t bytesRead = frame.Address(16), number = frame.Address(20), room = frame.Address(24);
    // The block: {two words about where it goes, +8 its place, two words, +20 how large it is in the file, +24 how large when it is unpacked, +28 how
    // it
    // is packed, or kNone, +32 (byte) its bytes are checked, +33 the checksum}
    const uint32_t block = frame.Address(32), size = block + 20, packing = block + 28, isChecked = block + 32, checksum = block + 33;
    // What the unpacking reads from: {functions, +4 two parts, 28 bytes each, .., +60 bits: which are asked for, +64 reader, file, list, block,
    // counter}
    const uint32_t source = frame.Address(96);
    // The unpacking: {.., +140 (byte) all is there, +141 (byte) it has failed}
    const uint32_t work = frame.Address(192), isDone = work + 140, hasFailed = work + 141;
    CallMethod(ctx, base, list, kBegin, file, unpacker, list, fifth);
    Store32(bytesRead, 0);
    Store32(block, 0);
    Store32(block + 4, 0);

    // Reads a block that isn't packed. Gives how the last piece went
    const auto Read = [&]() -> uint32_t {
        uint32_t result = kNotBegun;
        const uint32_t pieces = (Load32(size) + (1u << kPieceBits) - 1) >> kPieceBits;
        for (uint32_t i = 0; i < pieces; ++i)
        {
            Store32(frame.Address(4), bytesRead);
            result = Call(ctx, base, loader_read_piece_now, reader, file, list, block, i << kPieceBits);
        }
        return result;
    };
    // Reads a packed block and unpacks it
    const auto ReadAndUnpack = [&]() -> uint32_t {
        Store32(room, Load32(block));
        Store32(room + 4, Load32(block + 24));
        const uint32_t memory = CallMethod(ctx, base, unpacker, kBegin, h3::native::Whole{Load64(block + 8)}, Load32(packing),
            h3::native::Whole{Load64(room)});
        // Nothing is on its way yet
        Store32(source, kSourceFunctions);
        Store32(source + 28, 0);
        Store32(source + 56, 0);
        const uint32_t mustCheck = Load8(isChecked), packedSize = Load32(size);
        Store32(source + 64, reader);
        Store32(source + 68, file);
        Store32(source + 72, list);
        Store32(source + 76, block);
        Store32(source + 60, 0);
        Store32(source + 80, bytesRead);
        Call(ctx, base, slot_table_initialize, work, packedSize, fifth, memory, mustCheck);
        // Read and unpack in turns until all is done or something went wrong
        while (Load8(hasFailed) == 0 && Load8(isDone) == 0)
        {
            Call(ctx, base, packed_file_read_pieces, work, source);
            if (Load8(hasFailed) == 0 && Load8(isDone) == 0)
                Call(ctx, base, packed_file_write_piece, work);
            // Then wait for what is still being read
            if (Load8(hasFailed) != 0)
                Call(ctx, base, packed_file_wait_all, work, source);
        }
        uint32_t result = kIsBroken;
        if (Load8(isDone) != 0)
            result = Load8(isChecked) == 0 || True(Call(ctx, base, content_check_signature, work, checksum)) ? kGood : kIsForged;
        CallMethod(ctx, base, unpacker, kBlockIsThere, h3::native::Whole{Load64(block + 8)}, Load32(packing), memory);
        return result;
    };
    while (True(CallMethod(ctx, base, list, kNext, block, number)))
    {
        const uint32_t result = Load32(packing) == kNone ? Read() : ReadAndUnpack();
        CallMethod(ctx, base, list, kTell, Load32(number), result);
    }
    return ctx.r3.u32;
})

// Tells how many blocks of 4,096 bytes a page of level data takes. The number of the page says in which of three lists it is: the one
// of the level, that of loaded pieces, or that of the menu.
//   In:  r3 lists: the three lists
//        r4 page: the number of the page
//   Out: r3 = how many blocks, 0 when there is no such page
// (name unconfirmed)
H3_REPLACE_INT(8221C168, page_get_size_in_blocks, {
    const uint32_t lists = ctx.r3.u32, page = ctx.r4.u32;
    constexpr uint32_t kPageSize = 88;
    // How large it is stands in the page's description as a number of 6 bytes: the upper 2 at +4, the lower 4 at +8
    const auto Blocks = [&](uint32_t pages, uint32_t index) -> uint32_t {
        const uint32_t entry = pages + (index & 0xFFFF) * kPageSize;
        return uint32_t(Load16(entry + 4)) << 20 | Load32(entry + 8) >> 12;
    };
    const uint32_t number = page & 0xFFFF, first = Load32(lists), firstCount = Load32(first + 8);
    if (int32_t(number) < int32_t(firstCount))
        return Blocks(Load32(first + 12), number);
    // The other two are held by somebody: {.., +32 how many pages may be in it, .., +60 how many there are, .., +68 the pages}
    const auto HasPage = [&](uint32_t list, uint32_t index) { return int32_t(index) >= 0 && int32_t(index) < int32_t(Load32(list + 60)); };
    const uint32_t second = Load32(Load32(lists + 4));
    if (HasPage(second, number - firstCount))
        return Blocks(Load32(second + 68), page - firstCount);
    const uint32_t before = Load32(second + 32) + firstCount, third = Load32(Load32(lists + 8));
    return HasPage(third, number - before) ? Blocks(Load32(third + 68), page - before) : 0;
})

// Closes a signal, which lets only so many threads in at the same time: takes all of its places. So it waits until every other thread has
// left, and nobody can come in after that. It is opened again with signal_open_fully or signal_release_as_often_as_needed.
//   In:  r3 signal: {the lock or kNone, +4 the signal, +8 how many places it has}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221C5D8, signal_take_all_places, {
    const uint32_t signal = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLockSize = 36;
    if (const uint32_t lock = Load32(signal); lock != kNone)
        Call(ctx, base, lock_take, lock);
    // The lock is held meanwhile. Otherwise two threads could each take some of the places and wait for each other forever
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(signal + 8)); ++i)
        Call(ctx, base, wait_list_enter, Load32(signal + 4));
    const uint32_t lock = Load32(signal);
    if (lock == kNone)
        return ctx.r3.u32;
    Add(base, lock * kLockSize + kLockDepths, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock * kLockSize + kLockObjects);
})

// Prepares the loader for the data of a level when a level begins: nothing is asked for, nothing is on its way.
//   In:  r3 the loader
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221C6E8, resource_loader_begin_level, {
    const uint32_t loader = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kFreeJobs = 352, kFreeJobsToo = 448, kChangesSize = 736, kSignal = 716, kSignalToo = 888;
    constexpr uint32_t kWaiting = 800, kWaitingToo = 836, kListOfWaiting = 872, kListOfWaitingToo = 880, kMostWaiting = 9;
    // What most of these notes mean isn't known
    Store32(loader + 784, 0);
    Store8(loader + 770, 1);
    Store8(loader + 201, 1);
    Store8(loader + 204, 0);
    Store8(loader + kChangesSize, 0);
    // The first of two signals for the threads: its lock has the number 46, and it is number 3 of all signals
    Call(ctx, base, signal_open_fully, loader + kSignal, 46u, 3u);
    Call(ctx, base, free_list_initialize, loader + kFreeJobs);
    Call(ctx, base, free_list_initialize, loader + kFreeJobsToo);
    Store8(loader + 773, 1);
    Store8(loader + 776, 1);
    Store8(loader + 777, 0);
    Store8(loader + 778, 1);
    Store8(loader + 779, 0);
    Store32(loader + 780, 0);
    Call(ctx, base, signal_open_fully, loader + kSignalToo, 45u, 2u);
    // Two lists of 9 numbers each: {how many, where they are}. Empty both
    Store32(loader + kListOfWaiting, kMostWaiting);
    Store32(loader + kListOfWaiting + 4, loader + kWaiting);
    Store32(loader + kListOfWaitingToo, kMostWaiting);
    Store32(loader + kListOfWaitingToo + 4, loader + kWaitingToo);
    SetToZero(loader + kWaiting, kMostWaiting * 4);
    SetToZero(loader + kWaitingToo, kMostWaiting * 4);
    Store32(loader + 900, 0);
    return ctx.r3.u32;
})

// Puts the loader for the data of a level together when the game starts: the cache for what is read, the table of the pages, what decides
// which pages stay, and the lists.
//   In:  r3 the loader
//        r4 pageCount: how many pages there may be
//        r5 most: how many of them can be in memory
//        r7 control: a store that the control of the cache needs
//        r8 disc: what reads from the disc
//        r9 listener: a listener that hears about pages; kept
//        r10 store: a store that the cache needs
//        on the stack: two more listeners (+84, +92), what gives the memory (+100), where the pages are kept (+108)
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8221C7F0, resource_loader_initialize, {
    constexpr uint32_t kCache = 8, kStore = 72, kControl = 108, kResources = 208, kTables = 276, kJobs = 320, kUsers = 3;
    constexpr uint32_t kAddressTable = 0x8204163C, kPageTable = 0x820412F4;       // the functions of these two tables: how much memory they need ..
    constexpr uint32_t kPageTableName = 0x82041604, kTablesName = 0x8204161C;     // "page reference ranges", "tag resource inverse page table"
    const uint32_t listener1 = Load32(ctx.r1.u32 + 84), listener2 = Load32(ctx.r1.u32 + 92), allocator = Load32(ctx.r1.u32 + 100),
        pagesAt = Load32(ctx.r1.u32 + 108);
    const uint32_t loader = ctx.r3.u32, pageCount = ctx.r4.u32, most = ctx.r5.u32, control = ctx.r7.u32, disc = ctx.r8.u32, listener = ctx.r9.u32,
        store = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    Store32(loader + 788, allocator);
    // A list of loads that only has itself: it is empty
    Store32(loader, loader);
    Store32(loader + 4, loader);
    Call(ctx, base, stream_cache_initialize, loader + kCache, most, disc, 0u, store, loader, allocator, pagesAt);
    // Two tables in one piece of memory: {functions, +4 where its address is noted, +8 and so on: what its function needs}
    const uint32_t parts = frame.Address(8), addresses = frame.Address(16), pages = frame.Address(32), tables = loader + kTables;
    Store32(pages + 12, most);
    Store32(addresses, kAddressTable);
    Store32(tables, allocator);
    Store32(addresses + 8, pageCount * 2);
    Store32(pages, kPageTable);
    Store32(pages + 8, kPageTableName);
    Store32(addresses + 4, tables + 8);
    Store32(pages + 20, 1);
    Store32(parts, addresses);
    Store32(pages + 16, 8);
    Store32(parts + 4, pages);
    Store32(pages + 4, tables + 16);
    Call(ctx, base, layout_place_parts, allocator, h3::native::Whole{uint64_t(2) << 32 | parts}, kTablesName, tables + 4);
    // The table of the pages is empty
    const uint32_t table = Load32(tables + 16);
    Store16(tables + 22, 0);
    Store8(table + 41, 1);
    Call(ctx, base, piece_store_reset, table);
    Call(ctx, base, cache_control_initialize, loader + kControl, pageCount, loader + kStore, control, listener, allocator);
    // What most of these notes mean isn't known
    Store8(loader + 768, 0);
    Store8(loader + 769, 0);
    Store8(loader + 771, 0);
    Store8(loader + 772, 0);
    Store8(loader + 774, 1);
    Store8(loader + 775, 1);
    Store32(loader + 300, listener);
    Store32(loader + 304, listener1);
    Store32(loader + 308, listener2);
    Call(ctx, base, jobs_make_pages, loader + kJobs, pageCount, allocator);
    Call(ctx, base, resource_tables_make, loader + kResources, pageCount, most, kUsers, allocator);
    return 1;
})

// Lets go of the newest list of wishes for pages. When nobody uses it any more, it goes to the free ones.
//   In:  r3 the loader
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221CB40, resource_loader_drop_wish_list, {
    const uint32_t loader = ctx.r3.u32;
    constexpr uint32_t kNewest = 320, kUsers = 48, kNoteForFree = 52, kFreeLists = 496;
    Barrier();
    // Another thread can take it at the same time, so take it out and count in one step
    const uint32_t list = Exchange(base, loader + kNewest, 0u);
    if (list == 0 || Add(base, list + kUsers, -1) != 0)
        return loader;
    // Nobody uses it any more
    const uint32_t note = Load32(list + kNoteForFree);
    if (note == 0)
        return loader;
    Barrier();
    return Call(ctx, base, InterlockedPushEntrySList, loader + kFreeLists, note);
})

// Works out where on the screen a film has to be drawn, always in the middle, and draws it there. Either the film keeps its own size, or it
// fills the whole screen: then its shape stays as it is, and what doesn't fit is cut off at two of the edges.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220FD78, movie_draw_at_right_size, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kFillsScreen = 0x10, kWaitsForStart = 0x200;  // options of the film
    constexpr uint32_t kIsWide = 12;                                 // in the description of the television's picture
    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    const uint32_t options = Load32(kMovieOptions);
    if ((options & kWaitsForStart) != 0 && Load32(kMovieIsShown) != 0)
        return ctx.r3.u32;
    const double screenWidth = int16_t(Load32(kScreenWidth)), screenHeight = int16_t(Load32(kScreenHeight));
    const double movieWidth = ToReal(Load32(kMovieWidth)), movieHeight = ToReal(Load32(kMovieHeight));
    double width = movieWidth, height = movieHeight;
    if ((options & kFillsScreen) != 0)
    {
        Call(ctx, base, video_get_aspect_ratio);
        const double screenShape = ctx.f1.f64, movieShape = Single(movieWidth / movieHeight);
        width = screenWidth;
        height = screenHeight;
        // A wider film is cut off on the left and on the right, a narrower one at the top and at the bottom
        if (movieShape > screenShape)
            width = Single(Single(screenWidth / screenShape) * movieShape);
        else if (movieShape < screenShape)
            height = Single(Single(screenHeight / movieShape) * screenShape);
    }
    // A television that isn't wide makes the whole picture narrower, so make the film lower in the same way
    else if (Load32(Call(ctx, base, video_mode_get) + kIsWide) == 0)
        height = Single(movieHeight * Real(kThreeQuarters));
    // The four edges, first as whole numbers of 8 bytes each. That is only what the original leaves on the stack
    const double half = Real(kHalf);
    const uint32_t left = ToWhole(Single(Single(screenWidth - width) * half)), right = ToWhole(Single(Single(screenWidth + width) * half));
    const uint32_t top = ToWhole(Single(Single(screenHeight - height) * half)), bottom = ToWhole(Single(Single(screenHeight + height) * half));
    const uint32_t edges[] = {left, right, top, bottom};
    for (uint32_t i = 0; i < 4; ++i)
        Store64(frame.Address(8 + i * 8), uint64_t(int64_t(int32_t(edges[i]))));
    // The area: top, left, bottom, right, 2 bytes each
    const uint32_t area = frame.Address(0);
    Store16(area, top);
    Store16(area + 2, left);
    Store16(area + 4, bottom);
    Store16(area + 6, right);
    return Call(ctx, base, movie_draw_picture, area);
})
