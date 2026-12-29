// Functions that start and end the program, change the loaded parts of a level, read and write files in the background, and some for
// units.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "types/string_names.h"
#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <initializer_list>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080320, input_update);
H3_GAME_FUNCTION(82081638, lock_take_and_wait);
H3_GAME_FUNCTION(82081770, mutant_release);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82086D80, texture_describe_flat);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(820900C8, module_find);
H3_GAME_FUNCTION(82090108, module_find_section);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209C078, structure_cluster_get_portal_neighbors);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(820A55F0, tick_update_write);
H3_GAME_FUNCTION(820A6420, film_pack_step);
H3_GAME_FUNCTION(820A6508, film_write);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820B7348, actor_behavior_begin);
H3_GAME_FUNCTION(820D5310, game_dispose_from_old_structure_bsp);
H3_GAME_FUNCTION(820E3120, object_header_block_allocate);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(821109A0, objects_remove_forge_parts);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(82146AA8, device_get_measurement);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(8215FE58, resource_get_if_loaded);
H3_GAME_FUNCTION(82160D00, texture_describe_copy);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(82187780, crt_wide_print);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(82195470, profiler_send_number);
H3_GAME_FUNCTION(82197C70, program_initialize);
H3_GAME_FUNCTION(82197F30, program_dispose);
H3_GAME_FUNCTION(821981E8, ustrnlen_256);
H3_GAME_FUNCTION(821984D8, storage_open);
H3_GAME_FUNCTION(82198670, build_find_out_kind);
H3_GAME_FUNCTION(82198780, storage_initialize);
H3_GAME_FUNCTION(82198F78, scenario_get_current_zone_set_name);
H3_GAME_FUNCTION(82198FD8, level_loader_run_steps);
H3_GAME_FUNCTION(82199730, game_zones_will_change);
H3_GAME_FUNCTION(821998F0, game_zones_changed);
H3_GAME_FUNCTION(82199A80, structure_bsp_masks_get);
H3_GAME_FUNCTION(8219A388, threads_for_files_dispose);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219A978, game_state_memory_take);
H3_GAME_FUNCTION(8219AA48, game_state_memory_initialize);
H3_GAME_FUNCTION(8219AFB8, game_state_memory_release);
H3_GAME_FUNCTION(8219B310, game_save_now);
H3_GAME_FUNCTION(8219BB40, delayed_work_run_all);
H3_GAME_FUNCTION(8219BDA0, saved_game_is_valid);
H3_GAME_FUNCTION(8219BE58, saved_game_prepare);
H3_GAME_FUNCTION(8219C018, saved_game_matches);
H3_GAME_FUNCTION(8219C0D0, saved_game_check_code);
H3_GAME_FUNCTION(8219C240, saved_game_matches_lobby);
H3_GAME_FUNCTION(8219E920, priority_list_insert);
H3_GAME_FUNCTION(8219EAC8, file_work_remove);
H3_GAME_FUNCTION(8219EB80, async_work_initialize);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EEE0, async_task_change_priority);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(8219F298, session_start_data_clear_first);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(8219F488, noted_events_close);
H3_GAME_FUNCTION(8219F5D8, game_state_write_at_40);
H3_GAME_FUNCTION(8219F660, game_state_read_at_40);
H3_GAME_FUNCTION(8219FD78, shared_state_clear);
H3_GAME_FUNCTION(8219FE28, shared_state_initialize);
H3_GAME_FUNCTION(821A0390, language_file_get_date);
H3_GAME_FUNCTION(821A0498, kept_files_check);
H3_GAME_FUNCTION(821A07C8, fonts_choose_language);
H3_GAME_FUNCTION(821A0890, language_file_get_name);
H3_GAME_FUNCTION(821A0940, fonts_load);
H3_GAME_FUNCTION(821A09A0, font_file_close);
H3_GAME_FUNCTION(821A0BE0, kept_file_wait);
H3_GAME_FUNCTION(821A2078, sound_initialize);
H3_GAME_FUNCTION(821A23A8, sound_dispose);
H3_GAME_FUNCTION(821A81B8, render_frame_time_update);
H3_GAME_FUNCTION(821A9790, main_loop_run);
H3_GAME_FUNCTION(821AC878, memory_leave_level);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821ACAD0, crash_memory_make_writable);
H3_GAME_FUNCTION(821AD1D8, crash_reports_delete_old);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADB00, file_copy);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821AEAC0, file_error_report);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AECC0, file_reference_set_name);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821AFF08, level_data_loader_construct);
H3_GAME_FUNCTION(821B0400, level_data_loader_begin);
H3_GAME_FUNCTION(821B3D08, data_store_set_zones);
H3_GAME_FUNCTION(821B3FD8, stream_make_new);
H3_GAME_FUNCTION(821B43C8, data_loader_dispose);
H3_GAME_FUNCTION(821B6258, threads_initialize);
H3_GAME_FUNCTION(821B64F8, thread_ask_to_end);
H3_GAME_FUNCTION(821B6EF0, stream_set_no_level);
H3_GAME_FUNCTION(821BE8D0, visibility_active_portals_initialize_for_new_structure_bsp);
H3_GAME_FUNCTION(821BE940, objects_zone_entries_reset);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821C1B50, locks_initialize);
H3_GAME_FUNCTION(821C1D80, signal_wait);
H3_GAME_FUNCTION(821C1DD8, wait_list_enter);
H3_GAME_FUNCTION(821D5600, state_list_add);
H3_GAME_FUNCTION(821D5BE0, shared_buffer_add_part);
H3_GAME_FUNCTION(821D6308, saved_game_files_open);
H3_GAME_FUNCTION(821D6948, game_memory_before_loading);
H3_GAME_FUNCTION(821D6A58, game_state_loaded_tell_all);
H3_GAME_FUNCTION(821D6C70, restricted_region_lock);
H3_GAME_FUNCTION(821E1378, film_write_first_state);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821E75C8, user_read_saved_game_head);
H3_GAME_FUNCTION(821E76F8, user_read_saved_game);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821F0EC0, font_cache_initialize);
H3_GAME_FUNCTION(821F0FD0, font_cache_dispose);
H3_GAME_FUNCTION(821F1E08, font_files_initialize);
H3_GAME_FUNCTION(821F1F00, font_files_close);
H3_GAME_FUNCTION(821F33E8, level_copies_initialize);
H3_GAME_FUNCTION(8220ED20, memory_note_free_space);
H3_GAME_FUNCTION(8220F0C0, film_player_end);
H3_GAME_FUNCTION(82210300, movie_describe_texture);
H3_GAME_FUNCTION(8221DA90, resource_loader_cancel_all);
H3_GAME_FUNCTION(8221DBD8, stream_loader_restart);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82263870, model_find_node);
H3_GAME_FUNCTION(822A6108, layout_take_memory);
H3_GAME_FUNCTION(822A6E60, picture_head_make);
H3_GAME_FUNCTION(822AF458, tag_parent_distance);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8232E728, unit_enter_seat_by_name);
H3_GAME_FUNCTION(8234B418, weapon_magazine_set_rounds);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(82353218, object_set_model_state_tags);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82361850, biped_reset_motor);
H3_GAME_FUNCTION(8236BED0, object_give_muffins_to);
H3_GAME_FUNCTION(8236BFB8, object_has_muffin);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823A7EF0, upload_initialize);
H3_GAME_FUNCTION(82447140, rasterizer_release_all);
H3_GAME_FUNCTION(824474F0, rasterizer_create);
H3_GAME_FUNCTION(82454D98, letters_clear);
H3_GAME_FUNCTION(8245EF68, picture_make_empty_texture);
H3_GAME_FUNCTION(8246A628, letter_picture_make);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(824FE5D8, actor_give_equipment);
H3_GAME_FUNCTION(824FEBD0, unit_choose_voice);
H3_GAME_FUNCTION(825001C8, actor_take_body);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(825504F0, unit_keep_node_places);
PPC_EXTERN_FUNC(sub_82581930);
PPC_EXTERN_FUNC(sub_82580C98);
PPC_EXTERN_FUNC(sub_82582158);
PPC_EXTERN_FUNC(sub_825821A8);
PPC_EXTERN_FUNC(sub_825821E8);
H3_GAME_FUNCTION(82582228, GetDiskFreeSpaceExA);
H3_GAME_FUNCTION(82582338, CreateFileA);
H3_GAME_FUNCTION(82582530, CloseHandle);
PPC_EXTERN_FUNC(sub_82582648);
H3_GAME_FUNCTION(82582698, XInputGetState);
H3_GAME_FUNCTION(82589D40, XPhysicalFree);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
PPC_EXTERN_FUNC(sub_8258DD40);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258EE38, game_towlower);  // towlower
H3_GAME_FUNCTION(8258EFF0, game_controlfp);
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259E540, Sleep);
H3_GAME_FUNCTION(8259EAC8, GetFileAttributesExA);
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8259F310, QueryPerformanceFrequency);
H3_GAME_FUNCTION(8259F5C0, SetEvent);
H3_GAME_FUNCTION(8259F600, ResetEvent);
H3_GAME_FUNCTION(825A42E0, texture_unlock_memory);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);
H3_GAME_FUNCTION(8270E6A0, BinkSetSoundSystem);
H3_GAME_FUNCTION(8270EBE0, BinkSetSoundTrack);
H3_GAME_FUNCTION(8270EE48, BinkGetFrameBuffersInfo);
H3_GAME_FUNCTION(8270EF20, BinkRegisterFrameBuffers);
H3_GAME_FUNCTION(8270EF70, BinkOpen);
H3_GAME_FUNCTION(82710608, BinkSetMixBins);
PPC_EXTERN_FUNC(__imp__NetDll_select);  // the console's own
PPC_EXTERN_FUNC(__imp__XAudioGetSpeakerConfig);  // the console's own
PPC_EXTERN_FUNC(__imp__XNotifyDelayUI);  // the console's own
PPC_EXTERN_FUNC(__imp__XamLoaderGetLaunchDataSize);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnDwLePkcs1Verify);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnQwNeRsaPubCrypt);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnQw_SwapDwQwLeBe);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kSoundMemory, so the names that it needs are taken one by one
    using vars::kActiveCinematics, vars::kActiveCinematicsExtra, vars::kActiveParts, vars::kActiveZones, vars::kActiveZonesExtra,
        vars::kCampaignLevels, vars::kCampaigns, vars::kChecksRounding, vars::kCounterObjects, vars::kDataLoader, vars::kDrawnArea,
        vars::kDrawnWindow, vars::kEventObjects, vars::kFileTaskNext, vars::kFileTasks, vars::kFileTasksFirst, vars::kFileTasksFree,
        vars::kFilmFile, vars::kFilmPackMemory, vars::kFontBlocks, vars::kFontLanguage, vars::kFonts, vars::kGameGlobalsTag, vars::kGameMemory,
        vars::kGameMemoryPhysical, vars::kGameMemorySize, vars::kGameStateHeader, vars::kGameStateMemory, vars::kGameStateSum,
        vars::kGameWasLoaded, vars::kGraphicsDevice, vars::kHasStorage, vars::kHeldStateCounts, vars::kHeldStateData, vars::kHeldStateLocks,
        vars::kHeldStateWatchers, vars::kHeldStates, vars::kInputState, vars::kLetterMemory, vars::kLetterPicture, vars::kLetterPixel,
        vars::kLetterStore, vars::kLettersInPicture, vars::kLevelPictures, vars::kLevelStore, vars::kLevelsAreReady, vars::kLevelsTask,
        vars::kLocks, vars::kMainMemory, vars::kMappingStateCount, vars::kMappingStatePart, vars::kMapsFolder, vars::kMatchLevels,
        vars::kMemoryBegins, vars::kMemoryEnds, vars::kMemoryLevel, vars::kMemoryUsers, vars::kMovieMemory, vars::kPackedState,
        vars::kPackedStateData, vars::kPackedStateIsSent, vars::kPackedStateRoom, vars::kPackedStateSize, vars::kPackedStateStep,
        vars::kPackedStoreUser, vars::kPhysicsLockCount, vars::kProgramTitle, vars::kRasterizerIsReady, vars::kResourceStore,
        vars::kRunsFromDisc, vars::kSavedGameCopy, vars::kSavedGameKind, vars::kSavedGameMemoryUser, vars::kSavedGamePoolUser,
        vars::kSavedGameSize, vars::kSavedGames, vars::kSavedStoreUser, vars::kScenario, vars::kScenarioTagNumber, vars::kSearchNotes,
        vars::kSharedGameState, vars::kSoundMemoryIsLocked, vars::kStateIsChanging, vars::kStateStoreUser, vars::kStoreUsers,
        vars::kSystemStore, vars::kTextHasShadow, vars::kThreadsMustEnd, vars::kThreadsRun, vars::kViewTextureList, vars::kWorkLockDepth,
        vars::kWorkLockHandle, vars::kWorkLocks, vars::kZoneSet;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace names = h3::native::names;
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
    constexpr uint32_t kSoundMemory = 0x828A1EE4;  // where the memory of the sound begins
    constexpr uint32_t kSoundUsed = 0x828A1EE8;  // how many bytes of the memory of the sound are used
    constexpr uint32_t kSoundSum = 0x828A1EEC;  // a check sum of all sizes
    constexpr uint32_t kFilesAreKept = 0x8293DDF1;  // whether the files of the menus are on the hard disk
    constexpr uint32_t kProgramEvent = 0x8294A364;  // the event for which thread 4 waits (its handle)
}

// Waits until no task of the kinds 2 to 6 is left in the list of tasks for the thread that reads and writes files.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82084310, tasks_wait_for_all, {
    constexpr uint32_t kFirstKind = 2, kKinds = 5;
    GuestFrame frame(ctx, base, 80);
    // (The original has the list of kinds on the stack)
    for (uint32_t i = 0; i < kKinds; ++i)
        Store32(frame.Address(i * 4), kFirstKind + i);
    uint32_t last = 0;
    for (uint32_t kind = kFirstKind; kind < kFirstKind + kKinds; ++kind)
        while (true)
        {
            // Is there a task of this kind in the list {.., +296 its kind, .., +308 the next one}? The list belongs to several threads, so
            // nobody else may change it while it is searched
            Call(ctx, base, lock_take_and_wait, 1u);
            uint32_t task = Load32(kFileTasksFirst);
            while (task != 0 && Load32(task + 296) != kind)
                task = Load32(task + 308);
            Add(base, kWorkLockDepth, -1);
            last = Call(ctx, base, mutant_release, Load32(kWorkLockHandle));
            if (task == 0)
                break;
            // Yes: let the other threads work, then look again
            Call(ctx, base, SwitchToThread);
        }
    return last;
})

// Tells whether a number that other threads write isn't 0 any more. Waiting functions get this one as their question.
//   In:  r3 at: where the number is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82084F90, number_is_set, {
    const uint32_t at = ctx.r3.u32;
    const uint32_t now = Load32(at);
    Barrier();
    return (now != 0 ? 1u : 0u);
})

// Asks the console which of some connections have something to read, can send or have failed.
//   In:  r3 count: how many (not used by the system)
//        r4 toRead: the connections that wait for something, or 0
//        r5 toWrite: those that want to send, or 0
//        r6 failed: those that may have failed, or 0
//        r7 timeLimit: how long to wait
//   Out: r3 = how many are ready
H3_REPLACE_INT(82088CB0, NetDll_select, {
    const uint32_t count = ctx.r3.u32, toRead = ctx.r4.u32, toWrite = ctx.r5.u32, failed = ctx.r6.u32, timeLimit = ctx.r7.u32;
    return Call(ctx, base, __imp__NetDll_select, 1u, count, toRead, toWrite, failed, timeLimit);
})

// Begins to play a film from a file, or from a tag of the level: opens it with the library that plays films ("Bink"), and prepares the
// textures into which its pictures go.
//   In:  r3 player: the state of the film player: {(byte) 1 if it begins again at the end, .., +44 the film, .., +52 textures: 216 bytes for
//          each picture, .., +484 how many pictures there are at the same time, +488 the size of their parts, .., +508 the memory of the
//          parts: 48 bytes for each picture, .., +604 what the shader needs}
//        r4 order: {the file's name, .., +256 the tag or none, .., +264 (byte) whether it repeats, +268 marks}
//   Out: r3 = 1 if it plays
H3_REPLACE_INT(8208E4C0, video_begin, {
    const uint32_t player = ctx.r3.u32, order = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    constexpr uint32_t kTextureLayout = 0x8203E2AC, kFilmTag = 0x829E798C, kFilmMemory = 0x829E7990, kFilmMemoryKey = 0x829E7998;
    constexpr uint32_t kSoundSystem = 0x82712148;  // makes the film's sounds with the sounds of the console
    enum : uint32_t { kWantsToBeSeenThrough = 0x100, kIsInMemory = 0x1000 };  // marks of the order
    enum : uint32_t { kOwnMemory = 0x400, kReadAllAtOnce = 0x2000, kWithTracks = 0x4000, kWithAlpha = 0x100000, kFromMemory = 0x4000000,
        kNoThread = 0x8000000 };
    constexpr uint32_t kSize = 632, kPictures = 52, kPictureSize = 216, kPartMemory = 508, kPartMemorySize = 48, kTextureSize = 52, kMemorySize = 12;
    enum : uint32_t { kBrightness = 0, kRed = 1, kBlue = 2, kAlpha = 3, kPartCount = 4 };  // the parts of a picture, each with its own texture
    if (Load32(kMovieMemory) == 0)
        return 0;
    Call(ctx, base, memory_note_free_space);
    const uint32_t marks = order + 268, repeats = Load8(order + 264);
    Store32(player + 624, 0);
    Store8(player + 620, 0);
    Store8(player, repeats);
    Store32(player + 628, 1);

    // The film has three tracks of sound: front, back, and the middle with the deep tones
    const uint32_t list = frame.Address(32);
    Call(ctx, base, BinkSetSoundSystem, kSoundSystem, 0u);
    for (uint32_t i = 0; i < 3; ++i)
        Store32(list + i * 4, i);
    Call(ctx, base, BinkSetSoundTrack, 3u, list);
    uint32_t flags = kOwnMemory | kWithTracks | kWithAlpha | (Load8(player) != 0 ? kReadAllAtOnce : 0), source = order;
    Store32(kFilmTag, kNone);
    Store32(kFilmMemory, 0);
    // The film may lie in the memory already, as a part of the level. Then its place takes the place of the file's name, and is noted for the
    // one who gives it free
    if (const uint32_t tag = Load32(order + 256); (Load32(marks) & kIsInMemory) != 0 && tag != kNone)
        if (const uint32_t definition = TagData(tag); definition != 0)
            if (const uint32_t loaded = Call(ctx, base, resource_get_if_loaded, definition + 4); loaded != 0)
            {
                source = Load32(loaded + 12);
                flags |= kFromMemory | kNoThread;
                Store32(kFilmTag, tag);
                Store32(kFilmMemory, source);
                const uint32_t heldByThread = Load32(Load32(Load32(kDataLoader) + 176244) + TlsSlot(ctx, tls::kThreadIndex) * 4);
                Store64(kFilmMemoryKey, Load64(Load32(heldByThread + 4) + (Load32(definition + 4) & 0xFFFF) * 8));
            }
    // Open the film
    const auto Film = [&] { return Load32(player + 44); };
    Store32(player + 44, Call(ctx, base, BinkOpen, source, flags));
    Call(ctx, base, memory_note_free_space);
    if (Film() == 0)
        return 0;
    // Which loudspeakers for which track: 0, 1 front, 4, 5 back, 2, 3 the middle and the deep tones
    Call(ctx, base, __imp__XAudioGetSpeakerConfig, frame.Address(56));
    constexpr uint32_t kFirstSpeakers[] = { 0, 4, 2 };
    for (uint32_t track = 0; track < 3; ++track)
    {
        Store32(list, kFirstSpeakers[track]);
        Store32(list + 4, kFirstSpeakers[track] + 1);
        Call(ctx, base, BinkSetMixBins, Film(), track, list, 2u);
    }
    // How large is the picture, and how much memory do its parts need?
    const uint32_t buffers = player + 484, sizes = player + 488;
    Copy(player + kSize, Film(), 8);
    Call(ctx, base, BinkGetFrameBuffersInfo, Film(), buffers);

    // Of each part {1 if the film has it, +4 its memory, +8 how many bytes in a row}, and its texture
    const auto Memory = [&](uint32_t picture, uint32_t part) { return player + kPartMemory + picture * kPartMemorySize + part * kMemorySize; };
    const auto Texture = [&](uint32_t picture, uint32_t part) { return player + kPictures + picture * kPictureSize + part * kTextureSize; };
    const auto HasAlpha = [&](uint32_t picture) { return Load32(Memory(picture, kAlpha)) != 0; };
    const auto WantsAlpha = [&] { return (Load32(marks) & kWantsToBeSeenThrough) != 0; };
    const auto PictureCount = [&] { return int32_t(Load32(buffers)); };
    const auto SetMemory = [&](uint32_t picture, uint32_t part) { Call(ctx, base, XGOffsetResourceAddress, Texture(picture, part),
        Load32(Memory(picture, part) + 4)); };
    // Describes a texture with one byte for each point. (The last four arguments go on the stack)
    const auto Describe = [&](uint32_t picture, uint32_t part, uint32_t width, uint32_t height) {
        Store32(frame.Address(28), 0);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), Texture(picture, part));
        Call(ctx, base, texture_describe_flat, width, height, 1u, 4u, 0x28000002u, 0u, 0u, kNone);
        SetMemory(picture, part);
    };
    for (uint32_t i = 0; int32_t(i) < PictureCount(); ++i)
    {
        Store8(Texture(i, kPartCount) + 4, 0);
        // The brightness and how solid it is have the full size, the colors half of it. If the film has nothing about being seen through, but
        // it is wanted, there is a small texture for it
        Describe(i, kBrightness, Load32(sizes), Load32(sizes + 4));
        if (HasAlpha(i))
            Describe(i, kAlpha, Load32(sizes), Load32(sizes + 4));
        else if (WantsAlpha())
            Describe(i, kAlpha, 16, 16);
        Describe(i, kRed, Load32(sizes + 8), Load32(sizes + 12));
        Describe(i, kBlue, Load32(sizes + 8), Load32(sizes + 12));
    }
    // The four textures of each picture, as the shader wants them
    const uint32_t layoutAt = frame.Address(44), textures = frame.Address(64);
    Store32(layoutAt, kTextureLayout);
    uint32_t isGood = 1;
    for (uint32_t i = 0; int32_t(i) < PictureCount() && True(isGood); ++i)
    {
        const uint32_t isSeenThrough = Load32(marks) >> 8 & 1;
        for (uint32_t part = 0; part < kPartCount; ++part)
            Call(ctx, base, movie_describe_texture, textures + part * 20, Texture(i, part), Memory(i, part), isSeenThrough);
        Store32(list, kPartCount);
        Store32(list + 4, textures);
        const uint32_t to = player + 604 + i * 4;
        isGood = Call(ctx, base, layout_take_memory, layoutAt, h3::native::Whole{ Load64(list) }, 0u, to, to + 8);
    }
    if (!True(isGood))
    {
        // It didn't work: end the film
        Call(ctx, base, film_player_end, player);
        Store32(player + 44, 0);
        return isGood;
    }
    // Put the memory of the film under the pictures
    for (uint32_t i = 0; int32_t(i) < PictureCount(); ++i)
    {
        SetMemory(i, kBrightness);
        if (HasAlpha(i))
            SetMemory(i, kAlpha);
        else if (WantsAlpha())
        {
            // The small texture: completely solid
            const uint32_t texture = Texture(i, kAlpha), about = frame.Address(144), opened = frame.Address(48);
            SetMemory(i, kAlpha);
            Call(ctx, base, texture_describe_copy, texture, 0u, about);
            const uint32_t rowBytes = Load32(about + 20), rows = Load32(about + 8);
            Call(ctx, base, picture_open_for_writing, texture, 0u, opened, 0u, 0u);
            Call(ctx, base, memory_fill, Load32(opened + 4), kNone, rows * rowBytes);
            Call(ctx, base, texture_unlock_memory, texture);
        }
        SetMemory(i, kRed);
        SetMemory(i, kBlue);
    }
    Call(ctx, base, BinkRegisterFrameBuffers, Film(), buffers);
    return isGood;
})

// Collects the rooms of the level that can be seen from a room and lie inside a cone. The search goes from room to room and marks each
// one with the number of the search, so that none is looked at twice.
//   In:  r3 firstRoom: the room where the search begins
//        r4 from: where the cone begins
//        r5 direction: where it points
//   Out: r3 = how many rooms were found
// (name unconfirmed)
H3_REPLACE_INT(8209BCE8, aim_collect_rooms_in_cone, {
    constexpr uint32_t kTwo = 0x820242D8, kSearchRuns = 0x82A0C91D, kNoteBytes = 0xC414, kMostFound = 256;
    constexpr uint32_t kPartBytes = 108, kRoomBytes = 220, kOpeningBytes = 40;
    const double length = ctx.f1.f64, grows = ctx.f2.f64, narrows = ctx.f3.f64;  // of the cone
    const uint32_t firstRoom = ctx.r3.u32, from = ctx.r4.u32, direction = ctx.r5.u32, out = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 768);
    // Each thread has its own notes for searches: +1 whether one runs, +4 its number, and from +8 on a number for each room. A room with
    // the number of this search has been seen
    const uint32_t level = Load32(kScenarioTagNumber), threadBytes = TlsSlot(ctx, tls::kThreadIndex) * kNoteBytes,
        search = threadBytes + kSearchNotes - kNoteBytes;
    const uint32_t number = search + 4;
    const auto MarkOf = [&](uint32_t part, uint32_t room) { return search + ((Signed8(part) << 8) + room + 2) * 4; };
    // A room is given as two bytes: the part of the level, and the room in it. The rooms that wait lie on a stack: {how many, the rooms}
    const uint32_t now = frame.Address(0), next = frame.Address(2), neighbors = frame.Address(16), stack = frame.Address(96);
    uint32_t waiting = 0;
    const auto Push = [&](uint32_t room) {
        Store32(MarkOf(Load8(room), Load8(room + 1)), Load32(number));
        CopyBytes(stack + 4 + waiting * 2, room, 2);
        Store32(stack, ++waiting);
    };
    // Begin with the rooms next to the first one
    Store32(neighbors, 0);
    Store8(search + 1, 1);
    Store32(number, Load32(number) + 1);
    Call(ctx, base, structure_cluster_get_portal_neighbors, level, firstRoom, 1u, neighbors);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(neighbors)); ++i)
    {
        CopyBytes(now, neighbors + 4 + i * 2, 2);
        Push(neighbors + 4 + i * 2);
    }
    // Does the cone touch the ball around an opening? {.., +8 its middle, +20 how large it is}
    const double two = Real(kTwo);
    const auto IsTouched = [&](uint32_t opening) {
        const double dx = Single(Real(opening + 8) - Real(from)), dy = Single(Real(opening + 12) - Real(from + 4));
        const double dz = Single(Real(opening + 16) - Real(from + 8)), radius = Real(opening + 20);
        const double along = Single(Real(direction) * dx + Single(Real(direction + 8) * dz + Single(Real(direction + 4) * dy)));
        if (along < -radius || along > Single(radius + length))
            return false;
        const double distance = Single(dx * dx + Single(dz * dz + Single(dy * dy)));  // (all of these are squares)
        const double width = Single(Single(Single(radius * grows) * two + along) * along + Single(radius * radius));
        return !(width < Single(Single(distance * narrows) * narrows));
    };
    // Take one room after the other from the stack
    uint32_t found = 0;
    while (waiting != 0)
    {
        const uint32_t parts = Load32(Load32(kScenario) + 24);
        CopyBytes(now, stack + 2 + waiting * 2, 2);
        Store32(stack, --waiting);
        const uint32_t part = Load8(now), room = Load8(now + 1), definition = TagData(Load32(parts + Signed8(part) * kPartBytes + 12));
        // It belongs to the answer. The caller has room for 256 of them; those above are only counted
        if (found < kMostFound)
            Store16(out + found * 2, Load16(now));
        ++found;
        // Look through each of its openings: {+0 and +2 the rooms at both sides, ..}
        const uint32_t entry = Load32(definition + 184) + room * kRoomBytes;
        if (int32_t(Load32(entry + 60)) > 0)
            Store8(next, part);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(entry + 60)); ++i)
        {
            const uint32_t opening = Load32(definition + 112) + SignedShort(Load32(entry + 64) + i * 2) * kOpeningBytes;
            const uint32_t other = uint8_t(SignedShort(opening) == room ? Load16(opening + 2) : Load16(opening));
            Store8(next + 1, other);
            if (Load32(MarkOf(part, other)) == Load32(number) || !IsTouched(opening))
                continue;
            // The cone reaches it: this room, and those that belong to it, go to the stack, if they weren't seen yet
            Store32(neighbors, 0);
            Call(ctx, base, structure_cluster_get_portal_neighbors, level, Load16(next), 1u, neighbors);
            for (uint32_t k = 0; int32_t(k) < int32_t(Load32(neighbors)); ++k)
            {
                CopyBytes(now, neighbors + 4 + k * 2, 2);
                if (Load32(MarkOf(Load8(now), Load8(now + 1))) != Load32(number))
                    Push(neighbors + 4 + k * 2);
            }
        }
    }
    // The search is over
    Store8(kSearchRuns + threadBytes, 0);
    return found <= kMostFound ? found : kMostFound;
})

// Works out a factor from 0 to 1 with two distances. For the first one: 1 up to half of its limit, then falling to 0 at the limit. For
// the second one: 1 until shortly before its limit, then falling to 0. Both are multiplied.
//   In:  f1 distance: the first distance
//        f2 limit: its limit
//        f3 the second distance
//        f4 fullDistance: up to where the second one counts fully
//        f5 secondLimit: its limit
//   Out: f1 = the factor
// (name unconfirmed)
H3_REPLACE_DOUBLE(8209D338, value_fade_with_two_distances, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSoftEdge = 0x820334A8;  // 0.01
    const double limit = ctx.f2.f64, secondLimit = ctx.f5.f64, half = Real(kHalf);
    const double distance = ctx.f1.f64, secondDistance = ctx.f3.f64, fullDistance = ctx.f4.f64;
    // 1 up to where it counts fully, 0 from the limit on, and in between how much of the way to the limit is still ahead
    const auto Part = [&](double at, double full, double end) {
        if (!(at < end))
            return Real(kZero);
        return at > full ? Single(Single(end - at) / Single(end - full)) : Real(kOne);
    };
    // The second factor falls over at least 0.01 before its limit
    const double softBegin = Single(secondLimit - Real(kSoftEdge));
    const double fullUntil = fullDistance > softBegin ? softBegin : fullDistance;
    return Single(Part(secondDistance, fullUntil, secondLimit) * Part(distance, Single(limit * half), limit));
})

// Fills in the state of a new unit (a soldier, an alien, a vehicle): no driver, no weapons, no target, nothing going on. After that come
// the things that its tag gives it from the beginning.
//   In:  r3 unit: the new unit
//        r4 placement: how it is placed {.., +100 its team, .., +324 the vehicle in which it begins, +328 the seat's name}
//        r5 failedAt: (byte) gets 1 if there is no memory for it
//   Out: r3 = 1 if it can move
H3_REPLACE_INT(820A1FD8, unit_new, {
    const uint32_t unit = ctx.r3.u32, placement = ctx.r4.u32, failedAt = ctx.r5.u32, callersPlace = ctx.r1.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t state = Data(ctx, unit), definition = TagData(Load32(state));
    // The original notes these things on its stack, and the called functions may find them there
    Store32(callersPlace + 20, unit);
    Store32(callersPlace + 28, placement);
    Store32(callersPlace + 36, failedAt);
    Store8(frame.Address(16), kNone);
    Store16(frame.Address(18), 0);
    Store16(frame.Address(20), 0);
    Store32(frame.Address(24), (unit << 4) & 0xFFFF0);
    Store32(frame.Address(28), kNone);
    Store32(frame.Address(32), state);
    for (uint32_t at = 36; at <= 52; at += 4)
        Store32(frame.Address(at), kNone);
    Store32(frame.Address(56), Load32(ctx.r13.u32));
    Store32(frame.Address(60), tls::kObjects);
    Store32(frame.Address(64), definition);

    const auto Words = [&](std::initializer_list<uint32_t> places, uint32_t value) {
        for (uint32_t at : places)
            Store32(state + at, value);
    };
    const auto Shorts = [&](std::initializer_list<uint32_t> places, uint32_t value) {
        for (uint32_t at : places)
            Store16(state + at, value);
    };
    const auto Bytes = [&](std::initializer_list<uint32_t> places, uint32_t value) {
        for (uint32_t at : places)
            Store8(state + at, value);
    };
    // Nobody plays it (+364 actor, +380 player), it sits nowhere (+582 the seat), and nobody drives it or shoots from it
    Words({ 364, 368, 380, 384, 640, 644 }, kNone);
    Shorts({ 582 }, kNone);
    // It has no weapons (+608 to +620; +602 and +603 which of them are in the hands) and no grenades (+650 which kind, +656 and +657)
    Words({ 608, 612, 616, 620 }, kNone);
    Bytes({ 602, 603, 606, 607, 650, 651, 656, 657 }, kNone);
    Shorts({ 600, 604 }, 0);
    // Nobody has hurt it (+664 to +676), and it aims at nothing (+796 to +820)
    Words({ 664, 668, 672, 676, 792, 800, 804, 808, 812, 816, 820 }, kNone);
    Shorts({ 680, 796 }, kNone);
    Bytes({ 682 }, 0);
    // Nothing is going on; +860 is how fast it is (1 = as usual), +577 and +578 are the nodes of its eyes
    Words({ 892, 896, 908, 920, 1000, 1004, 1008, 1012 }, kNone);
    Words({ 568 }, 0);
    Shorts({ 884, 886, 918 }, 0);
    Bytes({ 520 }, 0);
    Bytes({ 577, 578 }, kNone);
    for (uint32_t at : { 888u, 992u, 996u })
        StoreFloat(state + at, Real(kZero));
    StoreFloat(state + 860, Real(kOne));
    // No wishes for its movement yet
    Words({ 532, 536, 540 }, kNone);
    Words({ 544, 548, 552, 556, 560, 564 }, 0);
    // Four empty places for what it hears and sees {what, +4 how strong, ..}
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t place = 924 + i * 16;
        Words({ place, place + 8, place + 12 }, kNone);
        StoreFloat(state + place + 4, Real(kZero));
        Bytes({ 988 + i }, 0);
    }

    // Things without animations are done now. +336 says where in the object they are
    if (Short(Data(ctx, unit) + 336) == -1)
        return 0;
    // Memory for its movement (+1016), and for how the body springs back after a push (+1020)
    const bool hasBoth = True(Call(ctx, base, object_header_block_allocate, unit, 1016u, 68u, 2u))
        && True(Call(ctx, base, object_header_block_allocate, unit, 1020u, 92u, 2u));
    Store8(frame.Address(16), hasBoth ? 1 : 0);
    if (!hasBoth)
    {
        Store8(failedAt, 1);
        return 0;
    }
    // It stands still
    const uint32_t data = Data(ctx, unit);
    Store32(data + SignedShort(data + 1018) + 48, kNone);
    Call(ctx, base, biped_reset_motor, unit);
    const uint32_t springs = data + SignedShort(data + 1022);
    Store32(springs, kNone);
    Store32(springs + 72, kNone);
    Call(ctx, base, object_set_model_state_tags, unit, 0u);
    // Every direction in which it looks, aims and moves is the one in which it stands (+96)
    for (uint32_t direction : { 400u, 412u, 424u, 448u, 460u })
        Copy(data + direction, data + 96, 12);
    Store32(data + 396, names::kCombat);
    // It begins with the grenades that its tag names {.., +644 (2 bytes) which kind, +646 (2 bytes) how many}
    if (const int32_t kind = Short(definition + 644); kind >= 0 && kind < 4 && Short(definition + 646) >= 0)
        Store8(data + 652 + uint32_t(kind), Load16(definition + 646));
    // Which team? The one of the placement, or in the campaign the one of its tag
    constexpr uint32_t kIsUnit = 4096, kCampaign = 1;
    Store32(data + 4, Load32(data + 4) | kIsUnit);
    const uint32_t team = Load32(placement + 100);
    Store32(data + 376, team);
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign && (team == 0 || team == kNone))
        Store32(data + 376, SignedShort(definition + 252));
    // Its first animation (the ninth argument is 0), and where its eyes are
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, unit_request_animation, unit, 1u, names::kCurrent, names::kCurrent, 1u, 0u, 2u, 29u);
    Store8(data + 577, Call(ctx, base, model_find_node, Load32(definition + 64), names::kEyeLeft));
    Store8(data + 578, Call(ctx, base, model_find_node, Load32(definition + 64), names::kEyeRight));
    Store32(data + 1024, 0);
    // All of its lights are on: one bit for each
    const uint32_t lights = Load32(definition + 648);
    Store8(data + 683, int32_t(lights) > 0 ? ShiftBit(lights) - 1 : 0);
    // It may begin in the seat of another one
    constexpr uint32_t kUnits = 0x1003;  // the kinds of objects that have seats, one bit each
    const uint32_t vehicle = Load32(placement + 324), seat = Load32(placement + 328);
    if (vehicle != kNone && seat != kNone && seat != 0 && (ShiftBit(Load8(ObjectEntry(ctx, vehicle) + 3)) & kUnits) != 0)
        Call(ctx, base, unit_enter_seat_by_name, unit, vehicle, seat);
    return Load8(frame.Address(16));
})

// Packs the state of one tick into a message and writes it to the film that is recorded: first its length, then its bytes. If that
// fails, the film is marked as broken; if it only gets too long (100 MB), nothing more is written.
//   In:  r3 film: the film that is recorded
//        r4 step: what happened in the tick
//   Out: r3 = 1 when it has been written
H3_REPLACE_INT(820A62F8, film_write_step, {
    const uint32_t film = ctx.r3.u32, step = ctx.r4.u32;
    GuestFrame frame(ctx, base, 65600);
    Store32(frame.Address(0), 0);
    // Pack the step
    const uint32_t isPacked = Call(ctx, base, film_pack_step, step, 0u, frame.Address(16), frame.Address(0));
    if (True(isPacked))
    {
        const uint32_t size = Load32(frame.Address(0));
        if ((size - 1) <= 0x3FFFFFFF)
        {
            // The length goes first, as 4 bytes
            const uint32_t sizeInFile = int32_t(size) < 1073741824 ? size : 0x40000000;
            Store32(frame.Address(0), sizeInFile);
            // Is there room for it in the film?
            if ((Load32(film + 65544) + size + 0x10004) >= 0x6400000)
                return 0;
            const uint32_t sizeWritten = Call(ctx, base, film_write, film, frame.Address(0), 4u);
            if (True(sizeWritten))
            {
                const uint32_t bytesWritten = Call(ctx, base, film_write, film, frame.Address(16), size);
                if (True(bytesWritten))
                {
                    // One more tick is in the film
                    Store32(film + 65548, Load32(film + 65548) + 1);
                    return 1;
                }
            }
        }
    }
    // Something went wrong: the film is broken from here on
    Store8(film + 65964, 1);
    return 0;
})

// Packs what happened in one tick into a stream of bits of up to 64 KB and tells how many bytes it takes.
//   In:  r3 step: what happened
//        r5 out: gets the bytes
//        r6 size: gets how many bytes
//   Out: r3 = 1 when it fitted
H3_REPLACE_INT(820A6420, film_pack_step, {
    const uint32_t step = ctx.r3.u32, out = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 208);
    Store32(frame.Address(0), out);
    Store32(frame.Address(8), 0x10000);
    Store32(frame.Address(12), 1);
    Store32(frame.Address(4), out + 0x10000);
    // An empty stream over the place for the bytes
    Call(ctx, base, bitstream_reset, frame.Address(0), 0u);
    const uint32_t begin = Load32(frame.Address(0));
    Store32(frame.Address(12), 1);
    Store32(frame.Address(16), 1);
    Store32(frame.Address(44), begin);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(52), 0);
    Store8(frame.Address(20), 0);
    Store32(frame.Address(48), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(152), 0);
    Store32(frame.Address(156), 0);
    // Write the step into it, and end it
    Call(ctx, base, tick_update_write, frame.Address(0), step);
    Call(ctx, base, bitstream_write_finish, frame.Address(0));
    // Did it need more bits than there are? Then the step isn't complete
    const uint32_t bitsUsed = Load32(frame.Address(24));
    const uint32_t isTooLong = int32_t(bitsUsed) > int32_t(Load32(frame.Address(8)) << 3) ? 1u : 0u;
    const uint32_t isComplete = !True(isTooLong) ? 1u : 0u;
    if (!True(isComplete))
        return isComplete;
    // The last bits take a whole byte, too
    Store32(size, uint32_t(int32_t(Load32(frame.Address(40)) + bitsUsed + 7) / 8));
    return isComplete;
})

// Makes the tables of the known campaigns, levels and pictures of levels, all empty, and remembers the folder where descriptions of
// levels lie.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(820A6E18, levels_initialize, {
    constexpr uint32_t kMapsPath = 0x82000E18, kTwoTexts = 0x8203BA04, kCampaignsName = 0x8203D138, kCampaignLevelsName = 0x8203D144,
        kPicturesName = 0x8203D154,
        kMatchLevelsName = 0x8203D168, kInfoFolder = 0x8203D17C, kKinds = 0x8296E06A, kVersion = 0x8296E06C, kInfoPath = 0x8296E1B0,
            kMustLookForLevels = 0x8296E758;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, memory_fill, kCampaigns, 0u, 1796u);
    Store32(kLevelsTask, kNone);
    // Room for 4 campaigns, 64 levels, 32 pictures and 50 more levels
    const uint32_t campaigns = Call(ctx, base, data_make, kCampaignsName, 4u, 648u, 0u, kMainMemory);
    Store32(kCampaigns, campaigns);
    const uint32_t levels = Call(ctx, base, data_make, kCampaignLevelsName, 64u, 864u, 0u, kMainMemory);
    Store32(kCampaignLevels, levels);
    const uint32_t pictures = Call(ctx, base, data_make, kPicturesName, 32u, 1292u, 0u, kMainMemory);
    Store32(kLevelPictures, pictures);
    const uint32_t moreLevels = Call(ctx, base, data_make, kMatchLevelsName, 50u, 864u, 0u, kMainMemory);
    const uint32_t table = Load32(kCampaigns);
    Store32(kMatchLevels, moreLevels);
    // From now on they can be used
    Store8(table + 41, 1);
    Call(ctx, base, piece_store_reset, table);
    const uint32_t levelTable = Load32(kCampaignLevels);
    Store8(levelTable + 41, 1);
    Call(ctx, base, piece_store_reset, levelTable);
    const uint32_t pictureTable = Load32(kLevelPictures);
    Store8(pictureTable + 41, 1);
    Call(ctx, base, piece_store_reset, pictureTable);
    const uint32_t matchLevelTable = Load32(kMatchLevels);
    Store8(matchLevelTable + 41, 1);
    Call(ctx, base, piece_store_reset, matchLevelTable);
    // Two numbers that descriptions of levels are checked with
    Store16(kKinds, 16);
    Store32(kVersion, 0x10231971);
    Store32(kMapsFolder, kMapsPath);
    // The folder with the descriptions: "maps" with "info" behind it
    const uint32_t length = Call(ctx, base, text_print_limited, kInfoPath, 256u, kTwoTexts, kMapsPath, kInfoFolder);
    Store8(kLevelsAreReady, 1);
    Store8(kMustLookForLevels, 1);
    return length;
})

// Gives a weapon that lies in the level its ammunition: as much as the level says, or the usual amount. In the campaign with a certain
// mark it is only half.
//   In:  r3 the weapon
//        r4 placement: what the level says about it: +108 rounds in the magazine, +110 rounds next to it
//   Out: r3 = the weapon
// (name unconfirmed)
H3_REPLACE_INT(820C0500, weapon_set_ammunition_when_placed, {
    const uint32_t weapon = ctx.r3.u32, placement = ctx.r4.u32;
    const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
    // Weapons without magazines need nothing
    if (int32_t(Load32(definition + 1092)) <= 0)
        return weapon;
    const uint32_t magazine = Load32(definition + 1096);
    // +110 rounds next to it, +108 rounds in it. Without a number of the level, the one of the tag, but never more than fits
    uint32_t spare = uint32_t(Load16(placement + 110));
    if (Short(placement + 110) <= 0)
    {
        spare = Short(magazine + 10) <= Short(magazine + 6) ? uint32_t(Load16(magazine + 10)) : uint32_t(Load16(magazine + 6));
    }
    const uint32_t loaded = Short(placement + 108) <= 0 ? uint32_t(Load16(magazine + 6)) : uint32_t(Load16(placement + 108));
    // Campaign: the mark can halve it
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        uint32_t halfLoaded = loaded;
        uint32_t halfSpare = spare;
        if (((Load32(TlsSlot(ctx, kGame) + 340) >> 5) & 1) != 0)
        {
            halfLoaded = Signed16(uint32_t(int16_t(loaded) / 2));
            halfSpare = Signed16(uint32_t(int16_t(spare) / 2));
        }
        Call(ctx, base, weapon_magazine_set_rounds, weapon, 0u, halfSpare, halfLoaded);
        return weapon;
    }
    // In all other games the mark doesn't count: the bit that is asked for here is always 0
    uint32_t loadedElsewhere = loaded;
    uint32_t spareElsewhere = spare;
    if (((0 >> 5) & 1) != 0)
    {
        loadedElsewhere = Signed16(uint32_t(int16_t(loaded) / 2));
        spareElsewhere = Signed16(uint32_t(int16_t(spare) / 2));
    }
    Call(ctx, base, weapon_magazine_set_rounds, weapon, 0u, spareElsewhere, loadedElsewhere);
    return weapon;
})

// Lets a character become another one, as when the Flood takes a body: a new unit is made at the place of the old one, and the mind
// moves over to it.
//   In:  r3 mind: the mind (actor) that moves over, or none
//        r4 oldUnit: the unit that is replaced
//        r5 character: the tag of the new character
//        r6 (byte) wantsMore: 1 if it may change once more later, as often as it has tries left
//   Out: r3 = 1, or 0 when there was no room
// (name unconfirmed)
H3_REPLACE_INT(820D0A78, actor_morph_into, {
    constexpr uint32_t kUsualTime = 0x820242D4;        // 3 seconds
    constexpr uint32_t kFloodForms = 0x700000;         // one bit for each kind of character that can change: 20, 21 and 22
    constexpr uint32_t kMorph = 9, kSpeechMorph = 32;  // an action; an event that a character speaks about
    constexpr uint32_t kNextForm = 1168;               // in an actor: {(2 bytes) the next form, +2 (2 bytes) tries left}
    uint32_t mind = ctx.r3.u32;
    const uint32_t oldUnit = ctx.r4.u32, character = ctx.r5.u32, wantsMore = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 608);
    // It doesn't want to change any more
    const auto ForgetNextForm = [&](uint32_t actor) {
        Store16(actor + kNextForm, kNone);
        Store16(actor + kNextForm + 2, kNone);
        Store8(actor + 1165, 0);
        Store8(actor + 1166, 0);
    };
    const auto Now = [&] { return Load32(TlsSlot(ctx, kGameTime) + 12); };

    // The description of the new unit {the tag, .., +12 whose it is, .., +28 the place, +40 forward, +52 up, .., +340 .., +347 ..}
    const uint32_t description = frame.Address(112);
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    uint32_t form = kNone;
    if (mind != kNone)
    {
        if (const uint32_t actor = Actor(ctx, mind); (ShiftBit(SignedShort(actor + 4)) & kFloodForms) != 0)
            form = Call(ctx, base, character_get_morph_form, Load32(actor + 92));
    }
    Call(ctx, base, object_description_begin, description, Load32(TagData(character) + 32), kNone, 0u);
    Call(ctx, base, object_get_origin, oldUnit, description + 28);
    Call(ctx, base, object_get_orientation, oldUnit, description + 40, description + 52);
    Store32(description + 12, 0);
    Call(ctx, base, unit_keep_node_places, oldUnit, description);
    const uint32_t newUnit = Call(ctx, base, object_new, description);
    if (newUnit == kNone)
    {
        // It could not be made: the character tries again later
        if (mind != kNone)
        {
            Store32(Actor(ctx, mind) + 1152, Now());
            ForgetNextForm(Actor(ctx, mind));
        }
        return 0;
    }

    // Its form, then what it carries
    const uint32_t general = Call(ctx, base, character_get_general_properties, character), morph = Call(ctx, base, character_get_morph_properties,
        character);
    const int32_t newForm = int16_t(Call(ctx, base, character_get_morph_form, character));
    const uint32_t weapon = morph != 0 ? Load32(morph + 76 + uint32_t(newForm) * 16) : kNone;
    Call(ctx, base, unit_choose_voice, character, newUnit);
    if (mind == kNone)
    {
        Call(ctx, base, actor_give_equipment, character, newUnit, kNone, kNone, kNone, kNone);
        mind = Call(ctx, base, actor_create_for_unit, newUnit, character, kNone, 0u);
    }
    else
    {
        const uint32_t actor = Actor(ctx, mind);
        Store32(actor + 92, character);
        uint32_t grenades = kNone;
        if (general != 0)
        {
            Store16(actor + 4, Load16(general + 4));
            if (const int32_t kind = Short(general + 24); kind > 0)
                grenades = uint32_t(int32_t(int16_t(kind - 1)));
        }
        Call(ctx, base, actor_give_equipment, character, newUnit, weapon, kNone, grenades, kNone);
        Call(ctx, base, actor_take_body, mind, newUnit);
    }
    // It does what the old one did (the same state of its movement)
    const uint32_t oldData = Data(ctx, oldUnit), newData = Data(ctx, newUnit);
    const uint32_t oldState = Load32(oldData + SignedShort(oldData + 358)), newState = newData + SignedShort(newData + 358);
    if (Load32(newState) != oldState)
        Call(ctx, base, unit_state_change, newState, newUnit, oldState);
    // Two bipeds that both walk on the ground: it is the same ground
    if (Load8(ObjectEntry(ctx, oldUnit) + 3) == 0)
    {
        const uint32_t from = Data(ctx, oldUnit), to = Data(ctx, newUnit);
        if (Load8(from + 1218) == 1 && Load8(to + 1218) == 1)
            Copy(to + 1324, from + 1324, 12);
    }
    // It stands where the old one stood
    const uint32_t place = frame.Address(16), forward = frame.Address(32), up = frame.Address(0);
    Call(ctx, base, object_get_origin, oldUnit, place);
    Call(ctx, base, object_get_orientation, oldUnit, forward, up);
    Call(ctx, base, object_move_and_tell, newUnit, place, forward, up, 0u, 0u);
    // Let it play the animation of the change
    const uint32_t action = frame.Address(48);
    SetToZero(action, 52);
    Store8(action + 4, form);
    Store32(action, kMorph);
    Call(ctx, base, object_submit_action, newUnit, action);
    Call(ctx, base, object_place_with_children, newUnit);
    if (True(Call(ctx, base, object_has_muffin, oldUnit)))
        Call(ctx, base, object_give_muffins_to, oldUnit, newUnit);
    Call(ctx, base, object_delete, oldUnit);
    if (mind == kNone)
        return 1;

    Call(ctx, base, actor_behavior_begin, mind, 0u, 1u, 0u);
    if (newForm >= 0 && newForm < 3)
    {
        // For how long it can't do this again: the globals have a time for each form
        const uint32_t globals = Load32(kGameGlobalsTag);
        const bool hasTimes = globals != 0 && int32_t(Load32(globals + 200)) > 0;
        const double seconds = Real(hasTimes ? Load32(globals + 204) + 392 + uint32_t(newForm) * 4 : kUsualTime);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), ticks = frame.Address(0);
        Store64(ticks, uint64_t(int64_t(int32_t(ticksPerSecond))));  // (left there by the original)
        Store32(ticks, ToWhole(Single(seconds * ToReal(ticksPerSecond) + Real(kHalf))));
        Store16(Actor(ctx, mind) + 1156, Load32(ticks));
    }
    else if (const uint32_t itsUnit = Load32(Actor(ctx, mind) + 20); itsUnit != kNone)
        Call(ctx, base, unit_speak, itsUnit, kSpeechMorph, kNone, 13u, 0u, 0u);
    // When has it changed last? And may it go on to its next form?
    const uint32_t actor = Actor(ctx, mind);
    Store8(actor + 1164, 0);
    Store32(actor + 1152, Now());
    if (!True(wantsMore))
        return 1;
    Store8(actor + 1164, Load8(actor + 1165));
    if (Short(actor + kNextForm + 2) < 1 || Load8(actor + 822) != 0)
        ForgetNextForm(actor);
    return 1;
})

// Removes the flocks (birds, fish and other small creatures without a will of their own) whose part of the level isn't loaded any more.
//   In:  r3 parts: a bit for each part of the level that goes away
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820D3430, ai_groups_leave_parts_of_level, {
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kFlockSize = 76, kAreaSize = 72;
    constexpr uint32_t kAreas = 1548, kPartsOfLevel = 20;  // lists in the scenario: how many, +4 where
    const uint32_t scenario = Load32(kScenario), search = frame.Address(4);  // {the table, +4 the handle, +8 where it is}
    const auto AiIsThere = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    if (AiIsThere())
    {
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        Store32(search, TlsSlot(ctx, tls::kFlocks));
    }
    uint32_t result = parts;
    while (AiIsThere())
    {
        // {.., +2 its area, .., +8 its first creature}
        const uint32_t flock = Call(ctx, base, data_iterator_next, search), handle = Load32(search + 4);
        Store32(frame.Address(0), flock);
        Store32(frame.Address(16), handle);
        if (flock == 0)
            return 0;
        // In which part of the level is its area?
        const auto MustGo = [&] {
            const int32_t area = Short(flock + 2);
            if (area < 0 || area >= int32_t(Load32(scenario + kAreas)))
                return true;
            const int32_t part = Short(Load32(scenario + kAreas + 4) + uint32_t(area) * kAreaSize + 6);
            return part < 0 || part >= int32_t(Load32(scenario + kPartsOfLevel)) || (ShiftBit(uint32_t(part)) & parts) != 0;
        };
        if (!MustGo())
        {
            result = flock;
            continue;
        }
        // Delete its creatures, one after the other. Each knows the next one, if it is linked in the way that flocks use (kind 1)
        for (uint32_t creature = Load32(TlsElement(ctx, tls::kFlocks, handle, kFlockSize) + 8); creature != kNone;)
        {
            const uint32_t data = Data(ctx, creature), link = data + SignedShort(data + 374);  // {its flock, +4 the next creature}
            uint32_t next = kNone;
            if (Load32(data + 368) == 1 && link != 0)
            {
                next = Load32(link + 4);
                // Take it out: the flock now begins with the next one
                Store32(flock + 8, next);
                Store32(link, kNone);
            }
            Call(ctx, base, object_delete_at_once, creature);
            creature = next;
        }
        result = Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kFlocks), handle);
    }
    return result;
})

// Finds out whether a character can get at a weapon or a piece of equipment that lies somewhere: is there a free line from its eyes, from
// its feet, or a little to the side of them? For all other things the answer is always yes.
//   In:  r3 unit: who wants to; r4 thing: what it wants to reach
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820D9CC8, player_can_reach_seat, {
    const uint32_t unit = ctx.r3.u32, thing = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    constexpr uint32_t kRightOfBody = 0x8200217C, kBesideThing = 0x82022838, kLeftOfBody = 0x8203384C;  // how far aside
    constexpr uint32_t kAnyDirection = 0x8203AB0C, kWallsOnly = 0x82F03B74, kHangsOn = 16;
    // Only for characters (kind of object 0), and only for weapons and equipment (kinds 2 and 3)
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) == 0 || (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, thing) + 3))) & 0xC) == 0)
        return 1;
    // Places, each three numbers. The hits of the two searches: {.., +32 which object}
    const uint32_t above = frame.Address(0), side = frame.Address(0), place = frame.Address(16), eyes = frame.Address(80), feet = frame.Address(128);
    const uint32_t thingRight = frame.Address(28), thingLeft = frame.Address(40), eyesRight = frame.Address(92), eyesLeft = frame.Address(104);
    const uint32_t feetRight = frame.Address(140), feetLeft = frame.Address(152), wallHit = frame.Address(176), hit = frame.Address(272);
    const double reachHeight = Real(Load32(Load32(kScenario) + 1920) + 16);
    Store16(hit + 32, kNone);
    // Where the unit stands and how tall it is
    const uint32_t heightAt = frame.Address(64);
    Call(ctx, base, biped_get_collision_pill, unit, feet, heightAt, frame.Address(56));
    CopyBytes(eyes, feet, 12);
    StoreFloat(eyes + 8, Single(Real(feet + 8) + Real(heightAt)));
    // A thing that hangs on something else stays where it is
    uint32_t root = thing;
    if (thing != kNone)
        for (uint32_t next = Load32(Data(ctx, root) + kHangsOn); next != kNone; next = Load32(Data(ctx, root) + kHangsOn))
            root = next;
    const bool isFixed = root != thing;
    Call(ctx, base, isFixed ? object_get_origin : object_get_center_of_mass, thing, place);
    CopyBytes(above, place, 8);
    StoreFloat(above + 8, Single(Real(place + 8) + reachHeight));
    // Is there a wall between two places?
    const auto IsBlocked = [&](uint32_t from, uint32_t to) {
        return True(Call(ctx, base, collision_test_between, h3::native::Whole{Load64(kWallsOnly)}, from, to, unit, thing, hit));
    };
    // The straight ways: from the eyes, from the feet, and from the eyes to a place a little above the thing
    if (!IsBlocked(eyes, place) || !IsBlocked(feet, place))
        return 1;
    const double zero = Real(kZero);
    if (reachHeight != zero && !isFixed && !IsBlocked(eyes, above))
        return 1;
    // No: look past the corners. A direction to the side of the way
    const double dx = Single(Real(place) - Real(feet)), dy = Single(Real(place + 4) - Real(feet + 4)), dz = Single(Real(place + 8) - Real(feet + 8));
    const double rise = Single(dz * zero);
    StoreFloat(side + 8, Single(dx * zero - Single(dy * zero)));
    StoreFloat(side, Single(dy - rise));
    StoreFloat(side + 4, Single(rise - dx));
    Call(ctx, base, vector3d_normalize, side);
    // The thing is straight above or below: any direction will do
    if (ctx.f1.f64 == zero)
        CopyBytes(side, kAnyDirection, 12);
    // Two places beside the thing, and two beside each end of the body
    Store16(wallHit + 32, kNone);
    const double right = Real(kRightOfBody), left = Real(kLeftOfBody), aside = Real(kBesideThing);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double aSide = Real(side + i), rightNow = Single(aSide * right), leftNow = Single(aSide * left);
        StoreFloat(thingRight + i, Single(aSide * aside + Real(place + i)));
        StoreFloat(thingLeft + i, -Single(aSide * aside - Real(place + i)));
        StoreFloat(eyesRight + i, Single(rightNow + Real(eyes + i)));
        StoreFloat(eyesLeft + i, Single(leftNow + Real(eyes + i)));
        StoreFloat(feetRight + i, Single(rightNow + Real(feet + i)));
        StoreFloat(feetLeft + i, Single(leftNow + Real(feet + i)));
    }
    // The places beside the thing may lie in a wall: then only as far as the wall, {.., +8 where it is}
    const uint32_t wallKinds = frame.Address(56);
    Store32(wallKinds, 0x24801);
    Store32(wallKinds + 4, 0);
    const uint64_t kinds = Load64(wallKinds);
    for (const uint32_t beside : {thingRight, thingLeft})
        if (True(Call(ctx, base, collision_test_between, h3::native::Whole{kinds}, place, beside, unit, thing, wallHit)))
            CopyBytes(beside, wallHit + 8, 12);
    // All four lines have to be blocked for the answer no
    return IsBlocked(eyesRight, thingRight) && IsBlocked(eyesLeft, thingLeft) && IsBlocked(feetRight, thingRight) && IsBlocked(feetLeft, thingLeft)
        ? 0 : 1;
})

// Asks for a number for each entry of a list and gives back the smallest one.
//   In:  r3 owner: whom to ask
//        r4 (64 bits) list: {how many, where they are}
//   Out: r3 = the smallest number, or the largest that there is if the list is empty
// (name unconfirmed)
H3_REPLACE_INT(820F17B8, list_get_smallest, {
    const uint32_t owner = ctx.r3.u32, callersPlace = ctx.r1.u32;
    const uint64_t list = ctx.r4.u64;
    const uint32_t count = uint32_t(list >> 32), entries = uint32_t(list);
    GuestFrame frame(ctx, base, 48);
    Store64(callersPlace + 24, list);  // (as the original does)
    int32_t smallest = 0x7FFFFFFF;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const int32_t number = int32_t(Call(ctx, base, tag_parent_distance, owner, Load32(entries + i * 4))); number < smallest)
            smallest = number;
    return uint32_t(smallest);
})

// Gives the drawing two pairs of numbers for the pictures it uses, and remembers them.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82151D98, draw_set_two_texture_sources, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t second = ctx.r4.u64;
    const uint64_t first = ctx.r3.u64;
    GuestFrame frame(ctx, base, 32);
    Store64(callersPlace + 16, first);
    Store64(callersPlace + 24, second);
    Call(ctx, base, render_set_view_part, callersPlace + 16);
    // Remember them, so that the same needn't be set twice
    Store64(kDrawnWindow, first);
    const uint32_t result = Call(ctx, base, device_set_rectangle, callersPlace + 24);
    Store64(kDrawnArea, second);
    return result;
})

// Makes the picture of 512 by 512 dots in which the drawn letters are kept, and prepares its two shaders. Without a graphics chip it does
// nothing.
//   Out: r3 = 1 when it worked
// (name unconfirmed)
H3_REPLACE_INT(8218A1E8, default_picture_make, {
    constexpr uint32_t kLetterShaders = 0x82730E38, kLetterPixelHigh = 0x827BBAFC;
    constexpr uint32_t kSize = 512, kStoreBytes = 0x2C28, kPictureBytes = 48, kHasTexture = 128, kFormat = 17;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    bool isMade = Load32(kGraphicsDevice) == 0;
    if (!isMade)
    {
        // The description of the picture {.., +4 (2 bytes) width, +6 (2 bytes) height, .., +14 (2 bytes) bits, .., +40 the texture, ..}
        const uint32_t picture = Call(ctx, base, RtlAllocateHeap, Call(ctx, base, library_global_get), 0u, kPictureBytes);
        if (picture != 0)
        {
            const uint32_t textureAt = frame.Address(0);
            Call(ctx, base, picture_head_make, picture, kSize, kSize, 0u, kFormat, 0u, 0u);
            Call(ctx, base, memory_fill, kLetterStore, 0u, kStoreBytes);
            Call(ctx, base, picture_make_empty_texture, textureAt, picture);
            if (const uint32_t texture = Load32(textureAt); texture != 0 && texture != kNone)
            {
                Store32(picture + 40, texture);
                Store16(picture + 14, Load16(picture + 14) | kHasTexture);
                Store32(kLetterMemory, picture);
                Store32(kLetterPicture, texture);
                // How large one dot is, as a part of the whole width and height
                const auto PutDotSize = [&](uint32_t to, uint32_t sizeAt) {
                    const uint32_t size = SignedShort(sizeAt);
                    Store64(frame.Address(0), uint64_t(int64_t(int32_t(size))));
                    StoreFloat(to, Single(Real(kOne) / ToReal(size)));
                };
                PutDotSize(kLetterPixel, picture + 4);
                PutDotSize(kLetterPixelHigh, picture + 6);
                isMade = true;
            }
        }
    }
    // No letter is drawn yet
    Call(ctx, base, letters_clear);
    if (isMade)
        Store8(kLetterStore, 1);
    // Both shaders are prepared in any case
    for (uint32_t shaderAt : { kLetterShaders, kLetterShaders + 4 })
        Call(ctx, base, letter_picture_make, Load32(shaderAt));
    Store8(kTextHasShadow, 0);
    return isMade ? 1 : 0;
})

// Gets the messages of the tool that measures how long the drawing takes: which measurements are on, and when a picture ends. Then all
// wanted numbers are sent to it.
//   In:  r3 message: which message
//        r4 which: a number that belongs to it
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821952B0, profiler_receive_event, {
    const uint32_t message = ctx.r3.u32, which = ctx.r4.u32;
    enum Message : uint32_t { kConnects = 0, kDisconnects = 1, kSwitchesOff = 16, kSwitchesOn = 17, kSetsNumber = 34, kFirstMark = 224,
        kLastMark = 226,
                       kPictureEnds = 255 };
    constexpr uint32_t kDeviceAt = 0x820006B8, kThousand = 0x82000DD8, kMeasurementsOn = 0x827CE41C;
    // The kinds of measurements {its bit, +4 the number that the tool knows it by, +8 the number that the device knows it by}
    constexpr uint32_t kMeasurements = 0x82722800, kMeasurementBytes = 12, kHowMany = 17, kPictureTime = 0x20000;
    constexpr uint32_t kCounters = 6, kCountersOn = 21608, kCounter1 = 21600, kCounter2 = 21604;  // one of them needs the device's help
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Without the measuring nothing is to be done
    const uint32_t device = Load32(Load32(kDeviceAt));
    if (device == 0 || Load32(device + 60) == 0 || Load64(device + 10880) == 0)
        return message;
    uint32_t last = message;
    switch (message)
    {
    case kConnects:
    case kDisconnects:
        // Begin anew with nothing switched on
        Store32(kMeasurementsOn, 0);
        Store32(device + kCountersOn, 0);
        break;
    case kSwitchesOff:
        Store32(kMeasurementsOn, Load32(kMeasurementsOn) & ~ShiftBit(which));
        if (which == kCounters)
            Store32(device + kCountersOn, 0);
        break;
    case kSwitchesOn:
        Store32(kMeasurementsOn, Load32(kMeasurementsOn) | ShiftBit(which));
        if (which == kCounters)
        {
            Store32(device + kCountersOn, 1);
            Store32(device + kCounter1, 0);
            Store32(device + kCounter2, 0);
        }
        break;
    case kSetsNumber:
        Store32(device + 21656, which);
        break;
    case kPictureEnds:
        // How long the last picture took, in thousandths of a second
        if ((Load32(kMeasurementsOn) & 1) != 0)
        {
            const double ticks = Single(double(Load32(device + 21556)));
            ctx.f1.f64 = Single(Single(ticks * Real(device + 21572)) * Real(kThousand));
            last = Call(ctx, base, profiler_send_number, kPictureTime);
        }
        for (uint32_t i = 0; i < kHowMany; ++i)
        {
            const uint32_t kind = kMeasurements + i * kMeasurementBytes;
            if ((Load32(kind) & Load32(kMeasurementsOn)) == 0)
                continue;
            // The first one gives its number in f1, and the second one takes it from there
            Call(ctx, base, device_get_measurement, device, Load32(kind + 8));
            last = Call(ctx, base, profiler_send_number, Load32(kind + 4));
        }
        break;
    default:
        // Marks in the orders for drawing. Only the thread that owns the list of orders may write into it; if it is full, a new part is begun
        if (message >= kFirstMark && message <= kLastMark && Load32(device + 21516) != 0)
        {
            last = Call(ctx, base, get_current_thread_id);
            if (Load32(device + 10888) != last)
                break;
            last = Load32(device + 48);
            if (last > Load32(device + 56))
                last = Call(ctx, base, device_begin_command_part, device);
            Store32(device + 48, last);
        }
        break;
    }
    return last;
})

// Hands a real number to the listener for measurements, if there is one.
//   In:  r3 kind: which number it is
//        f1 amount: the number
//   Out: r3 = what the listener answers
// (name unconfirmed)
H3_REPLACE_INT(82195470, profiler_send_number, {
    constexpr uint32_t kListenerAt = 0x820005E0, kTell = 24, kNumbers = 39, kIsReal = 0x2200000;
    const uint32_t kind = ctx.r3.u32;
    const double amount = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    StoreFloat(home + 28, amount);
    // The listener is a function of the measuring tool; on a console without it there is none
    const uint32_t listener = Load32(Load32(kListenerAt));
    uint32_t result = kind;
    // Two calls: first which number comes, then the number itself, with the same bits as a real number
    if (listener != 0)
        result = CallIndirect(ctx, base, Load32(listener + kTell), kNumbers, kind | kIsReal);
    if (const uint32_t listenerNow = Load32(Load32(kListenerAt)); listenerNow != 0)
        result = CallIndirect(ctx, base, Load32(listenerNow + kTell), kNumbers, Load32(home + 28));
    return result;
})

// Starts all parts of the program in the right order: the clock, the memory, the network, the threads for files, the loader of level
// data, and at the end the memory for sounds.
//   Out: r3 = 1
H3_REPLACE_INT(82197C70, program_initialize, {
    constexpr uint32_t kGameName = 0x820212F0, kBuildName = 0x8203ADE8, kUnknownSystem = 0x82044014, kStubEmpty = 0x825BEC98,
        kLargeStore = 0x8274B8A4, kInputMarks = 0x827D1DA8, kClockFrequency = 0x827DB1D8, kClockIsReady = 0x827DB1E0, kSystemStoreFree = 0x82949AA0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // What to do when a virtual function is missing: nothing
    Call(ctx, base, sub_8258DD40, kStubEmpty);
    Call(ctx, base, QueryPerformanceFrequency, kClockFrequency);
    if (Load64(kClockFrequency) != 49875000)
    {
        // The frequency of the console's clock
        Store64(kClockFrequency, 49875000);
    }
    Store8(kClockIsReady, 1);
    Call(ctx, base, threads_initialize);
    Call(ctx, base, locks_initialize);
    Call(ctx, base, game_state_memory_take);
    // 3 MB for the sounds
    const uint32_t soundMemory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x2F0000u, 3u);
    Store32(frame.Address(16), 0);
    Store32(kSoundMemory, soundMemory);
    Store32(kSoundUsed, 0);
    // Did another program hand something over?
    Call(ctx, base, __imp__XamLoaderGetLaunchDataSize, frame.Address(16));
    Call(ctx, base, build_find_out_kind);
    Call(ctx, base, storage_initialize);
    // 1.7 MB for the small things that the drawing needs in each picture: {where it begins, how much is left}
    const uint32_t drawMemory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x1B0000u, 2u);
    Store32(frame.Address(8), drawMemory);
    Store32(frame.Address(12), 0x1B0000);
    Store64(kSystemStore, uint64_t(drawMemory) << 32 | 0x1B0000);
    Store64(kSystemStoreFree, uint64_t(drawMemory) << 32 | 0x1B0000);
    // Messages of the console wait until the game allows them
    Call(ctx, base, __imp__XNotifyDelayUI, 0x7FFFFFFFu);
    if (Load8(kChecksRounding) != 0)
        Call(ctx, base, game_controlfp, 0x100001Fu, 0xFFFFFu);
    Call(ctx, base, async_work_initialize);
    Call(ctx, base, csstrncpy, frame.Address(32), kUnknownSystem, 160u);
    Store8(frame.Address(191), 0);
    // Say hello to the network
    Call(ctx, base, upload_initialize, kGameName, kBuildName, frame.Address(32));
    Store8(frame.Address(0), 0);
    // The shared state belongs to one thread at a time; this one may have it already
    if (TlsSlot(ctx, tls::kPreferences) == 0)
    {
        Call(ctx, base, lock_take, 57u);
        Store8(frame.Address(0), 1);
        Store32(tls::kPreferences + Load32(ctx.r13.u32), kSharedGameState);
    }
    Call(ctx, base, shared_state_initialize);
    Call(ctx, base, stored_settings_release, frame.Address(0));
    // The letters: first empty, then loaded from the disc
    Call(ctx, base, memory_fill, kFonts, 0u, 0x815Cu);
    Store32(kFontLanguage, kNone);
    Call(ctx, base, fonts_choose_language);
    Call(ctx, base, kept_files_check);
    Call(ctx, base, fonts_load, 0u);
    Call(ctx, base, font_files_initialize);
    Call(ctx, base, font_cache_initialize);
    Store8(kFonts, 1);
    Call(ctx, base, level_copies_initialize);
    const uint32_t store = Load32(kLargeStore);
    const uint32_t loaderMemory = CallMethod(ctx, base, store, 0, 0x8B63Fu, 0u);
    Store32(frame.Address(8), loaderMemory);
    Store32(frame.Address(12), 0x8B63F);
    Store64(kResourceStore, Load64(frame.Address(8)));
    const uint32_t afterStart = loaderMemory + 31;
    Call(ctx, base, memory_fill, afterStart & 0xFFFFFFE0, 0u, 0x8B620u);
    uint32_t loader = 0;
    if ((afterStart & 0xFFFFFFE0) != 0)
    {
        // The object that loads data of a level: 571 KB, at a place that can be divided by 32
        loader = Call(ctx, base, level_data_loader_construct, afterStart & 0xFFFFFFE0);
    }
    Store32(kDataLoader, loader);
    Call(ctx, base, level_data_loader_begin, loader);
    // The game state, the graphics chip, the controllers and the sound
    Call(ctx, base, game_state_memory_initialize);
    Call(ctx, base, rasterizer_create);
    Call(ctx, base, memory_fill, kInputState, 0u, 360u);
    const uint32_t marks = Load16(kInputMarks);
    Store8(kInputState, 1);
    Store16(kInputMarks, marks | 1);
    Call(ctx, base, input_update);
    Call(ctx, base, sound_initialize);
    const uint32_t smallMemory = Call(ctx, base, physical_memory_take_piece, 1u, 0u, 0x4B000u, 0u);
    Store32(kFilmPackMemory, smallMemory);
    return 1;
})

// The opposite of the start: ends all parts of the program and gives their memory back.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82197F30, program_dispose, {
    GuestFrame frame(ctx, base, 48);
    // In the opposite order of program_initialize: what began last ends first
    Call(ctx, base, game_state_memory_release);
    if (Load32(kFilmPackMemory) != 0)
        Store32(kFilmPackMemory, 0);
    Call(ctx, base, sound_dispose);
    // The loader for data of the level, and the memory that it has handed out
    Call(ctx, base, data_dispose, Load32(Load32(kDataLoader) + 176336));
    Store32(kLevelStore, 0);
    Store32(kMemoryUsers, 0);
    Call(ctx, base, data_loader_dispose);
    const uint32_t isReady = Load8(kFonts);
    Store32(kStoreUsers, 0);
    // The files that are kept, and the letters
    if (isReady != 0)
    {
        Call(ctx, base, font_file_close);
        Call(ctx, base, font_cache_dispose);
        Store8(frame.Address(0), 0);
        // The letters belong to one thread at a time; take them, if this one doesn't have them yet
        if (TlsSlot(ctx, tls::kFontCache) == 0)
        {
            Call(ctx, base, lock_take, 37u);
            Store8(frame.Address(0), 1);
            Store32(tls::kFontCache + Load32(ctx.r13.u32), kLettersInPicture);
        }
        const uint32_t fontFile = Load32(kFontBlocks);
        Barrier();
        if (fontFile != 0)
        {
            Call(ctx, base, font_files_close);
            Barrier();
            Exchange(base, kFontBlocks, 0u);
        }
        Call(ctx, base, font_lock_release, frame.Address(0));
    }
    Call(ctx, base, memory_fill, kFonts, 0u, 0x815Cu);
    // Wake up the thread number 4 so that it sees that it has to end, and wait for it
    Call(ctx, base, SetEvent, Load32(kProgramEvent));
    Call(ctx, base, thread_ask_to_end, 4u, kNone);
    Call(ctx, base, ResetEvent, Load32(kProgramEvent));
    Call(ctx, base, memory_fill, kProgramTitle, 0u, 0x3970u);
    Call(ctx, base, rasterizer_release_all);
    // The memory for pictures and for sounds
    if (Load32(kGraphicsDevice) != 0)
    {
        const uint32_t pictureMemory = Load32(kViewTextureList);
        if (pictureMemory != 0)
        {
            Call(ctx, base, data_dispose, pictureMemory);
            Store32(kViewTextureList, 0);
        }
    }
    Store8(kRasterizerIsReady, 0);
    if (Load32(kSoundMemory) != 0)
    {
        Store32(kSoundMemoryIsLocked, 0);
        Store32(kSoundMemory, 0);
        Store32(kSoundUsed, 0);
        Store32(kSoundSum, 0);
    }
    return Call(ctx, base, threads_for_files_dispose);
})

// Here the game begins: it clears its own numbers, takes the memory, starts everything, runs the main loop until the game is left, and
// ends everything again.
//   Out: r3 = 0
H3_REPLACE_INT(82198338, main, {
    constexpr uint32_t kUsualFirst = 0x827DAF20, kUsualLast = 0x827DAF24, kKeepsCount = 0x827DAF28, kBlocksAreKept = 0x827DAF34,
                kBlockCount = 0x827DAF38, kBlockBytes = 0x827DAF3C;
    // The memory of the program goes from 0xA5470000 to 0xBFC00000 (here without the highest bits)
    constexpr uint32_t kFirstByte = 0x5470000, kLastByte = 0x1FC00000, kUserListBytes = 180, kLevelBytes = 20;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, crash_memory_make_writable);
    Call(ctx, base, memory_fill, kMemoryUsers, 0u, kUserListBytes);
    Store32(kKeepsCount, 1);
    Store32(kMemoryLevel, 0);
    Store32(kUsualFirst, kFirstByte);
    Store32(kUsualLast, kLastByte);
    Store32(kMemoryBegins, kFirstByte);
    Store32(kMemoryEnds, kLastByte);
    Store32(kBlocksAreKept, 1);
    Store32(kBlockCount, 0);
    Store32(kBlockBytes, 0);
    Call(ctx, base, sub_82582648, 0x40000u);
    // One level deeper in the use of the memory: it begins as a copy of the one above {where the free memory begins, +4 where it ends, ..}
    const uint32_t level = Load32(kMemoryLevel), borders = kMemoryBegins + level * kLevelBytes;
    Copy(borders + kLevelBytes, borders, kLevelBytes);
    Store32(kMemoryLevel, level + 1);
    // Start everything; the next call is the main loop
    if (True(Call(ctx, base, program_initialize)))
    {
        Call(ctx, base, main_loop_run);
        Call(ctx, base, program_dispose);
    }
    // Everything has ended: one level up again, and give the memory back
    Call(ctx, base, memory_leave_level, 1u);
    Call(ctx, base, memory_fill, kMemoryUsers, 0u, kUserListBytes);
    Call(ctx, base, XPhysicalFree, kFirstByte | 0xA0000000);
    return 0;
})

// Opens the place on the hard disk where the game keeps files for a while, 1 GB of it, and tests it by making a file there.
//   In:  r3 mayFormat: (byte) 1 = the place may be made new when it doesn't look right
//   Out: r3 = 1 when it can be used
H3_REPLACE_INT(821984D8, storage_open, {
    const uint32_t mayFormat = ctx.r3.u32;
    constexpr uint32_t kDrive = 0x82021314, kTestFile = 0x82021320;
    constexpr uint32_t kFormatWhenBroken = 15, kPieceBytes = 0x10000, kKilobytes = 0xFF000;
    constexpr uint32_t kWrite = 0x40000000, kMakeAlways = 2, kOrdinaryFile = 128;
    GuestFrame frame(ctx, base, 48);
    // It is open already: close it first
    if (Load8(kHasStorage) != 0)
    {
        Call(ctx, base, sub_825821A8);
        Store8(kHasStorage, 0);
    }
    const uint32_t allDisks = Call(ctx, base, sub_825821E8, 0u);
    const uint32_t error = Call(ctx, base, sub_82582158, allDisks | (True(mayFormat) ? kFormatWhenBroken : 0), kPieceBytes, kKilobytes);
    if (error != 0)
        return Load8(kHasStorage);
    // Is it there, and can a file be made in it? (sub_82581930 gives the last error, 0 = none)
    if (Call(ctx, base, sub_82581930) == 0 && Call(ctx, base, GetDiskFreeSpaceExA, kDrive, 0u, 0u, 0u) != 0)
    {
        const uint32_t file = Call(ctx, base, CreateFileA, kTestFile, kWrite, 0u, 0u, kMakeAlways, kOrdinaryFile);
        if (file != kNone)
        {
            Call(ctx, base, CloseHandle, file);
            if (Call(ctx, base, sub_82581930) == 0)
                Store8(kHasStorage, 1);
        }
    }
    if (const uint32_t isUsable = Load8(kHasStorage); isUsable != 0)
        return isUsable;
    // No: close it again
    Call(ctx, base, sub_825821A8);
    return Load8(kHasStorage);
})

// Finds out whether the game runs from its disc, and writes the answer into the log. The start settings say from what kind of place the
// program was started; without that setting it is a disc, too.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82198670, build_find_out_kind, {
    constexpr uint32_t kSettingName = 0x82021340, kDiscName = 0x82021344, kOtherDiscName = 0x8202134C;  // "GDFX", "UDFX": how files lie on a disc
    constexpr uint32_t kYes = 0x82021354, kNo = 0x82021358, kMessage = 0x8202135C, kTextBytes = 256;
    GuestFrame frame(ctx, base, 288);
    const uint32_t text = frame.Address(16);
    const uint32_t isThere = Call(ctx, base, sub_82580C98, kSettingName, 0u, 0u, 0u, 0u, 0u, text, kTextBytes);
    const bool isDisc = isThere == 0 || CompareTexts(text, kDiscName) == 0 || CompareTexts(text, kOtherDiscName) == 0;
    Store8(kRunsFromDisc, isDisc ? 1 : 0);
    return Call(ctx, base, status_line_print, kMessage, isDisc ? kYes : kNo);
})

// Looks whether a hard disk is there and opens the place for kept files. Without a memory unit of a certain kind it first tries without
// making it new.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82198780, storage_initialize, {
    constexpr uint32_t kYes = 0x82021354, kNo = 0x82021358, kMessage = 0x82021370, kStorageIsNew = 0x828A1EAE;
    GuestFrame frame(ctx, base, 64);
    uint32_t isFound = 0;
    // Holding a certain button on a controller while the game starts clears the place: buttons 4097 are A and up together
    for (uint32_t user = 0; user < 4; ++user)
    {
        // Is a controller of this kind connected?
        const uint32_t error = Call(ctx, base, XInputGetState, user, frame.Address(16));
        if (error == 0 && Load16(frame.Address(20)) == 4097)
        {
            isFound = 1;
            break;
        }
    }
    if (True(isFound))
    {
        const uint32_t openedNewAtOnce = Call(ctx, base, storage_open, 1u);
        if (True(openedNewAtOnce))
            Store8(kStorageIsNew, 1);
    }
    else
    {
        // Try to open what is there, else make it new
        const uint32_t opened = Call(ctx, base, storage_open, 0u);
        if (!True(opened))
        {
            const uint32_t openedNew = Call(ctx, base, storage_open, 1u);
            if (True(openedNew))
                Store8(kStorageIsNew, 1);
        }
    }
    const uint32_t isOpen = Load8(kHasStorage);
    uint32_t isOpenNow = isOpen;
    // It is open: old reports about crashes aren't needed any more
    if (isOpen != 0)
    {
        Call(ctx, base, crash_reports_delete_old);
        isOpenNow = uint32_t(Load8(kHasStorage));
    }
    const uint32_t answerText = True(isOpenNow) ? kYes : kNo;
    return Call(ctx, base, status_line_print, kMessage, answerText);
})

// Finds the room of the level in which a place lies, as two bytes: the part of the level and the room in it.
//   In:  r3 part: the part of the level to look in
//        r4 at: the place
//   Out: r3 = the part and the room, or 65535 and more when it lies outside
H3_REPLACE_INT(82198E60, place_get_cluster_reference, {
    const uint32_t part = ctx.r3.u32, at = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t shapes = Call(ctx, base, structure_bsp_get_resources, part);
    const uint32_t leaf = Call(ctx, base, bsp3d_find_leaf, shapes, 0u, at);
    // Outside of the level
    if (leaf == kNone)
        return kNone;
    Store8(frame.Address(0), part);
    Store8(frame.Address(1), Load8((Load32(TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)) + 52)) + leaf));
    return uint32_t(Load16(frame.Address(0)));
})

// Lets the loader for data of the level go on, up to three times, until it doesn't want to try again.
//   In:  r3 waits: whether it may wait for the drive
//   Out: r3 = whether it is done
// (name unconfirmed)
H3_REPLACE_INT(82198FD8, level_loader_run_steps, {
    const uint32_t waits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kLoadingFunctions = 0x8203BEBC, kTries = 3;
    constexpr uint32_t kLevel = 40, kWorker = 175664, kOrders = 175360, kWantsAllToEnd = 607, kAllHaveEnded = 175464, kGoesOn = 604;  // in the loader
    // What the loader tells about a try: {functions, +4 (byte) it is over, +5 the user has given up, +6 it has failed, +7 try again, +8 it was tried}
    const uint32_t told = frame.Address(0);
    for (uint32_t i = 0; i < kTries; ++i)
    {
        Store8(told + 4, 0);
        Store32(told, kLoadingFunctions);
        for (uint32_t at = 5; at <= 8; ++at)
            Store8(told + at, 0);
        // New orders for what is missing, if a level is loaded
        Call(ctx, base, stream_make_new, Load32(kDataLoader));
        if (const uint32_t loader = Load32(kDataLoader); Load32(loader + kLevel) != kNone)
        {
            if (True(CallMethod(ctx, base, Load32(loader + kWorker), 0)))
                Call(ctx, base, stream_loader_restart, loader + kOrders, 0u, True(waits) ? 1u : 0u, told);
            if (!True(waits))
                Store8(loader + kGoesOn, 1);
            // Somebody wanted all orders to end
            if (Load8(loader + kWantsAllToEnd) != 0)
            {
                Call(ctx, base, resource_loader_cancel_all, loader + kOrders);
                Store8(loader + kWantsAllToEnd, 0);
                Store8(loader + kAllHaveEnded, 1);
            }
        }
        // Did anything ask for another try?
        const bool isOver = Load8(told + 6) == 0 && Load8(told + 5) == 0 && Load8(told + 7) == 0;
        Store8(told + 8, 1);
        if (isOver)
        {
            Store32(told, kLoadingFunctions);
            return 1;
        }
        // Three times is enough: the disc can't be read, and the game goes back to the console's menu
        if (i + 1 >= kTries)
            return Call(ctx, base, game_stop_for_bad_disc);
        Store32(told, kLoadingFunctions);
    }
    return 0;
})

// Changes which parts of the level are loaded. First all parts of the game are told what goes away, then the loader gets the new parts,
// and at the end everybody is told what has come. When the loading fails, the old parts come back.
//   In:  r3 zone: the set of parts
//        r4 oldParts: a bit for each loaded part
//        r5 newParts: a bit for each part that is wanted
//        r6 designerZones: extra data that is wanted
//        r7 settings: what the loader has to know
//        r8 sixth: handed on
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(82199360, game_change_structure_bsps, {
    const uint32_t zone = ctx.r3.u32, oldParts = ctx.r4.u32, newParts = ctx.r5.u32, designerZones = ctx.r6.u32, settings = ctx.r7.u32;
    const uint32_t sixth = ctx.r8.u32;
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kTellWhatGoes = 0x82039800, kTellWhatComes = 0x82039804, kListeners = 92, kListenerSize = 48;
    // Only parts that the level has: one bit each, so 32 at most
    if (newParts != 0)
        if (const uint32_t partCount = Load32(Load32(kScenario) + 20); partCount < 32 && (newParts & ~(ShiftBit(partCount) - 1)) != 0)
            return 0;
    // 92 parts of the game want to know when something comes or goes
    const auto TellAll = [&](uint32_t list, auto... what) {
        for (uint32_t i = 0; i < kListeners; ++i)
            if (const uint32_t function = Load32(list + i * kListenerSize); function != 0)
                CallIndirect(ctx, base, function, what...);
    };
    // While parts come and go, the thread holds the loader, and the physics must stand still: that is what the counter is for
    const uint32_t held = frame.Address(0);
    const auto Hold = [&] { Store32(held, Call(ctx, base, resource_loader_hold_for_thread)); };
    const auto StopPhysics = [&](int32_t change) { Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + uint32_t(change)); };
    const bool isOther = oldParts != newParts;
    Call(ctx, base, game_zones_will_change, settings, isOther ? 1u : 0u);
    bool isTold = false;
    if (isOther)
    {
        // Tell everybody what goes away
        Hold();
        StopPhysics(1);
        TellAll(kTellWhatGoes, oldParts, newParts);
        Call(ctx, base, objects_remove_forge_parts);
        StopPhysics(-1);
        if (oldParts != 0)
        {
            Call(ctx, base, game_dispose_from_old_structure_bsp, oldParts & ~newParts);
            isTold = true;
        }
        Call(ctx, base, thread_scratch_release, held);
    }
    if (!isTold && Load32(kZoneSet) != kNone)
    {
        StopPhysics(1);
        Call(ctx, base, objects_zone_entries_reset);
        StopPhysics(-1);
    }
    // No sound may be read from the old parts
    Call(ctx, base, stream_set_no_level);

    // Note what is wanted: the set, the parts, and the extra data of designers and film scenes
    Store32(kZoneSet, zone);
    Store32(kActiveZonesExtra, Load32(settings + 8));
    Store32(kActiveParts, newParts);
    Store32(kActiveCinematics, Load32(settings + 12));
    Store32(kActiveZones, designerZones);
    Store32(kActiveCinematicsExtra, sixth);
    // Now the loader gets its orders
    const uint32_t masks = frame.Address(16);
    Call(ctx, base, structure_bsp_masks_get, masks);
    Call(ctx, base, scenario_get_current_zone_set_name);
    Call(ctx, base, data_store_set_zones, Load32(kDataLoader), 0u, 0u, masks);
    uint32_t result = 0;
    if (True(Call(ctx, base, level_loader_run_steps, 0u)))
        result = Call(ctx, base, game_zones_changed, settings);
    else
    {
        // It couldn't be read: no part is there now
        Store32(kZoneSet, kNone);
        Store32(kActiveParts, 0);
    }
    if (True(result))
    {
        if (newParts != 0 && isOther)
        {
            // Tell everybody what is new
            Hold();
            Store32(TlsSlot(ctx, kGame) + 4, Load32(kActiveParts));
            TellAll(kTellWhatComes, newParts & ~oldParts);
            Call(ctx, base, thread_scratch_release, held);
        }
        else if (zone != kNone)
        {
            Hold();
            StopPhysics(1);
            Call(ctx, base, visibility_active_portals_initialize_for_new_structure_bsp, 0u);
            StopPhysics(-1);
            Call(ctx, base, thread_scratch_release, held);
        }
    }
    Call(ctx, base, render_frame_time_update);
    return result;
})

// Ends the threads that work in the background: tells each one to stop, waits a second for it, and closes all locks.
H3_REPLACE_INT(8219A388, threads_for_files_dispose, {
    constexpr uint32_t kThreadHandles = 0x828A1F10, kThreadNumbers = 0x828A1F34, kMustEnd = 0x82949AB0, kLockObjects = 0x8294A328;
    constexpr uint32_t kThreads = 7, kLongestWait = 1000;
    GuestFrame frame(ctx, base, 80);
    // Tell each thread to stop, and wait until it is over. -1 means that there is no thread
    for (uint32_t at = 0; at < kThreads * 4; at += 4)
    {
        if (Load32(kThreadHandles + at) == kNone)
            continue;
        Exchange(base, kMustEnd + at, 1u);
        Call(ctx, base, signal_wait, Load32(kThreadHandles + at), kLongestWait);
        Call(ctx, base, CloseHandle, Load32(kThreadHandles + at));
        Store32(kThreadHandles + at, kNone);
        Store32(kThreadNumbers + at, kNone);
    }
    Exchange(base, kThreadsRun, 0u);
    Store8(kLocks, 0);
    // Close the locks, the signals that threads wake each other with, and the ones that count
    const auto CloseAll = [&](uint32_t first, uint32_t bytes, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i)
            Call(ctx, base, CloseHandle, Load32(first + i * bytes));
    };
    CloseAll(kLockObjects, 12, 3);
    CloseAll(kEventObjects, 12, 7);
    CloseAll(kCounterObjects, 48, 5);
    return ctx.r3.u32;
})

// Compares two texts without looking at large and small letters, at most a number of letters.
//   In:  r3 one, r4 other: the texts
//        r5 count: at most so many letters
//   Out: r3 = 0 when they are the same, 1 when the first comes later in the alphabet, -1 when it comes earlier
H3_REPLACE_INT(8219A608, ascii_strnicmp, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Small = [&](uint32_t at) { return Call(ctx, base, game_towlower, Signed8(Load8(at)) & 0xFFFF) & 0xFFFF; };
    for (uint32_t i = 0; i != count; ++i)
    {
        // The end of a text (0) comes before all letters
        const uint32_t letter = Small(one + i), otherLetter = Small(other + i);
        if (letter != otherLetter)
            return letter > otherLetter ? 1 : kNone;
        if (letter == 0)
            break;
    }
    return 0;
})

// Writes a text with numbers behind another one, as printf does. What doesn't fit is left out.
//   In:  r3 text: the text that gets longer
//        r4 size: how much room it has
//        r5 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(8219A738, csnzappendf, {
    const uint32_t text = ctx.r3.u32, size = ctx.r4.u32, format = ctx.r5.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 3);
    GuestFrame frame(ctx, base, 48);
    // Find the end of the text, and write behind it
    uint32_t end = text;
    while (Load8(end) != 0)
        ++end;
    // Only what is left of the room may be used; its last place is kept for the 0 that ends the text
    const uint32_t room = size - (end - text);
    Call(ctx, base, text_format_values, end, room - 1, format, moreArguments);
    Store8(end + room - 1, 0);
    return text;
})

// Mixes a number into a check sum, which makes a start for random numbers.
//   In:  r9 the number
//   Out: r3 = the new sum
// (name unconfirmed)
H3_REPLACE_INT(8219A8F0, random_noise_add, {
    const uint32_t number = ctx.r9.u32;
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store32(callersPlace + 68, number);
    const uint32_t sum = Call(ctx, base, crc_checksum_buffer, Load32(kGameStateSum), callersPlace + 68, 4u);
    Store32(kGameStateSum, sum);
    return sum;
})

// Takes the memory that the state of the game lives in and describes its parts: where each begins, how large it is, and which threads
// may see it. After that the place for the header of a saved game is made.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8219AA48, game_state_memory_initialize, {
    constexpr uint32_t kHeaderName = 0x8203AE28, kHeaderKind = 0x8203AE3C, kScratchName = 0x8203AE54, kHeaderWasAdded = 0x8219A960;
    constexpr uint32_t kWatchers = 0x8274B804, kWatchersOfPhysics = 0x8274B808;
    constexpr uint32_t kPieces = 0x828C49A8, kPieceBytes = 24;  // where the pieces below are described
    constexpr uint32_t kCopiesKept = 0x828C4A54;
    constexpr uint32_t kStateBytes = 3208;  // of kHeldStates
    constexpr uint32_t kScratchBytes = 0x4B000, kSavedBytes = 0x7E0000;
    GuestFrame frame(ctx, base, 48);

    // 300 KB in which a state is packed before it is sent over the network or written into a film. Nobody holds it yet
    Barrier();
    Exchange(base, kStateIsChanging, 0u);
    const uint32_t take = Load32(Load32(kMainMemory));
    Store32(kGameStateSum, kNone);
    const uint32_t memory = CallIndirect(ctx, base, take, kMainMemory, kScratchBytes, kScratchName, 0u, 0u, kStateIsChanging, 0x1F358u, kNone);
    Store32(kGameMemoryPhysical, memory);
    const uint32_t hasStorage = Load8(kHasStorage);
    Store32(kGameMemorySize, kScratchBytes);
    Store32(kPackedStoreUser, kGameStateMemory);
    Store32(kPackedStateData, 0);
    Store32(kPackedStateRoom, 0);
    Store8(kPackedState, 0);
    Store8(kPackedStateIsSent, 0);
    Store32(kPackedStateStep, 0);
    Store32(kPackedStateSize, 0);

    // With a hard disk the saved games go there, else into 8 MB of memory
    if (hasStorage == 0)
    {
        Store32(kSavedGameKind, 1);
        Store32(kSavedGameCopy, Call(ctx, base, physical_memory_take_piece, 1u, 0u, kSavedBytes, 0u));
    }
    else
    {
        Store32(kSavedGameKind, 2);
        Call(ctx, base, saved_game_files_open);
    }
    const uint32_t wholeState = Load32(kGameMemory), hasStorageNow = Load8(kHasStorage);
    Store32(kStateStoreUser, kSavedGameMemoryUser);
    Store32(kSavedStoreUser, kSavedGamePoolUser);
    // Two copies on a hard disk, or one in the memory
    Store32(kCopiesKept, (hasStorageNow != 0 ? 1u : 0u) + 1);

    // The memory for the state has six pieces, one behind the other. Each is described with 24 bytes: {bits (1: in use), who uses it, or NONE, which
    // kind of memory, where it begins, how large it is, a second user}
    const auto PieceAt = [](uint32_t which) { return kPieces + which * kPieceBytes; };
    struct Piece
    {
        uint32_t kind, bytes;
    };
    static constexpr Piece kSizes[] = { { 8, 0x10000 }, { 10, 0x200000 }, { 12, 0x1D0000 }, { 14, 0x400000 }, { 15, 0x400000 }, { 16, 0x400000 } };
    uint32_t place = wholeState;
    for (uint32_t i = 0; i < std::size(kSizes); ++i)
    {
        const uint32_t piece = PieceAt(i);
        Store32(piece, Load32(piece) | 1);
        Store32(piece + 4, kNone);
        Store32(piece + 8, kSizes[i].kind);
        Store32(piece + 12, place);
        Store32(piece + 16, kSizes[i].bytes);
        Store32(piece + 20, kNone);
        place += kSizes[i].bytes;
    }

    // The first four pieces have a list of the parts in them: the head of a saved game, the memory that all threads share, what is drawn, and what
    // isn't stored in films. {.., +80 a lock, +84 how many hold it, +88 the piece, +92 bits, +100 size, +104 how much is used, +108 how many parts,
    // +112
    // a number for the locks' order, +116 the first part, .., +3,192 who is told about changes, .., +3,204 which list it is}
    const auto BeginList = [&](uint32_t which, uint32_t order, uint32_t watchers) {
        const uint32_t list = kHeldStates + which * kStateBytes, piece = PieceAt(which);
        Store32(list + 88, piece);
        Store32(list + 100, Load32(piece + 16));
        Store32(list + 104, 0);
        Store32(list + 108, 0);
        Store32(list + 112, order);
        Store32(list + 116, 0);
        Store32(list + 3192, watchers);
        Store32(list + 3204, which);
        // From here on other threads may take it
        Barrier();
        Exchange(base, list + 80, 0u);
        Barrier();
        Exchange(base, list + 84, 0u);
        Store32(list + 92, Load32(list + 92) | 1);
    };
    BeginList(0, 7, kWatchers);
    BeginList(1, 9, kWatchers);
    BeginList(2, 11, kWatchersOfPhysics);
    BeginList(3, 13, kWatchers);
    // The last list goes on in the other two pieces
    Call(ctx, base, state_list_add, kMappingStatePart, PieceAt(4));
    Call(ctx, base, state_list_add, kMappingStatePart, PieceAt(5));
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, restricted_region_lock, i);

    // The first part of the first list: the head of a saved game
    constexpr uint32_t kHeadBytes = 0xF998, kPlaces = 124;
    const uint32_t head = Call(ctx, base, shared_buffer_add_part, kHeldStates, kHeaderKind, kHeaderName, kHeadBytes, 0u, kHeaderWasAdded, 0u, 0u);
    Store8(kSavedGames, 1);
    Store32(kGameStateHeader, Load32(kHeldStates + kPlaces + head * 24) + TlsSlot(ctx, tls::kHeapBases));
    return head;
})

// Loads a saved game from the disk: reads its header, tests whether it belongs to this level and wasn't changed, reads the 8 MB of the
// state and tells all parts of the game that everything is new.
//   In:  r3 file: where it is
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8219B760, game_state_load_from_storage, {
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 63968);
    constexpr uint32_t kStateInMemory = 0x8294A4F8, kStateSize = 0x7E0000, kEverything = 1028, kMemoryKind = 4;
    const uint32_t levelWasChanged = frame.Address(0), head = frame.Address(16);
    Store8(levelWasChanged, 0);
    Call(ctx, base, game_description_clear, head + 304);
    const auto Load = [&] {
        // The head. Is it a saved game at all, of this game, of this level, and of the same version?
        if (!True(Call(ctx, base, user_read_saved_game_head, file, head)) || !True(Call(ctx, base, saved_game_is_valid, head))
            || !True(Call(ctx, base, saved_game_matches_lobby, head)) || !True(Call(ctx, base, saved_game_prepare, head, 1u, 1u, levelWasChanged))
            || !True(Call(ctx, base, saved_game_matches, Load32(kGameStateHeader), head)))
            return false;
        // Is there memory to read it into first?
        const uint32_t memory = Call(ctx, base, big_memory_get, kMemoryKind, 2u, Load32(kSavedGameSize), kSavedGamePoolUser);
        Store32(kStateInMemory, memory);
        bool isGood = false;
        if (memory == 0)
        {
            // No: read it straight over the running state, and test it afterwards
            Call(ctx, base, game_memory_before_loading, kEverything);
            const uint32_t isRead = Call(ctx, base, user_read_saved_game, file, Load32(kGameMemory));
            isGood = True(Call(ctx, base, saved_game_check_code, 0u, 0u) & isRead);
            Call(ctx, base, delayed_work_run_all);
            Call(ctx, base, game_state_loaded_tell_all, kEverything);
        }
        else
        {
            // Only when all is right it replaces the running state
            isGood = True(Call(ctx, base, user_read_saved_game, file, memory)) && True(Call(ctx, base, saved_game_check_code, memory,
                0u));
            if (isGood)
            {
                Call(ctx, base, game_memory_before_loading, kEverything);
                Call(ctx, base, memory_copy, Load32(kGameMemory), memory, kStateSize);
                Call(ctx, base, delayed_work_run_all);
                Call(ctx, base, game_state_loaded_tell_all, kEverything);
            }
            Call(ctx, base, big_memory_release, kMemoryKind, Load32(kStateInMemory));
            Store32(kStateInMemory, 0);
        }
        return isGood;
    };
    if (Load())
    {
        if (Load32(kFilmFile) == 1)
            Call(ctx, base, film_write_first_state);
        Call(ctx, base, game_save_now);
        Store8(kGameWasLoaded, 1);
    }
    // The level was changed already, but the state couldn't be loaded: back to the menu
    else if (Load8(levelWasChanged) != 0)
        Call(ctx, base, main_request_menu);
    return ctx.r3.u32;
})

// Reads the header of a saved game and gives its main part back.
//   In:  r3 file: where it is
//        r4 out: gets 63,504 bytes
//   Out: r3 = 1 when it could be read
// (name unconfirmed)
H3_REPLACE_INT(8219C310, saved_game_read_header, {
    const uint32_t file = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 63936);
    // Read the front part, and hand on what stands behind the first 304 bytes
    Call(ctx, base, game_description_clear, frame.Address(304));
    const uint32_t isRead = Call(ctx, base, user_read_saved_game_head, file, frame.Address(0));
    if (True(isRead))
    {
        Call(ctx, base, memory_copy, out, frame.Address(304), 0xF810u);
        return 1;
    }
    return 0;
})

// What the thread for reading and writing files does all the time: it takes the first task from the list, lets it work a bit, and puts
// it back or ends it.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8219ED90, async_work_function, {
    constexpr uint32_t kTaskNow = 0x827D1D94, kGoesOn = 0, kIsDone = 1;  // (the last two: what a task answers)
    constexpr uint32_t kListLock = 1, kFreeLock = 0;
    GuestFrame frame(ctx, base, 64);
    uint32_t last = ctx.r3.u32;
    while (Load32(kThreadsMustEnd + TlsSlot(ctx, tls::kThreadIndex) * 4) != 1)
    {
        // Sleep until there is something to do
        Call(ctx, base, wait_list_enter, 0u);
        Call(ctx, base, lock_take_and_wait, kListLock);
        const uint32_t task = Load32(kFileTasksFirst);
        Add(base, kWorkLockDepth, -1);
        last = Call(ctx, base, mutant_release, Load32(kWorkLockHandle));
        Store32(kTaskNow, task);
        if (task == 0)
            continue;
        // A task {.., +8 what it needs, .., +300 its function, +304 where to tell that it is done, +308 the next task}
        const uint32_t answer = CallIndirect(ctx, base, Load32(task + 300), task + 8);
        if (answer == kGoesOn)
        {
            // Not done yet: let others work
            Call(ctx, base, signal_release, 0u);
            last = Call(ctx, base, Sleep, 0u);
            continue;
        }
        // Whoever waits for it can see now that it is done
        if (answer == kIsDone)
            if (const uint32_t doneAt = Load32(Load32(kTaskNow) + 304); doneAt != 0)
            {
                Barrier();
                Exchange(base, doneAt, 1u);
            }
        // Out of the list, and back to the free entries
        Call(ctx, base, file_work_remove, Load32(kTaskNow));
        const uint32_t ended = Load32(kTaskNow);
        Call(ctx, base, lock_take_and_wait, kFreeLock);
        Store32(ended + 308, Load32(kFileTasksFree));
        Store32(kFileTasksFree, ended);
        Add(base, kWorkLocks, -1);
        last = Call(ctx, base, mutant_release, Load32(kWorkLocks + 4));
    }
    return last;
})

// Moves a waiting task to another place in the list by giving it another importance.
//   In:  r3 task: the number of the task
//        r4 priority: how important it is now
//   Out: r3 = 1 when the task was still there
H3_REPLACE_INT(8219EEE0, async_task_change_priority, {
    const uint32_t task = ctx.r3.u32, priority = ctx.r4.u32;
    constexpr uint32_t kTaskBytes = 312, kMostTasks = 25;  // {how important, +4 its number, .., +308 the next one}
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, lock_take_and_wait, 1u);
    // The lowest byte of the number says which entry it is; the rest tells whether the entry was used again since
    const uint32_t which = task & 0xFF, entry = kFileTasks + which * kTaskBytes;
    const bool wasThere = which < kMostTasks && Load32(entry + 4) == task;
    if (wasThere)
    {
        // Take it out of the list. Each entry only knows the next one, so look for the one that leads to it
        uint32_t linkAt = kFileTasksFirst;
        while (Load32(linkAt) != entry)
            linkAt = Load32(linkAt) + 308;
        Store32(linkAt, Load32(entry + 308));
        // And put it in where it belongs now
        Store32(entry, priority);
        Call(ctx, base, priority_list_insert, entry);
    }
    Add(base, kWorkLockDepth, -1);
    Call(ctx, base, mutant_release, Load32(kWorkLockHandle));
    return wasThere ? 1 : 0;
})

// Writes a check sum of 20 bytes as a text of letters and digits, which is used as the name of a file.
//   In:  r3 sum: the 20 bytes
//        r4 out: gets the text
//   Out: r3 = the text
H3_REPLACE_INT(8219F168, hash_get_file_name, {
    const uint32_t sum = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kEmptyText = 0x820009C0, kTwoDigits = 0x8203AEB8;  // "%02X"
    constexpr uint32_t kSumSize = 20, kRoom = 256;
    Call(ctx, base, csstrncpy, out, kEmptyText, kRoom);
    Store8(out + kRoom - 1, 0);
    // Two digits for each byte
    for (uint32_t i = 0; i < kSumSize; ++i)
        Call(ctx, base, csnzappendf, out, kRoom, kTwoDigits, uint32_t(Load8(sum + i)));
    return out;
})

// Tests with a public key whether a check sum was signed by the makers of the game. The key is in a section of the program itself.
// Without this, no map counts as a right one: each map file is checked in this way before it is loaded.
//   In:  r3 sum: the check sum
//        r4 signature: its signature, 256 bytes; it is changed
//   Out: r3 = 1 when it is right
H3_REPLACE_INT(8219F1D0, signature_is_right, {
    constexpr uint32_t kNameOfKey = 0x82001090;
    constexpr uint32_t kKeyBytes = 312, kKeyHead = 40;  // the section has a head before the key
    const uint32_t sum = ctx.r3.u32, signature = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The system fills these in: where the section is, and how large
    const uint32_t keyAt = frame.Address(0), keySizeAt = frame.Address(4);
    Store32(keyAt, 0);
    Store32(keySizeAt, 0);
    const uint32_t program = Call(ctx, base, module_find, 0u);
    if (program == 0 || Call(ctx, base, module_find_section, program, kNameOfKey, keyAt, keySizeAt) == 0)
        return 0;
    const uint32_t key = Load32(keyAt);
    if (key == 0 || Load32(keySizeAt) != kKeyBytes)
        return 0;
    // Decode the signature with the key. The console's functions want its 32 pieces of 8 bytes in the opposite order
    Call(ctx, base, __imp__XeCryptBnQw_SwapDwQwLeBe, signature, signature, 32u);
    if (Call(ctx, base, __imp__XeCryptBnQwNeRsaPubCrypt, signature, signature, key + kKeyHead) == 0)
        return 0;
    Call(ctx, base, __imp__XeCryptBnQw_SwapDwQwLeBe, signature, signature, 32u);
    // Is the check sum in it?
    return Call(ctx, base, __imp__XeCryptBnDwLePkcs1Verify, sum, signature, 256u) != 0 ? 1u : 0u;
})

// Reads what the console remembers between starts (settings, the last game) from a file, tests its check sum and puts right what isn't
// allowed. If there is no such file, a new one is made.
//   Uses {(byte) 1 if this was done before, +4 the open file, +8 the state: {check sum, 20 bytes, +24 its version, ..}, +0x2D020 a second copy
//   without the sum, which shows later whether something has changed, +0x5A008 the order to write, +0x5A00C "is done"}
//   In:  r3 none: given back when it was done before
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8219FE28, shared_state_initialize, {
    const uint32_t none = ctx.r3.u32;
    constexpr uint32_t kFileName = 0x8203AEC0, kNumberIsSet = 0x82084F90, kFileOpenTask = 0x821EEF30, kFileWriteTask = 0x821EF6C8;
    constexpr uint32_t kStateSize = 0x2D000, kSumSize = 20, kSummedAt = 24, kSummedSize = 0x2C190, kVersion = 34, kOrderSize = 288;
    GuestFrame frame(ctx, base, 185024);
    // Where these things are is asked anew each time, as in the original function
    const auto Kept = [&] { return TlsSlot(ctx, tls::kPreferences); };
    const auto File = [&] { return Load32(Kept() + 4); };
    const auto IsDone = [&] { return Kept() + 0x5A00C; };
    if (Load8(Kept()) != 0)
        return none;
    Store8(Kept(), 1);
    const auto IsOpen = [&] {
        const uint32_t file = File();
        return file != 0 && file != kNone;
    };
    const auto Wait = [&] { Call(ctx, base, wait_until_done, IsDone(), kNumberIsSet, 0u); };

    // Opens the file, or makes one. The order: {its path, 256 letters, +256 for reading and writing, .., +264 make it if there is none, +268 it is
    // read
    // from the beginning to the end, +272 where to put the open file, ..}
    const uint32_t order = frame.Address(48), kept = Kept(), isDone = IsDone();
    Call(ctx, base, memory_fill, order, 0u, kOrderSize);
    Call(ctx, base, csstrncpy, order, kFileName, 256u);
    Store8(order + 255, 0);
    Store32(order + 256, 0xC0000000);
    Store32(order + 260, 0);
    Store32(order + 264, 4);
    Store32(order + 268, 0x8000000);
    Store32(order + 272, kept + 4);
    Store8(order + 276, 0);
    Call(ctx, base, file_work_add, 9u, order, 8u, kFileOpenTask, isDone, 1u);
    Wait();

    // Reads the state and takes it over if it is right: false if it can't be used
    const auto Read = [&] {
        const uint32_t bytesRead = frame.Address(0), sum = frame.Address(16), state = frame.Address(624), summed = state + kSummedAt;
        Call(ctx, base, session_start_data_clear_first, state);
        Store32(bytesRead, 0);
        Call(ctx, base, file_work_begin, File(), state, kStateSize, 0u, 8u, 9u, bytesRead, IsDone());
        Wait();
        // Its check sum, made again, must be the same, and all of the file must have been read
        const bool isSumMade = True(Call(ctx, base, sha1_make, summed, kSummedSize, 1u, sum));
        if (Load32(summed) != kVersion || !isSumMade || CompareBytes(sum, state, kSumSize) != 0)
            return false;
        const uint32_t size = Load32(bytesRead);
        Barrier();
        if (size != kStateSize)
            return false;
        // Numbers that aren't allowed get their usual ones
        const auto Limit = [&](uint32_t number, uint32_t end, uint32_t usual) {
            if (Load32(number) >= end)
                Store32(number, usual);
        };
        Limit(state + 28, 12, kNone);
        Limit(state + 32, 12, kNone);
        Limit(state + 180584, 3, 0);
        Limit(state + 180580, 5, 2);
        Limit(state + 180576, 3, 1);
        Barrier();
        Exchange(base, IsDone(), 1u);
        Call(ctx, base, memory_copy, Kept() + 8, state, kStateSize);
        Call(ctx, base, memory_copy, Kept() + 0x2D020, Kept() + 8 + kSummedAt, kSummedSize);
        return true;
    };
    if (IsOpen() && Read())
        return ctx.r3.u32;

    // Make a new one, and begin to write it. The order: {file, how many bytes, from where in the file}
    Call(ctx, base, shared_state_clear);
    if (!IsOpen())
        return ctx.r3.u32;
    Call(ctx, base, noted_events_close);
    const uint32_t openFile = File(), whenDone = IsDone(), writeOrder = frame.Address(336);
    Call(ctx, base, memory_fill, writeOrder, 0u, kOrderSize);
    Store32(writeOrder, openFile);
    Store32(writeOrder + 4, kStateSize);
    Store32(writeOrder + 8, 0);
    const uint32_t task = Call(ctx, base, file_work_add, 5u, writeOrder, 8u, kFileWriteTask, whenDone, 1u);
    Store32(Kept() + 0x5A008, task);
    return task;
})

// Finds out when the file with the pictures and letters of the present language was written last.
//   In:  r3 out: gets the date
//   Out: r3 = 1 when the file is there
H3_REPLACE_INT(821A0390, language_file_get_date, {
    constexpr uint32_t kFontFolder = 0x8203AEF0, kFunctionName = 0x8203BAC8;
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    // Until the file is found, the date is 0
    Store8(out, 0);
    Store8(out + 1, 0);
    Store8(out + 2, 0);
    Store8(out + 3, 0);
    Call(ctx, base, file_reference_make, frame.Address(832), kFontFolder, 1u);
    Call(ctx, base, memory_copy, frame.Address(48), frame.Address(832), 264u);
    // The name of the file
    Call(ctx, base, language_file_get_name, Load32(kFontLanguage), frame.Address(576));
    Call(ctx, base, file_reference_set_name, frame.Address(48), frame.Address(576));
    Store8(frame.Address(320), 0);
    Call(ctx, base, memory_fill, frame.Address(321), 0u, 255u);
    SetToZero(out, 8);
    Call(ctx, base, path_make_full, uint32_t(Load16(frame.Address(54))), frame.Address(56), frame.Address(320), 256u);
    // Ask the drive
    const uint32_t isFound = Call(ctx, base, GetFileAttributesExA, frame.Address(320), 0u, frame.Address(0));
    if (isFound != 0)
    {
        // The time of the last writing, 8 bytes
        Store64(out, Load64(frame.Address(20)));
        return 1;
    }
    Call(ctx, base, file_error_report, kFunctionName, frame.Address(48), 0u, 0u);
    return 0;
})

// Looks whether the files of the menus on the hard disk are still those of this disc and this language. If not, they are thrown away and
// copied anew.
//   In:  r3 none: given back when there is no hard disk
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821A0498, kept_files_check, {
    const uint32_t none = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3520);
    constexpr uint32_t kFontFolder = 0x8203AEF0, kKeptFolder = 0x8203AF00, kAllFiles = 0x8203BAF8, kReferenceSize = 264;
    // Places on the stack: two dates, names of files, and what a search needs
    const uint32_t held = frame.Address(0), dateOnDisc = frame.Address(8), dateKept = frame.Address(16), folder = frame.Address(32);
    const uint32_t foundFile = frame.Address(304), from = frame.Address(576), to = frame.Address(848), name = frame.Address(1120);
    const uint32_t discFolder = frame.Address(1376), firstSearch = frame.Address(1648), nextSearch = frame.Address(2560);
    Store8(kFilesAreKept, 0);
    if (Load8(kHasStorage) == 0)
        return none;
    // The folder with the files of this language on the disc, and the one on the hard disk
    Call(ctx, base, file_reference_make, discFolder, kFontFolder, 1u);
    Call(ctx, base, file_reference_make, folder, kKeptFolder, 1u);
    // The date that was remembered at the last copying. (When only one thread runs, nothing is remembered)
    const auto IsOnlyThread = [&] { return Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == 3; };
    if (!IsOnlyThread())
    {
        Call(ctx, base, shared_state_begin_reading, held);
        Store64(dateKept, Load64(TlsSlot(ctx, tls::kPreferences) + 44));
        Call(ctx, base, stored_settings_release, held);
    }
    // Is it the same language and the same date, and is the folder there? Then all is well
    const uint32_t oldLanguage = Call(ctx, base, game_state_read_at_40), isFolderThere = Call(ctx, base, file_exists, folder);
    const uint32_t isDateRead = Call(ctx, base, language_file_get_date, dateOnDisc), dateOrder = Call(ctx, base, CompareFileTime, dateKept,
        dateOnDisc);
    if (Load32(kFontLanguage) == oldLanguage && dateOrder == 0 && True(isDateRead) && True(isFolderThere))
    {
        Store8(kFilesAreKept, 1);
        return dateOrder;
    }
    // Forget the old language first: if the console is switched off in between, everything is copied again
    if (Call(ctx, base, game_state_read_at_40) != kNone)
    {
        Call(ctx, base, game_state_write_at_40, kNone);
        Call(ctx, base, noted_events_close);
    }
    Call(ctx, base, noted_events_close);

    // Throw away all files that lie in the folder: look for the first one, delete it, and look again. If there is no folder, make it
    if (!True(Call(ctx, base, folder_make_all, folder)))
        return ctx.r3.u32;
    if (True(Call(ctx, base, file_exists, folder)))
    {
        const auto FindFile = [&](uint32_t search) {
            Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
            const bool isFound = True(Call(ctx, base, file_search_next, search, foundFile, 0u));
            Call(ctx, base, file_search_end, search);
            return isFound;
        };
        for (bool isFound = FindFile(firstSearch); isFound; isFound = FindFile(nextSearch))
            Call(ctx, base, file_delete, foundFile);
    }
    else if (!True(Call(ctx, base, file_create, folder)))
        return ctx.r3.u32;

    // Copy the file of this language from the disc
    Call(ctx, base, language_file_get_name, Load32(kFontLanguage), name);
    Call(ctx, base, memory_copy, from, discFolder, kReferenceSize);
    Call(ctx, base, file_reference_set_name, from, name);
    Call(ctx, base, memory_copy, to, folder, kReferenceSize);
    Call(ctx, base, file_reference_set_name, to, name);
    if (!True(Call(ctx, base, file_copy, from, to)))
        return ctx.r3.u32;
    // Remember the language and the date for the next start
    Call(ctx, base, game_state_write_at_40, Load32(kFontLanguage));
    if (!IsOnlyThread())
    {
        Call(ctx, base, shared_state_begin_reading, held);
        Store64(TlsSlot(ctx, tls::kPreferences) + 44, Load64(dateOnDisc));
        Store8(TlsSlot(ctx, tls::kPreferences) + 1, 1);
        Call(ctx, base, stored_settings_release, held);
    }
    Store8(kFilesAreKept, 1);
    return ctx.r3.u32;
})

// Puts together the name of a file for a language, such as "maps\fonts_de".
//   In:  r3 the language
//        r4 out: gets the name
//   Out: r3 = the name
// (name unconfirmed)
H3_REPLACE_INT(821A0890, language_file_get_name, {
    const uint32_t language = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kEnding = 0x8203AED8, kName = 0x8203AEE0, kBefore = 0x8203AF1C;  // ".bin", "font_package", "_"
    constexpr uint32_t kRoom = 256;
    Call(ctx, base, csstrncpy, out, kName, kRoom);
    Store8(out + kRoom - 1, 0);
    // English has nothing more in its name, the others have a short name for the language
    if (language != 0)
        if (const uint32_t shortName = Call(ctx, base, language_get_short_name, language, 1u); Load8(shortName) != 0)
        {
            Call(ctx, base, csnzappendf, out, kRoom, kBefore);
            Call(ctx, base, csnzappendf, out, kRoom, shortName);
        }
    return Call(ctx, base, csnzappendf, out, kRoom, kEnding);
})

// Gets a file of the menus ready: from the hard disk when a copy is there, else from the disc. The opening is done in the background.
//   In:  r3 file: its state: {name, +32 the open file, .., +312 the task, +316 whether it is waited for, +324 done}
//        r5 the name
//        r6 waits: whether to wait until it is open
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821A0AE0, kept_file_open, {
    constexpr uint32_t kFontFolder = 0x8203AEF0, kKeptFolder = 0x8203AF00, kFontsFileReadStep = 0x821A0C58;
    const uint32_t file = ctx.r3.u32, name = ctx.r5.u32, waits = ctx.r6.u32;
    GuestFrame frame(ctx, base, 336);
    Call(ctx, base, csstrncpy, file, name, 32u);
    Store8(file + 31, 0);
    Store32(file + 32, kNone);
    const uint32_t folder = Load8(kFilesAreKept) != 0 ? kKeptFolder : kFontFolder;
    const uint32_t reference = file + 37;
    // Folder and name
    Call(ctx, base, file_reference_make, reference, folder, 1u);
    Call(ctx, base, file_reference_set_name, reference, name);
    Barrier();
    // From now on the file counts as waited for; +324 becomes 1 when it is open
    Exchange(base, file + 316, 1u);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Store32(frame.Address(0), file);
    // A task to open it
    // It is more important (9 instead of 5) when somebody waits for it
    const uint32_t task = Call(ctx, base, file_work_add, True(waits) ? 9u : 5u, frame.Address(0), 7u,
        kFontsFileReadStep, file + 324, 1u);
    Store32(file + 312, task);
    uint32_t result = task;
    if (True(waits))
        return Call(ctx, base, kept_file_wait, file);
    return result;
})

// Waits until a file of the menus has been opened.
//   In:  r3 file: its state
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821A0BE0, kept_file_wait, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    const uint32_t file = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isWaitedFor = Load32(file + 316);
    Barrier();
    // Nothing is being opened
    if (isWaitedFor == 0)
        return file;
    const uint32_t isDone = Load32(file + 324);
    Barrier();
    // It is open already
    if (isDone != 0)
        return file;
    // Make its task the most important one, then wait
    Call(ctx, base, async_task_change_priority, Load32(file + 312), 9u);
    const uint32_t done = file + 324;
    return Call(ctx, base, wait_until_done, done, kNumberIsSet, 0u);
})

// Writes a text with numbers behind another one with wide letters; what doesn't fit in its 256 letters is left out.
//   In:  r3 text: the text that gets longer
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(82198168, usnzappendf, {
    const uint32_t text = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 48);
    const uint32_t length = Call(ctx, base, ustrnlen_256, text);
    const uint32_t lengthBytes = length << 1;
    const uint32_t end = lengthBytes + text;
    const uint32_t room = 256 - length;
    // Write behind its end, with the other arguments
    Call(ctx, base, crt_wide_print, end, room - 1, kNone, format, moreArguments);
    Store16((room << 1) + end - 2, 0);
    return text;
})
