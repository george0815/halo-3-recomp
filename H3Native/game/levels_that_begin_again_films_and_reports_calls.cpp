// Functions that begin a level again, keep players and films, send reports about crashes, and look things up in the lists of campaigns
// and levels.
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
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080320, input_update);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081AC8, level_load_ahead_step);
H3_GAME_FUNCTION(82081F88, path_is_absolute_outside_maps);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820845A8, content_list_find_part);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820D5310, game_dispose_from_old_structure_bsp);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(82198C98, level_is_loaded_already);
H3_GAME_FUNCTION(82198E00, level_unload);
H3_GAME_FUNCTION(82198F78, scenario_get_current_zone_set_name);
H3_GAME_FUNCTION(82198FD8, level_loader_run_steps);
H3_GAME_FUNCTION(82199260, zone_set_choose);
H3_GAME_FUNCTION(82199360, game_change_structure_bsps);
H3_GAME_FUNCTION(82199A80, structure_bsp_masks_get);
H3_GAME_FUNCTION(82199B30, language_pack_load);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821AAC60, intro_film_play_once);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AC878, memory_leave_level);
H3_GAME_FUNCTION(821AD2D8, crash_report_get_folder);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEA50, path_make_full);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821B05D8, level_data_loader_prepare_pieces);
H3_GAME_FUNCTION(821B3D08, data_store_set_zones);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821B7160, game_initialize_for_new_map);
H3_GAME_FUNCTION(821B7258, game_dispose_from_old_map);
H3_GAME_FUNCTION(821B7440, game_begin_place_objects_and_lights);
H3_GAME_FUNCTION(821B7538, game_begin_tell_session);
H3_GAME_FUNCTION(821B7828, game_options_make_map_valid);
H3_GAME_FUNCTION(821B8A00, level_start_script_from_command_line);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821D7AE0, players_add_again_after_level_change);
H3_GAME_FUNCTION(821DEF00, players_remember_in_options);
H3_GAME_FUNCTION(821DF078, weapon_remember_for_next_level);
H3_GAME_FUNCTION(821DF158, players_remember_weapons);
H3_GAME_FUNCTION(821E14F0, film_find_newest);
H3_GAME_FUNCTION(821E32F0, sprintf_128);
H3_GAME_FUNCTION(821E3508, main_request_next_game);
H3_GAME_FUNCTION(821E3E38, level_end_and_change_memory);
H3_GAME_FUNCTION(821E4018, level_load_first_data);
H3_GAME_FUNCTION(821E40F8, level_data_close);
H3_GAME_FUNCTION(821E4188, level_stage_begin);
H3_GAME_FUNCTION(821E4320, main_begin_menu);
H3_GAME_FUNCTION(821E43F0, level_start_in_memory);
H3_GAME_FUNCTION(821E4770, game_note_end_in_log);
H3_GAME_FUNCTION(821E4878, report_note_end);
H3_GAME_FUNCTION(821E4A40, report_write_history);
H3_GAME_FUNCTION(821E4F80, write_buffer_flush);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E5828, level_is_allowed_in_test_version);
H3_GAME_FUNCTION(821E62F8, campaign_description_read_file);
H3_GAME_FUNCTION(821E64C8, level_description_read_file);
H3_GAME_FUNCTION(821E66A0, campaign_description_take_over);
H3_GAME_FUNCTION(821E6B28, level_description_take);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E7FC0, content_file_begin_writing);
H3_GAME_FUNCTION(821E8370, stored_file_write_head_to);
H3_GAME_FUNCTION(821E84A8, list_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8750, stored_kind_get_text);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E8D88, film_head_is_in_order);
H3_GAME_FUNCTION(821E9CA8, stored_file_kind_get_name);
H3_GAME_FUNCTION(821EA1C0, stored_file_work_note_end);
H3_GAME_FUNCTION(821EAB50, stored_file_change_head);
H3_GAME_FUNCTION(821EB338, stored_file_text_write);
H3_GAME_FUNCTION(821EBA98, text_widen_1024);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ED3E0, stored_file_copy_begin);
H3_GAME_FUNCTION(821EDAA0, file_copy_step);
H3_GAME_FUNCTION(821EE928, stream_get_place);
H3_GAME_FUNCTION(821F0188, map_request_copy);
H3_GAME_FUNCTION(821F0370, map_get_ready_state);
H3_GAME_FUNCTION(821F06C0, loading_progress_begin);
H3_GAME_FUNCTION(821F6C58, random_seed_make);
H3_GAME_FUNCTION(8220EF68, movie_is_running);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82219D28, status_line_begin);
H3_GAME_FUNCTION(82219ED8, status_line_end);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221560, bitstream_write_bits_64);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(8227E448, film_file_open_from_store);
H3_GAME_FUNCTION(82283260, content_open_file_on_storage);
H3_GAME_FUNCTION(82283A98, content_catalogue_free_slots);
H3_GAME_FUNCTION(82283C38, content_catalogue_first);
H3_GAME_FUNCTION(82283CE0, content_catalogue_next);
H3_GAME_FUNCTION(822842E0, content_catalogue_create_item);
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284858, content_file_get_kind);
H3_GAME_FUNCTION(822848E0, content_file_get_name);
H3_GAME_FUNCTION(82284B30, content_file_get_description);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(82284CC0, content_file_get_path);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(82285448, stored_file_get_entry);
H3_GAME_FUNCTION(822856E0, content_file_check_head);  // content_file_does_822f6cb0
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(822F6900, content_entry_get_reference);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(82397B98, deflate);
H3_GAME_FUNCTION(82399238, inflate);
H3_GAME_FUNCTION(8239FC68, simulation_send_waiting_reset);
H3_GAME_FUNCTION(823A7FF8, upload_add);
H3_GAME_FUNCTION(823AD490, file_read_header_block);
H3_GAME_FUNCTION(823AD5A0, file_read_block);
H3_GAME_FUNCTION(823AD778, file_find_block);
H3_GAME_FUNCTION(823AD858, file_test_end_block);
H3_GAME_FUNCTION(823B0FA0, lobby_choose_level_of_campaign);
H3_GAME_FUNCTION(82450AC8, loading_picture_may_end);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(824835A0, string_id_get_text);
H3_GAME_FUNCTION(82484370, size_get_text);
H3_GAME_FUNCTION(824845F0, time_get_date_text);
H3_GAME_FUNCTION(82484760, time_print);
H3_GAME_FUNCTION(8254A620, ai_place_first_squads);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(826099D8, XNetRandom);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kReportIsRunning = 0x8296DF30;  // 1 while a report is sent
    constexpr uint32_t kReportIsOver = 0x8296DF34;  // 1 when it is over
    constexpr uint32_t kReportWorked = 0x8296DF38;  // 1 when it was received
    constexpr uint32_t kReportSent = 0x8296DF3C;  // how many bytes were sent
    constexpr uint32_t kReportSize = 0x8296DF40;  // how many there are
}

// Writes who takes part in a game into the settings of a game, so that the next level begins with the same players: up to 16 with their
// names, colors and what they press.
//   In:  r3 settings: gets the players
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821DEF00, players_remember_in_options, {
    const uint32_t settings = ctx.r3.u32;
    // in the settings
    constexpr uint32_t kConsoleBits = 58656, kAddresses = 58660, kOwnConsoleIsKnown = 58756, kOwnConsole = 58757, kPlayersAt = 58768;
    constexpr uint32_t kAddressBytes = 96, kPlayerSize = 296, kMostPlayers = 16, kLookSize = 272;
    GuestFrame frame(ctx, base, 48);
    const auto Globals = [&] { return TlsSlot(ctx, tls::kPlayersGlobals); };
    // Which consoles take part: one bit for each, their addresses, and which one is this
    Store32(settings + kConsoleBits, Load32(Globals() + 8));
    Call(ctx, base, memory_copy, settings + kAddresses, Globals() + 12, kAddressBytes);
    Store8(settings + kOwnConsoleIsKnown, Load8(Globals() + 108));
    CopyBytes(settings + kOwnConsole, Globals() + 109, 6);
    Call(ctx, base, memory_fill, settings + kPlayersAt, 0u, kMostPlayers * kPlayerSize);
    // Then the players
    const uint32_t found = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    uint32_t player = Call(ctx, base, data_iterator_next, search);
    Store32(found, player);
    for (uint32_t index = 0; player != 0 && index < kMostPlayers; ++index)
    {
        // {is there, +1 has left, +2 and +4 where they play, +8 the console's address, +14 the number of their account, +24 the look, their name in
        // it}
        const uint32_t out = settings + kPlayersAt + index * kPlayerSize;
        Store8(out, 1);
        Store8(out + 1, Load32(player + 4) >> 1 & 1);
        CopyBytes(out + 14, player + 8, 8);
        CopyBytes(out + 8, player + 20, 6);
        Store16(out + 2, Load16(player + 28));
        Store32(out + 4, Load32(player + 32));
        Call(ctx, base, memory_copy, out + 24, player + 80, kLookSize);
        player = Call(ctx, base, data_iterator_next, search);
        Store32(found, player);
    }
    return player;
})

// Notes for up to 4 players which weapons and grenades they hold, so that they have them again in the next level: the two that were used
// last come first.
//   In:  r3 out: gets 30 bytes for each player {(byte) 1 if this player has a character, +2 the first weapon, +10 the second, +18 the one in
//          the other hand (8 bytes each), +26 how many grenades of each of the four kinds}
//   Out: r3 = nothing of use
H3_REPLACE_INT(821DF158, players_remember_weapons, {
    constexpr uint32_t kMostPlayers = 4, kNoteBytes = 30, kFirst = 2, kSecond = 10, kOther = 18, kGrenades = 26;
    constexpr uint32_t kSeat = 582, kInHand = 602, kInOtherHand = 603, kWeapons = 608, kUsedAt = 624, kUnitGrenades = 652;  // of a unit
    constexpr uint32_t kPlaces = 4;  // for weapons, and kinds of grenades
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t search = frame.Address(4);
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), player);
        return player;
    };
    // Nothing is noted at first
    Call(ctx, base, memory_fill, out, 0u, kMostPlayers * kNoteBytes);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    uint32_t player = NextPlayer();
    for (uint32_t i = 0; player != 0 && i < kMostPlayers; ++i, player = NextPlayer())
    {
        const uint32_t note = out + i * kNoteBytes, unit = Load32(player + 40);
        if (unit == kNone)
        {
            Call(ctx, base, memory_fill, note, 0u, kNoteBytes);
            continue;
        }
        const uint32_t data = Data(ctx, unit);
        uint32_t first, second, other = kNone;
        if (SignedShort(data + kSeat) != kNone)
        {
            // They sit in something, with empty hands: of the four places for weapons, find the two that were used last
            const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
            const auto FindLatest = [&](uint32_t except) {
                uint32_t latest = kNone;
                int32_t shortest = 0x7FFFFFFF;
                for (uint32_t k = 0; k < kPlaces; ++k)
                {
                    const uint32_t weapon = Load32(data + kWeapons + k * 4);
                    const int32_t since = int32_t(now - Load32(data + kUsedAt + k * 4));
                    if (weapon == kNone || weapon == except || since >= shortest)
                        continue;
                    shortest = since;
                    latest = weapon;
                }
                return latest;
            };
            first = FindLatest(kNone);
            second = FindLatest(first);
        }
        else
        {
            // On foot: the weapon in the hand, the one in the other hand, and the one on the back
            const auto WeaponAt = [&](uint32_t placeAt) {
                const uint32_t place = Signed8(Load8(data + placeAt));
                return place != kNone ? Load32(data + kWeapons + place * 4) : kNone;
            };
            first = WeaponAt(kInHand);
            other = WeaponAt(kInOtherHand);
            second = Call(ctx, base, unit_get_first_other_weapon, unit);
        }
        // Note them; an empty place is 0
        const auto Note = [&](uint32_t weapon, uint32_t at) {
            if (weapon == kNone)
                Store16(note + at, 0);
            else
                Call(ctx, base, weapon_remember_for_next_level, weapon, note + at);
        };
        Note(first, kFirst);
        Note(other, kOther);
        Note(second, kSecond);
        CopyBytes(note + kGrenades, data + kUnitGrenades, kPlaces);
        Store8(note, 1);
    }
    return ctx.r3.u32;
})

// Opens the file of a saved film. A name without a folder belongs to the folder for films.
//   In:  r3 user: whose film it is
//        r4 name: the name of the file
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(821E0EF0, film_file_open, {
    constexpr uint32_t kBackslash = 0x8203CEF4, kFilmPath = 0x8203CF10, kFilmLastLetter = 0x8294E3EF, kFilmHeadMark = 0x8294E60D;
    const uint32_t user = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    // Only one film can be open
    if (Load32(kFilmFile) != kNone)
        return 0;
    Store8(frame.Address(0), 0);
    const uint32_t hasFolder = Call(ctx, base, csstrstr, name, kBackslash);
    // It is a whole path already
    if (hasFolder == 0)
    {
        const uint32_t path = frame.Address(0);
        Call(ctx, base, sprintf_128, path, kFilmPath, name);
    }
    else
    {
        const uint32_t path = frame.Address(0);
        Call(ctx, base, csstrncpy, path, name, 128u);
        Store8(frame.Address(127), 0);
    }
    // Only for reading, unless it is to be changed
    const uint32_t isOpen = Call(ctx, base, film_file_open_from_store, kFilmFile, frame.Address(0), user,
        uint32_t(Load8(kFilmMayWrite)));
    // Keep its name, at most 63 letters
    if (True(isOpen))
    {
        Call(ctx, base, csstrncpy, kFilm, name, 64u);
        Store8(kFilmLastLetter, 0);
        Store8(kFilmIsOpen, Load8(kFilmHeadMark));
        const uint32_t firstPicture = Call(ctx, base, stream_get_place, kFilmStream);
        Store32(kFilmFirstPlace, firstPicture);
        return isOpen;
    }
    // It didn't work: no film is open
    Store8(kFilm, 0);
    Store8(kFilmIsOpen, 0);
    Store32(kFilmFirstPlace, kNone);
    return isOpen;
})

// Looks through the folder for films for the one that was written last, and gives its path back.
//   In:  r3 out: gets the path
//   Out: r3 = 1 when there is one
H3_REPLACE_INT(821E14F0, film_find_newest, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kFilmEnding = 0x8203CEF8, kFilmFolder = 0x8203E674;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1776);
    // The file that was found and the best one until now, 272 bytes each, and when they were written
    const uint32_t foundTime = frame.Address(0), newestTime = frame.Address(8), found = frame.Address(16), newest = frame.Address(288),
                   folder = frame.Address(560), search = frame.Address(832);
    Call(ctx, base, file_reference_make, folder, kFilmFolder, 1u);
    // Look through the folder
    Call(ctx, base, file_search_begin, search, 0u, folder, kFilmEnding);
    bool isFound = false;
    while (True(Call(ctx, base, file_search_next, search, found, foundTime)))
    {
        // The first one, or one that is newer than the best one
        if (!isFound || int32_t(Call(ctx, base, CompareFileTime, foundTime, newestTime)) > 0)
        {
            Store64(newestTime, Load64(foundTime));
            Call(ctx, base, memory_copy, newest, found, 272u);
            isFound = true;
        }
    }
    Call(ctx, base, file_search_end, search);
    if (!isFound)
        return 0;
    // Its path, at most 256 letters
    Call(ctx, base, path_make_full, uint32_t(Load16(newest + 6)), newest + 8, out, 256u);
    return 1;
})

// Clears the state of the playing of films: normal speed, no jump, nothing recorded.
H3_REPLACE_INT(821E2E00, film_state_clear, {
    constexpr uint32_t kFilmFourthMark = 0x8295E5B3;
    ppc::FlushModeOff flushModeOff(ctx);
    // The camera, for which the viewer decides
    Store32(kFilmCameraBits, 0);
    SetToZero(kFilmCamera, 36);
    // Normal speed
    StoreFloat(kFilmSpeed, Real(kOne));
    Store8(kFilmHasEnded, 0);
    Store8(kFilmFourthMark, 0);
    Store8(kFilmSpeedIsSet, 0);
    // No jump, and no tick that is wanted, shown or run to
    Store32(kFilmJump, 0);
    Store32(kFilmJumpTick, kNone);
    Store32(kFilmShownTick, kNone);
    Store32(kFilmForwardTick, kNone);
    Store8(kFilmForwardIsJump, 0);
    Store32(kFilmTurnCameras, 0);
    Exchange(base, kFilmTick, 0u);
    Store8(kFilmHasProblem, 0);
    Store32(kFilmProblem, 0);
    return ctx.r3.u32;
})

// Writes a text with numbers, as printf does, into a place of 128 letters.
//   In:  r3 out: gets the text
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(821E32F0, sprintf_128, {
    const uint32_t out = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, out, 127u, format, moreArguments);
    Store8(out + 127, 0);
    return out;
})

// Begins the present level again from its start, without loading it from the disc: the players are noted, everything is ended, and the
// level begins with the same settings.
//   In:  r3 newRandom: whether the random numbers get a new start
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E3358, main_do_level_begin_again, {
    constexpr uint32_t kMapReset = 0x8203CF60;
    const uint32_t newRandom = ctx.r3.u32;
    GuestFrame frame(ctx, base, 63584);
    // Nobody else may draw meanwhile
    const uint32_t heldChip = Call(ctx, base, graphics_chip_take);
    Call(ctx, base, game_description_clear, frame.Address(32));
    Store8(kLevelIsKept, 1);
    Call(ctx, base, simulation_send_waiting_reset);
    Call(ctx, base, players_add_again_after_level_change);
    Call(ctx, base, game_note_end_in_log, kMapReset);
    // Keep the settings of the running game
    Call(ctx, base, memory_copy, frame.Address(32), TlsSlot(ctx, kGame) + 16, 0xF810u);
    if (True(newRandom))
    {
        const uint32_t randomStart = Call(ctx, base, random_seed_make);
        Store32(frame.Address(48), randomStart);
    }
    const uint32_t zone = SignedShort(frame.Address(328));
    const uint32_t parts = Load32(TlsSlot(ctx, kGame) + 4);
    const uint32_t scenario = Load32(kScenario);
    // +84 the groups of parts of the level, 36 bytes each {.., +12 and +16 which parts}
    const uint32_t extraParts = zone != kNone ? Load32(Load32(scenario + 88) + zone * 36 + 12) : 0;
    const uint32_t partsAtBeginSecond = Load32(TlsSlot(ctx, kGame) + 12);
    Store32(frame.Address(16), Load32(TlsSlot(ctx, kGame) + 8));
    Store32(frame.Address(20), partsAtBeginSecond);
    if (zone != kNone)
        Store32(frame.Address(24), Load32(Load32(scenario + 88) + zone * 36 + 16));
    else
        Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    // Give back all loaded parts of the level
    Call(ctx, base, game_change_structure_bsps, zone, parts, extraParts, 0u, frame.Address(16), 0u);
    const uint32_t heldLoader = Call(ctx, base, resource_loader_hold_for_thread);
    Store32(frame.Address(0), heldLoader);
    Call(ctx, base, game_dispose_from_old_structure_bsp, Load32(kActiveParts));
    Call(ctx, base, thread_scratch_release, frame.Address(0));
    // End the level
    Call(ctx, base, game_dispose_from_old_map);
    Call(ctx, base, memory_fill, kInputButtons, 0u, 240u);
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    // And begin it anew
    const uint32_t hasBegun = Call(ctx, base, level_start_in_memory, frame.Address(32));
    Store8(kLevelIsKept, 0);
    if (!True(hasBegun))
        Call(ctx, base, main_begin_menu);
    return Call(ctx, base, graphics_chip_release, heldChip);
})

// Goes on with the next level of the campaign after one was finished: finds its number and its file, and takes the players and their
// weapons with it.
//   Out: r3 = 1 when there is a next one
H3_REPLACE_INT(821E38B8, main_do_next_level, {
    constexpr uint32_t kNextLevel = 0x8203CFC4;
    GuestFrame frame(ctx, base, 64656);
    // +1120 the settings of the next game: at first those of this one
    Call(ctx, base, game_description_clear, frame.Address(1120));
    Store8(frame.Address(0), 0);
    Call(ctx, base, game_note_end_in_log, kNextLevel);
    Call(ctx, base, memory_copy, frame.Address(1120), TlsSlot(ctx, kGame) + 16, 0xF810u);
    // +28 of the settings the campaign, +32 the level, +36 the file's name, +318 where in the level it begins
    const uint32_t campaign = Load32(frame.Address(1148));
    if (campaign == kNone)
        return 0;
    // Which one comes after this level?
    const uint32_t nextLevel = Call(ctx, base, content_list_find_part, campaign, Load32(frame.Address(1152)));
    if (nextLevel == kNone)
        return 0;
    const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kCampaignLevels), nextLevel, frame.Address(256));
    if (True(isFound))
    {
        Call(ctx, base, csstrncpy, frame.Address(0), frame.Address(584), 256u);
        Store8(frame.Address(255), 0);
    }
    if (Load8(frame.Address(0)) == 0)
        return 0;
    Store32(frame.Address(1152), nextLevel);
    Store16(frame.Address(1438), 0);
    Call(ctx, base, csstrncpy, frame.Address(1156), frame.Address(0), 260u);
    Store8(frame.Address(1415), 0);
    Store8(frame.Address(1443), 0);
    // The settings for the next level
    const uint32_t randomStart = Call(ctx, base, random_seed_make);
    Store32(frame.Address(1136), randomStart);
    // The players, and what they hold
    Call(ctx, base, players_remember_in_options, frame.Address(1120));
    Call(ctx, base, players_remember_weapons, frame.Address(1452));
    const uint32_t levelOfCampaign = Call(ctx, base, lobby_choose_level_of_campaign, Load32(frame.Address(1148)), nextLevel,
        frame.Address(0), uint32_t(Load16(frame.Address(1438))), frame.Address(1452));
    // There is no lobby that could begin it: begin it here
    if (True(levelOfCampaign))
        return 1;
    Store16(frame.Address(1416), 0);
    Call(ctx, base, game_options_make_map_valid, frame.Address(1120));
    Call(ctx, base, main_request_next_game, frame.Address(1120));
    return 1;
})

// Loads the file of a level: waits until it is copied to the hard disk, shows the loading picture, opens the file and reads all that
// must be there from the beginning.
//   In:  r3 settings: the settings of the game
//   Out: r3 = 1 when it worked
// (name unconfirmed)
H3_REPLACE_INT(821E3A10, level_load_file, {
    const uint32_t settings = ctx.r3.u32;
    constexpr uint32_t kLastLevelKind = 0x8319A3F0, kCampaign = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t name = settings + 36, readyState = Call(ctx, base, map_get_ready_state, kNone, name);
    const bool isOnDiscOnly = readyState == 0 || readyState == 1;
    // One stage deeper in the memory: it begins with what the stage above has, 20 bytes each. What is added now can be given back later
    const auto BeginStage = [&](uint32_t levelState) {
        const uint32_t stage = Load32(kMemoryLevel);
        Copy(kMemoryBegins + (stage + 1) * 20, kMemoryBegins + stage * 20, 20);
        Store32(kMemoryLevel, stage + 1);
        Store32(kLevelState, levelState);
    };
    // It is still on the disc only: show that something is loaded
    if (isOnDiscOnly)
    {
        Call(ctx, base, level_end_and_change_memory, 0u);
        Call(ctx, base, level_stage_begin, 1u);
        BeginStage(6);
    }
    // Right after the start of the program the first film comes now. Without it, the way from one level of the campaign to the next is shown
    const bool filmRuns = True(Call(ctx, base, intro_film_play_once, 1u)) && Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0;
    if (!filmRuns)
    {
        if (Load32(kLastLevelKind) == kCampaign && Load32(settings) == kCampaign)
            Call(ctx, base, loading_progress_begin, name);
        Store32(kLastLevelKind, Load32(settings));
    }
    // A level from a downloaded packet
    if (True(Call(ctx, base, path_is_absolute_outside_maps, name)))
        Call(ctx, base, content_open_file_on_storage, name);
    // Copy it to the hard disk first; 3 means that it is there already
    uint32_t isReady = readyState == 3 ? 1 : 0;
    if (isOnDiscOnly)
    {
        isReady = Call(ctx, base, map_request_copy, kNone, name, 2u);
        Call(ctx, base, memory_leave_level, 5u);
        Store32(kLevelState, 0);
        Call(ctx, base, level_end_and_change_memory, settings);
    }
    uint32_t isLoaded = 0;
    if (True(isReady))
    {
        // Stage 1: a new part of the memory for it, stage 2: the tags are read, stage 3: it didn't work
        BeginStage(1);
        if (True(Call(ctx, base, level_is_loaded_already, Load32(settings + 28), Load32(settings + 32), name)))
        {
            // The first data of the level
            const uint32_t firstData = Call(ctx, base, level_load_first_data, settings);
            bool isRead = (firstData & 1) != 0;
            Store32(kLevelState, 2);
            Call(ctx, base, csstrncpy, kLevelName, name, 260u);
            Store8(kLevelIsLoading, 0);
            // Which parts of it are needed at the beginning? 36 bytes for each group of parts {.., +12, +16 and +24 bits for the parts}
            const uint32_t firstZone = SignedShort(settings + 296), scenario = Load32(kScenario);
            if (isRead && int32_t(firstZone) >= 0 && int32_t(firstZone) < int32_t(Load32(scenario + 84)))
            {
                const uint32_t masks = frame.Address(0);
                Call(ctx, base, structure_bsp_masks_get, masks);
                const uint32_t zone = Load32(scenario + 88) + firstZone * 36;
                Store32(masks + 20, Load32(masks + 20) | Load32(zone + 12));
                Store32(masks + 28, Load32(masks + 28) | Load32(zone + 24));
                Store32(masks + 24, Load32(masks + 24) | Load32(zone + 16));
                // Read them
                Call(ctx, base, scenario_get_current_zone_set_name);
                Call(ctx, base, data_store_set_zones, Load32(kDataLoader), 0u, 0u, masks);
                isRead = True(Call(ctx, base, level_loader_run_steps, 1u));
            }
            if (isRead)
                isLoaded = 1;
            else
                Store32(kLevelState, 3);
        }
        // It couldn't be read: put everything back
        if (isLoaded == 0)
        {
            if (Load32(kLevelState) == 3)
            {
                Call(ctx, base, level_data_close);
                Call(ctx, base, level_unload);
            }
            Call(ctx, base, memory_leave_level, 5u);
            Store32(kLevelState, 0);
        }
    }
    // Without a level the game can't go on
    if (isLoaded == 0)
        Call(ctx, base, game_stop_for_bad_disc);
    // Wait until the film between the levels is over
    Store32(kButtonsReadTime, Call(ctx, base, system_milliseconds));
    Call(ctx, base, input_update);
    Store8(kMovieMustStop, 1);
    while (True(Call(ctx, base, movie_is_running)))
    {
        Call(ctx, base, input_update);
        Call(ctx, base, level_load_ahead_step, Call(ctx, base, main_idle));
    }
    // The picture of loading ends
    if (Load8(kLoadingIsShown) == 0)
        return isLoaded;
    Store32(kLoadingStage, kNone);
    Store32(kLoadingLeftFirst, 0);
    Store32(kLoadingLeftSecond, 0);
    Store32(kLoadingLeftThird, 0);
    StoreFloat(kLoadingDone, Real(kOne));
    if (Load8(kLoadingPicture) != 0)
        while (!True(Call(ctx, base, loading_picture_may_end)))
            Call(ctx, base, main_idle);
    Store8(kLoadingIsShown, 0);
    Store32(kLoadingProgress, 0);
    return isLoaded;
})

// Loads the tag with the level and then the pieces of data that have to be there before the level can begin.
//   In:  r3 level: which level
//   Out: r3 = 1 when it worked
// (name unconfirmed)
H3_REPLACE_INT(821E4018, level_load_first_data, {
    const uint32_t level = ctx.r3.u32;
    constexpr uint32_t kPieceReader = 0x8203BBB0, kLoaderSettings = 0x82745D90;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t isLoaded = Call(ctx, base, language_pack_load), table = Load32(kSoundPieces);
    // +41 (byte): the table is in use; it begins empty
    Store8(table + 41, 1);
    Call(ctx, base, piece_store_reset, table);
    // The file's head {.., +16 how many sections it has, +20 where they are}: 8 bytes for each {its name, +4 where it is}. Look for "zone", the
    // section about groups of parts
    const uint32_t file = Load32(level), header = Load32(kTagTable), count = Load32(header + 16);
    uint32_t zoneSection = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t section = Load32(header + 20) + i * 8;
        if (Load32(section) == 0x7A6F6E65)
            zoneSection = Load32(section + 4);
    }
    if (zoneSection == kNone)
        return isLoaded & 1;
    // Two functions that read the pieces, and what they need
    Store32(frame.Address(0), 2);
    Store32(frame.Address(4), kLoaderSettings);
    const uint32_t loader = Load32(kDataLoader);
    Store32(frame.Address(0), kPieceReader);
    Call(ctx, base, level_data_loader_prepare_pieces, loader, header, file, zoneSection, h3::native::Whole{uint64_t(2) << 32 | kLoaderSettings},
        frame.Address(0));
    return isLoaded & 1;
})

// Begins a level that lies in memory: chooses the first group of its parts, loads it, and tells all parts of the game that a new level
// begins.
//   In:  r3 settings: the settings of the game
//   Out: r3 = 1 when it worked
// (name unconfirmed)
H3_REPLACE_INT(821E43F0, level_start_in_memory, {
    const uint32_t settings = ctx.r3.u32;
    constexpr uint32_t kMain = 0x8203B254, kGameStart = 0x8203CFA8;  // words
    constexpr uint32_t kFirstGroup = 296, kGroupCount = 84;          // in the settings; in the level
    enum : uint32_t { kCampaign = 1, kMultiplayer = 2, kMainMenu = 3 };
    GuestFrame frame(ctx, base, 128);
    const uint32_t least = frame.Address(48), most = frame.Address(52), four = frame.Address(64);
    // The group of parts to begin with, between 0 and the last one
    Store16(least, 0);
    Store16(most, Load32(Load32(kScenario) + kGroupCount) - 1);
    const uint32_t group = uint32_t(std::min(std::max(Short(settings + kFirstGroup), Short(least)), Short(most)));
    // Nothing is loaded yet, so there is nothing to give back (four zeros)
    const uint32_t heldChip = Call(ctx, base, graphics_chip_take);
    Call(ctx, base, game_initialize_for_new_map, settings);
    SetToZero(four, 16);
    Call(ctx, base, game_change_structure_bsps, group, 0u, 0u, 0u, four, 0u);
    Call(ctx, base, game_begin_place_objects_and_lights, 0u);
    Call(ctx, base, game_begin_tell_session);
    const bool isLoaded = True(Call(ctx, base, zone_set_choose, group));
    if (isLoaded)
    {
        // Only the console that leads the game puts characters into the level. For that time nothing that is loaded may be given up
        Call(ctx, base, level_start_script_from_command_line);
        const uint32_t hold = frame.Address(52);
        Store32(hold, Call(ctx, base, resource_loader_hold_for_thread));
        const uint32_t kind = Load32(TlsSlot(ctx, kGame) + 16);
        if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && (kind == kCampaign || kind == kMultiplayer))
            Call(ctx, base, ai_place_first_squads);
        Call(ctx, base, thread_scratch_release, hold);
        // A list with the words "game start" and "main". Nothing uses it here
        if (Load32(TlsSlot(ctx, kGame) + 16) != kMainMenu)
            Call(ctx, base, argument_list_initialize, four, 0u, kGameStart, 1u, kMain);
    }
    else
    {
        // It didn't work: end what has begun
        Call(ctx, base, game_dispose_from_old_map);
    }
    Call(ctx, base, graphics_chip_release, heldChip);
    return isLoaded ? 1 : 0;
})

// Is told by the network how much of a report was sent.
//   In:  r3 sent: bytes that were sent
//        r4 size: all bytes
// (name unconfirmed)
H3_REPLACE_INT(821E4828, report_note_progress, {
    const uint32_t sent = ctx.r3.u32, size = ctx.r4.u32;
    Barrier();
    Exchange(base, kReportSent, sent);
    Barrier();
    Exchange(base, kReportSize, size);
    return ctx.r3.u32;
})

// Is told by the network that the sending of a report is over.
//   In:  r3 worked: whether it was received
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4878, report_note_end, {
    const uint32_t worked = ctx.r3.u32;
    Barrier();
    // Three notes for the other threads; each is seen before the next one is written
    Exchange(base, kReportIsRunning, 0u);
    Barrier();
    Exchange(base, kReportIsOver, 1u);
    Barrier();
    Exchange(base, kReportWorked, (uint32_t(uint8_t(worked)) != 0 ? 1u : 0u));
    return Call(ctx, base, status_line_end);
})

// Writes a text for the screen that says how far the sending of a report is.
//   In:  r3 out: gets the text, 1024 letters
//   Out: r3 = 1
H3_REPLACE_INT(821E4900, report_get_text, {
    constexpr uint32_t kHundred = 0x82022BA4, kUploadDone = 0x8203D008, kUploadFailed = 0x8203D070, kUploading = 0x8203D0D8;
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (out == 0)
        return 1;
    Store8(out, 0);
    const uint32_t isOver = Load32(kReportIsOver);
    Barrier();
    // Is it over? Then the next answer says whether the makers have it
    if (isOver != 0)
    {
        const uint32_t worked = Load32(kReportWorked);
        Barrier();
        // Received, or not
        if (worked != 0)
        {
            Call(ctx, base, csnzappendf, out, 1024u, kUploadDone);
            return 1;
        }
        Call(ctx, base, csnzappendf, out, 1024u, kUploadFailed);
        return 1;
    }
    const uint32_t size = Load32(kReportSize);
    Barrier();
    // Nothing is known yet: 0 percent
    if (size == 0)
    {
        const double nothing = Real(kZero);
        const uint32_t percent = ToWhole(nothing);
        Store32(frame.Address(32), percent);
        Call(ctx, base, csnzappendf, out, 1024u, kUploading, percent);
        return 1;
    }
    // How many of the bytes are sent, in percent
    const uint32_t sent = Load32(kReportSent);
    Barrier();
    const uint32_t sizeNow = Load32(kReportSize);
    Barrier();
    Store64(frame.Address(40), uint64_t(int64_t(int32_t(sizeNow))));
    Store64(frame.Address(32), uint64_t(int64_t(int32_t(sent))));
    Store32(frame.Address(32), ToWhole(Single((Single(ToReal(sent) / ToReal(sizeNow))) *
        Real(kHundred))));
    Call(ctx, base, csnzappendf, out, 1024u, kUploading, Load32(frame.Address(32)));
    return 1;
})

// Writes the notes about the last steps of the program into a file next to a report about a crash.
//   Out: r3 = 1 when it worked
// (name unconfirmed)
H3_REPLACE_INT(821E4A40, report_write_history, {
    constexpr uint32_t kPathOfThree = 0x8203AF48, kUserInputFile = 0x8203CFE0, kHistoryEnd = 0x827DB5E9;
    constexpr uint32_t kForWriting = 2, kBufferSize = 4096;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4752);
    const uint32_t problem = frame.Address(0), file = frame.Address(16), folder = frame.Address(288), path = frame.Address(352);
    // {the file, +4 the buffer, +8 how large that is, +12 how much is in it}
    const uint32_t writer = frame.Address(624), buffer = frame.Address(640);
    // Make a file in the folder of the last crash, and open it
    Store32(problem, 0);
    Call(ctx, base, crash_report_get_folder, folder);
    for (uint32_t at = 4; at <= 12; at += 4)
        Store32(writer + at, 0);
    Call(ctx, base, sprintf_path, path, kPathOfThree, folder, frame.Address(320), kUserInputFile);
    Call(ctx, base, file_reference_make, file, path, 0u);
    bool isFine = True(Call(ctx, base, file_create, file)) && True(Call(ctx, base, file_open, file, kForWriting, problem));
    Store32(writer, file);
    Store32(writer + 4, buffer);
    Store32(writer + 8, kBufferSize);
    Store32(writer + 12, 0);
    // Write the whole text up to its end, and then what is still in the buffer
    Store8(kHistoryEnd, 0);
    if (isFine)
    {
        uint32_t length = 0;
        while (Load8(kReportHistory + length) != 0)
            ++length;
        isFine = True(Call(ctx, base, file_writer_write, writer, kReportHistory, length)) && True(Call(ctx, base, write_buffer_flush, writer));
    }
    Call(ctx, base, file_close, file);
    return isFine ? 1 : 0;
})

// Gives back which file belongs to the present report: the picture of the screen when the program ended.
//   In:  r4 out: gets the file
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821E4B98, report_get_file, {
    constexpr uint32_t kPathOfThree = 0x8203AF48, kScreenPicture = 0x8203B578;
    const uint32_t out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    Call(ctx, base, crash_report_get_folder, frame.Address(0));
    Call(ctx, base, sprintf_path, frame.Address(64), kPathOfThree, frame.Address(0), frame.Address(32), kScreenPicture);
    Call(ctx, base, file_reference_make, out, frame.Address(64), 0u);
    return 1;
})

// Keeps the notes about the last steps of the program, writes them into a file and sends that to the makers of the game.
//   In:  r3 text: the notes
//        r4 size: how long they are
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4C00, report_send_history, {
    constexpr uint32_t kPathOfThree = 0x8203AF48, kUserInputFile = 0x8203CFE0, kLevelsNoteChange = 0x821E4A28, kBeforeHistory = 0x827DB1E9,
        kHistoryIsSent = 0x827DB5EA;
    const uint32_t text = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 352);
    Call(ctx, base, csstrncpy, kReportHistory, text, size);
    // The end of the text, also if it was too long
    Store8(kBeforeHistory + size, 0);
    Call(ctx, base, report_write_history);
    // It belongs to the report of the last crash
    Call(ctx, base, crash_report_get_folder, frame.Address(0));
    Store8(kHistoryIsSent, 1);
    Call(ctx, base, sprintf_path, frame.Address(64), kPathOfThree, frame.Address(0), frame.Address(32), kUserInputFile);
    // Send it
    return Call(ctx, base, upload_add, 0u, frame.Address(64), 0u, kLevelsNoteChange, 0u);
})

// Begins to send a report about a crash: the program doesn't show anything else any more, and the network calls functions that note how
// far it is.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4CA8, report_send, {
    constexpr uint32_t kPathOfThree = 0x8203AF48, kScreenPicture = 0x8203B578, kMinidump = 0x8203CFF8, kUploadingText = 0x8203D120,
        kReportNoteProgress = 0x821E4828, kReportNoteEnd = 0x821E4878, kReportSendSecondPart = 0x821E4E30, kFirstStatusFunction = 0x827E879C;
    GuestFrame frame(ctx, base, 336);
    // The folder for this report, and how far it is
    Call(ctx, base, crash_report_get_folder, frame.Address(0));
    Barrier();
    Exchange(base, kReportIsRunning, 1u);
    Barrier();
    Exchange(base, kReportSent, 0u);
    Barrier();
    Exchange(base, kReportSize, 100u);
    Call(ctx, base, status_line_begin, kUploadingText);
    // The line on the screen that says what the program does: two functions can show it
    const uint32_t now = Call(ctx, base, system_milliseconds);
    if (Load8(kStatusIsShown) != 0)
    {
        const uint32_t isWaiting = Load8(kStatusIsQuiet);
        Store32(kStatusValueFirst, 0);
        Store32(kStatusValueSecond, now);
        if (isWaiting == 0)
        {
            const uint32_t showFirst = Load32(kFirstStatusFunction);
            if (showFirst == 0)
            {
                const uint32_t showSecond = Load32(kStatusReportFunction);
                if (showSecond != 0)
                    CallIndirect(ctx, base, showSecond, kStatusText, 0u, 0u, Load32(kStatusFunctionValue));
            }
            else
                CallIndirect(ctx, base, showFirst, kStatusText, 0u, 0u, Load32(kStatusOtherValue));
        }
    }
    uint32_t whenOver = 0;
    // Only the picture of the screen, or first a file with the state of the program and then the picture
    if (Load32(kReportsAreOff) == 0)
    {
        const uint32_t path = frame.Address(64);
        const uint32_t date = frame.Address(0);
        const uint32_t time = frame.Address(32);
        Call(ctx, base, sprintf_path, path, kPathOfThree, date, time, kScreenPicture);
        whenOver = kReportNoteEnd;
    }
    else
    {
        const uint32_t path = frame.Address(64);
        const uint32_t date = frame.Address(0);
        const uint32_t time = frame.Address(32);
        Call(ctx, base, sprintf_path, path, kPathOfThree, date, time, kMinidump);
        whenOver = kReportSendSecondPart;
    }
    // Send it in the background
    return Call(ctx, base, upload_add, 0u, frame.Address(64), kReportNoteProgress, whenOver, 0u);
})

// When the first part of a report was received, the second one is sent. Else the sending is over.
//   In:  r3 worked: whether the first part was received
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4E30, report_send_second_part, {
    constexpr uint32_t kPathOfThree = 0x8203AF48, kScreenPicture = 0x8203B578, kReportNoteProgress = 0x821E4828, kReportNoteEnd = 0x821E4878;
    const uint32_t worked = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    // The picture of the screen comes second. How far it is begins anew: 0 of 100
    if (True(worked))
    {
        Call(ctx, base, crash_report_get_folder, frame.Address(0));
        Barrier();
        Exchange(base, kReportSent, 0u);
        Barrier();
        // The size isn't known yet
        Exchange(base, kReportSize, 100u);
        Call(ctx, base, sprintf_path, frame.Address(64), kPathOfThree, frame.Address(0), frame.Address(32), kScreenPicture);
        return Call(ctx, base, upload_add, 0u, frame.Address(64), kReportNoteProgress, kReportNoteEnd, 0u);
    }
    Barrier();
    // It didn't work, so that is all
    Exchange(base, kReportWorked, 0u);
    Barrier();
    Exchange(base, kReportIsRunning, 0u);
    Barrier();
    Exchange(base, kReportIsOver, 1u);
    return Call(ctx, base, report_note_end, 0u);
})

// Gives back the tables of campaigns, levels and pictures. Before that it waits until nobody reads into them.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821E50F8, levels_dispose, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    GuestFrame frame(ctx, base, 32);
    uint32_t isBusy = 0;
    if (Load32(kLevelsTask) != kNone)
    {
        const uint32_t isDone = Load32(kLevelsTaskIsDone);
        Barrier();
        isBusy = isDone != 0 ? 0u : 1u;
    }
    // Wait for the task that reads them
    if (True(isBusy))
        Call(ctx, base, wait_until_done, kLevelsTaskIsDone, kNumberIsSet, 0u);
    Store8(kLevelsAreReady, 0);
    // +41 (byte): the table is in use
    Store8(Load32(kCampaigns) + 41, 0);
    Store8(Load32(kCampaignLevels) + 41, 0);
    Store8(Load32(kLevelPictures) + 41, 0);
    Store8(Load32(kMatchLevels) + 41, 0);
    // Give their memory back
    const uint32_t campaigns = Load32(kCampaigns);
    if (campaigns != 0)
        Call(ctx, base, data_dispose, campaigns);
    const uint32_t levels = Load32(kCampaignLevels);
    if (levels != 0)
        Call(ctx, base, data_dispose, levels);
    const uint32_t pictures = Load32(kLevelPictures);
    if (pictures != 0)
        Call(ctx, base, data_dispose, pictures);
    const uint32_t moreLevels = Load32(kMatchLevels);
    uint32_t lastResult = moreLevels;
    if (moreLevels != 0)
        return Call(ctx, base, data_dispose, moreLevels);
    return lastResult;
})

// Gives back which levels belong to a campaign.
//   In:  r3 campaign: the number of the campaign
//        r4 out: gets the numbers of the levels
//        r5 count: how many fit in, then how many there are
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821E5208, campaign_get_levels, {
    const uint32_t campaign = ctx.r3.u32, out = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Nothing = [&](uint32_t left) {
        Store32(count, 0);
        return left;
    };
    // Before the levels are known there are none
    if (Load8(kLevelsAreReady) == 0)
        return Nothing(campaign);
    // The descriptions are being read just now: nothing can be told
    if (Load32(kLevelsTask) != kNone)
    {
        const uint32_t isDone = Load32(kLevelsTaskIsDone);
        Barrier();
        if (isDone == 0)
            return Nothing(campaign);
    }
    if (campaign == kNone)
        return Nothing(campaign);
    // Look for the campaign {.., +4 its number, .., +392 the numbers of its levels} in the table
    BeginTableSearch(frame.Address(4), Load32(kCampaigns));
    uint32_t entry = 0;
    do
    {
        entry = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), entry);
        if (entry == 0)
            return Nothing(0);
    } while (Load32(entry + 4) != campaign);
    // Its levels, as many as there is room for. 0 or NONE ends the list
    const uint32_t room = Load32(count);
    if (int32_t(room) <= 0)
        return Nothing(entry);
    Call(ctx, base, memory_fill, out, kNone, room * 4);
    uint32_t found = 0;
    for (; int32_t(found) < int32_t(room); ++found)
    {
        const uint32_t level = Load32(entry + 392 + found * 4);
        if (level == 0 || level == kNone)
            break;
        Store32(out + found * 4, level);
    }
    Store32(count, found);
    return out;
})

// Copies the entry for a picture of a level, with its texts, when it is known.
//   In:  r3 picture: the number of the picture
//        r4 out: gets 1292 bytes
//   Out: r3 = 1 when it was found
// (name unconfirmed)
H3_REPLACE_INT(821E5330, level_picture_get, {
    const uint32_t picture = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(kLevelsAreReady) == 0 || picture == kNone)
        return 0;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 22u);
    Store32(frame.Address(4), Load32(kLevelPictures));
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    // Go through all entries of the table that are in use
    const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), entry);
    if (entry != 0)
    {
        uint32_t entryNow = entry;
        while (true)
        {
            // Not this one: go on
            // 1292 bytes for each {.., +4 its number, ..}
            if (Load32(entryNow + 4) != picture)
            {
                const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
                Store32(frame.Address(0), next);
                if (next == 0)
                    break;
                entryNow = next;
                continue;
            }
            Call(ctx, base, memory_copy, out, entryNow, 1292u);
            // Now the other threads may use it again
            Call(ctx, base, lock_release, 22u);
            return 1;
        }
        Call(ctx, base, lock_release, 22u);
        return 0;
    }
    Call(ctx, base, lock_release, 22u);
    return 0;
})

// Tells at which place in a campaign a level comes.
//   In:  r3 campaign: the number of the campaign
//        r4 level: the number of the level
//   Out: r3 = the place from 0 on, or none
H3_REPLACE_INT(821E5500, campaign_get_index_of_level, {
    const uint32_t campaign = ctx.r3.u32, level = ctx.r4.u32;
    GuestFrame frame(ctx, base, 944);
    if (Load8(kLevelsAreReady) == 0 || level == kNone)
        return kNone;
    // Only one thread at a time
    Call(ctx, base, lock_take, 22u);
    // Go through all campaigns {.., +4 the number, .., +392 the numbers of its levels, 64 at most}
    BeginTableSearch(frame.Address(4), Load32(kCampaigns));
    const auto NextCampaign = [&] {
        const uint32_t entry = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), entry);
        return entry;
    };
    uint32_t place = kNone;
    for (uint32_t entry = NextCampaign(); entry != 0 && int16_t(place) == -1; entry = NextCampaign())
    {
        if (Load32(entry + 4) != campaign)
            continue;
        // The right campaign: is it one of its levels? Looking up a level writes what is known of it: +4 is its number
        for (uint32_t i = 0; i < 64; ++i)
        {
            const uint32_t levelNow = Load32(entry + 392 + i * 4);
            if (levelNow == kNone)
                break;
            if (True(Call(ctx, base, level_table_find, Load32(kCampaignLevels), levelNow, frame.Address(16))) && Load32(frame.Address(20)) == level)
            {
                place = i;
                break;
            }
        }
    }
    // Others may look now
    Add(base, kLevelsLockDepth, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLevelsLock);
    return place;
})

// Counts how many levels the campaign of the game has.
//   In:  nothing
//   Out: r3 = how many
H3_REPLACE_INT(821E5620, campaign_count_levels, {
    constexpr uint32_t kOwnCampaign = 1, kLevels = 392, kMostLevels = 64;  // in a campaign: its number at +4, its levels
    GuestFrame frame(ctx, base, 48);
    if (Load8(kLevelsAreReady) == 0)
        return 0;
    // Only one thread at a time
    Call(ctx, base, lock_take, 22u);
    const uint32_t search = frame.Address(4);
    const auto NextCampaign = [&] {
        const uint32_t campaign = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), campaign);
        return campaign;
    };
    BeginTableSearch(search, Load32(kCampaigns));
    uint32_t campaign = NextCampaign(), levels = 0;
    while (campaign != 0 && Load32(campaign + 4) != kOwnCampaign)
        campaign = NextCampaign();
    // It has 64 places for the numbers of its levels; 0 and -1 are empty
    for (uint32_t i = 0; campaign != 0 && i < kMostLevels; ++i)
    {
        const uint32_t level = Load32(campaign + kLevels + i * 4);
        if (level != 0 && level != kNone)
            ++levels;
    }
    // Others may look now
    Add(base, kLevelsLockDepth, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLevelsLock);
    return levels;
})

// Gives back the usable level for multiplayer games with the smallest number.
//   Out: r3 = the number, or none
// (name unconfirmed)
H3_REPLACE_INT(821E5768, multiplayer_level_get_first, {
    GuestFrame frame(ctx, base, 48);
    if (Load8(kLevelsAreReady) == 0)
        return kNone;
    // No other thread may change the table meanwhile
    Call(ctx, base, lock_take, 22u);
    const uint32_t levelAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, Load32(kMatchLevels));
    const auto NextLevel = [&] {
        const uint32_t level = Call(ctx, base, data_iterator_next, search);
        Store32(levelAt, level);
        return level;
    };
    uint32_t smallest = kNone;
    for (uint32_t level = NextLevel(); level != 0; level = NextLevel())
    {
        // May it be used in this version of the game?
        const uint32_t number = Load32(level + 4);
        if (True(Call(ctx, base, level_is_allowed_in_test_version, number)) && (smallest == kNone || int32_t(number) < int32_t(smallest)))
            smallest = number;
    }
    Call(ctx, base, lock_release, 22u);
    return smallest;
})

// One step of the search for levels in downloaded packets on a storage device: opens one packet after the other and reads the
// descriptions in it. Each call does only a little, so that nothing stands still.
//   In:  r3 search: {+0 device (the number of a user, 0 to 3), +4 stage, +8 packet, +12 the search through the folder}
//   Out: r3 = 1 when the search is over
// (name unconfirmed)
H3_REPLACE_INT(821E5E18, levels_search_downloaded_step, {
    constexpr uint32_t kAnyFile = 0x8203BAF8, kCampaignEnding = 0x8203D190, kLevelEnding = 0x8203D19C, kDeviceWork = 0x82F03246;
    constexpr uint32_t kDeviceBytes = 672, kUserBytes = 2512, kUsers = 4;
    enum Stage : uint32_t
    {
        kWaitForDevice = 0,
        kNextPacket = 1,
        kOpenFolder = 2,
        kReadFile = 3,
        kGoToNextUser = 4,
        kIsOver = 5
    };
    const uint32_t search = ctx.r3.u32, stageAt = search + 4, packetAt = search + 8, user = Load32(search);
    const uint32_t device = kStoredFiles + user * kDeviceBytes;
    GuestFrame frame(ctx, base, 1120);
    switch (Load32(stageAt))
    {
    case kWaitForDevice:
        Store32(packetAt, kNone);
        // This user has no storage device: go on to the next one
        if (!True(Call(ctx, base, allocation_is_live, device)))
            Store32(stageAt, kGoToNextUser);
        else if (const int32_t work = Short(kDeviceWork + user * kDeviceBytes); work < 1 || work > 3)
            Store32(stageAt, kNextPacket);  // 1 to 3: it is still busy with something. Try again later
        break;
    case kNextPacket:
    {
        const uint32_t last = Load32(packetAt);
        Store32(stageAt, kGoToNextUser);
        const uint32_t packet = last == kNone ? Call(ctx, base, content_catalogue_first, device)
                                              : Call(ctx, base, content_catalogue_next, device, last);
        Store32(packetAt, packet);
        if (packet == kNone)
            break;
        // It has to be opened first. If it can't be, the next call tries the next one
        Store32(stageAt, kNextPacket);
        if (Call(ctx, base, content_file_get_kind, device, packet) == 0
            && True(Call(ctx, base, content_file_open, device, Load32(packetAt), 1u)))
            Store32(stageAt, kOpenFolder);
        break;
    }
    case kOpenFolder:
    {
        // It was opened: look into its folder
        const uint32_t packet = Load32(packetAt), folder = frame.Address(800);
        Store32(stageAt, kNextPacket);
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, 21u);
        uint32_t hasFolder = 0;
        if (True(Call(ctx, base, allocation_is_live, device)))
            if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, device, packet); entry != 0)
                hasFolder = Call(ctx, base, content_entry_get_reference, entry, folder);
        Add(base, kCatalogueLockDepth, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kCatalogueLock);
        if (True(hasFolder))
        {
            Call(ctx, base, file_search_begin, Load32(search + 12), 0u, folder, kAnyFile);
            Store32(stageAt, kReadFile);
        }
        else
            Call(ctx, base, content_file_let_go, device, Load32(packetAt), 1u);
        break;
    }
    case kReadFile:
    {
        // One file in each call: a description of a campaign or of a level, by the ending of its name
        const uint32_t file = frame.Address(16), path = frame.Address(288), ending = frame.Address(544);
        if (!True(Call(ctx, base, file_search_next, Load32(search + 12), file, frame.Address(0))))
        {
            // No more files: close the packet and go on to the next one
            Call(ctx, base, file_search_end, Load32(search + 12));
            Call(ctx, base, content_file_let_go, device, Load32(packetAt), 1u);
            Store32(stageAt, kNextPacket);
            break;
        }
        Call(ctx, base, file_reference_get_path, file, 1u, path);
        Call(ctx, base, file_reference_get_path, file, 8u, ending);
        if (Call(ctx, base, csstricmp, ending, kCampaignEnding) == 0)
            Call(ctx, base, campaign_description_read_file, file, path, 1u);
        else if (Call(ctx, base, csstricmp, ending, kLevelEnding) == 0)
            Call(ctx, base, level_description_read_file, file, path, 1u);
        break;
    }
    case kGoToNextUser:
    {
        // The next user who has a device: signed in, and not a guest
        uint32_t next = user;
        do
        {
            next = NextUser(next);
            Store32(search, next);
        } while (next != kNone
            && (!True(Call(ctx, base, user_is_present, kConsoleUsers + next * kUserBytes))
                || True(Call(ctx, base, user_is_online_guest, kConsoleUsers + next * kUserBytes))));
        Store32(stageAt, next >= kUsers ? kIsOver : kWaitForDevice);
        break;
    }
    }
    return Load32(stageAt) == kIsOver ? 1 : 0;
})

namespace
{
    // Reads a file that consists of blocks ("_blf") onto the stack, and looks for the one with the description. Each block begins with 12
    // bytes: its name, its size and its version. The last one, "_eof", holds the check number of the file.
    //   `stack`: the own part of the stack, from +32 on with room for `most` bytes, as many as the file may have
    //   Gives back where the wanted block begins, or 0 if something is wrong with the file. `isSwapped` gets 1 if the bytes of the file stand
    //   in the other order.
    uint32_t ReadDescription(PPCContext& ctx, uint8_t* base, uint32_t stack, uint32_t most, uint32_t file, uint32_t wantedName,
        uint32_t wantedVersion, uint32_t& isSwapped)
    {
        constexpr uint32_t kEndName = 0x5F656F66, kEndBytes = 273, kHeadBytes = 12, kSignedHash = 3;  // "_eof"
        const uint32_t isAtEndAt = stack + 16, sizeAt = stack + 20, isSwappedAt = stack + 24, contentAt = stack + 28, data = stack + 32;
        if (!True(Call(ctx, base, file_get_size_by_name, file, sizeAt)))
            return 0;
        const uint32_t size = Load32(sizeAt);
        if (size > most || !True(Call(ctx, base, file_read_bytes, file, size, 0u, data)))
            return 0;
        Store32(contentAt, 0);
        Store32(sizeAt, 0);
        Store8(isAtEndAt, 0);
        if (!True(Call(ctx, base, file_read_header_block, data, size, isSwappedAt, sizeAt)))
            return 0;
        isSwapped = Load8(isSwappedAt);
        // Gives back where the content of a block begins, or 0
        const auto Find = [&](uint32_t name, uint32_t version) {
            // Two more arguments go over the stack; the second gets 1 if this was the end of the file
            Store32(stack + 4, 0);
            Store32(stack + 12, isAtEndAt);
            const uint32_t isFound = Call(ctx, base, file_find_block, data, size, isSwapped, name, version, sizeAt, contentAt);
            return True(isFound) ? Load32(contentAt) : 0;
        };
        const uint32_t content = Find(wantedName, wantedVersion);
        if (content == 0 || content == kHeadBytes)
            return 0;
        const uint32_t end = Find(kEndName, 1);
        if (end == 0 || Load32(sizeAt) != kEndBytes || Load8(isAtEndAt) == 0)
            return 0;
        const uint32_t isRight = Call(ctx, base, file_test_end_block, data, size, isSwapped, end - kHeadBytes, kSignedHash);
        return True(isRight) ? content - kHeadBytes : 0;
    }
}

// Reads the description of a campaign from a file and takes it into the table, when its check number is right.
//   In:  r3 the file
//        r5 isDownloaded: whether it comes from a downloaded packet
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821E62F8, campaign_description_read_file, {
    constexpr uint32_t kCampaign = 0x636D706E, kVersion = 1, kMostBytes = 6316;  // "cmpn"
    const uint32_t file = ctx.r3.u32, isDownloaded = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6416);
    if (!True(Call(ctx, base, file_open, file, 1u, frame.Address(20))))
        return ctx.r3.u32;
    uint32_t isSwapped = 0;
    const uint32_t description = ReadDescription(ctx, base, frame.Address(0), kMostBytes, file, kCampaign, kVersion, isSwapped);
    if (description != 0)
        Call(ctx, base, campaign_description_take_over, description, isSwapped, 0u, isDownloaded);
    return Call(ctx, base, file_close, file);
})

// Reads the description of a level from a file and takes it into the table, when its check number is right.
//   In:  r3 the file
//        r4 folder: the folder in which it lies
//        r5 isDownloaded: whether it comes from a downloaded packet
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821E64C8, level_description_read_file, {
    constexpr uint32_t kLevel = 0x6C65766C, kVersion = 3, kMostBytes = 0x52E4;  // "levl"
    const uint32_t file = ctx.r3.u32, folder = ctx.r4.u32, isDownloaded = ctx.r5.u32;
    GuestFrame frame(ctx, base, 21328);
    if (!True(Call(ctx, base, file_open, file, 1u, frame.Address(20))))
        return ctx.r3.u32;
    uint32_t isSwapped = 0;
    const uint32_t description = ReadDescription(ctx, base, frame.Address(0), kMostBytes, file, kLevel, kVersion, isSwapped);
    if (description != 0)
        Call(ctx, base, level_description_take, description, isSwapped, folder, isDownloaded);
    return Call(ctx, base, file_close, file);
})

// Takes the description of a campaign into the table: name and text in the language of the console, and the numbers of its levels. In
// files with the other order of bytes each number is turned around.
//   In:  r3 description: what was in the file {.., +12 the number, +16 the marks, +20 the name in 12 languages, 64 letters each, +1556 the text
//          in 12 languages, 128 letters each, +4628 the numbers of 64 levels}
//        r4 swapsBytes: whether the bytes stand in the other order
//        r6 isDownloaded: whether it comes from a downloaded packet
//   Out: r3 = nothing of use
H3_REPLACE_INT(821E66A0, campaign_description_take_over, {
    constexpr uint32_t kCampaignBytes = 648, kNameLetters = 64, kTextLetters = 128, kLevels = 64;
    const uint32_t description = ctx.r3.u32;
    const bool swapsBytes = True(ctx.r4.u32), isDownloaded = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 64);
    const auto Word = [&](uint32_t address) { return swapsBytes ? __builtin_bswap32(Load32(address)) : Load32(address); };
    // Copies a text up to its end, or up to the last letter, which is always the end. Then each letter's two bytes are turned around
    const auto CopyText = [&](uint32_t to, uint32_t from, uint32_t letters) {
        for (uint32_t i = 0; i < letters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (letters - 1) * 2, 0);
        for (uint32_t i = 0; swapsBytes && i < letters; ++i)
            Store16(to + i * 2, __builtin_bswap16(Load16(to + i * 2)));
    };

    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 22u);
    const uint32_t index = Call(ctx, base, datum_new, Load32(kCampaigns));
    if (index != kNone)
    {
        // Ask only once which language is wanted
        if (Load32(kConsoleLanguage) == kNone)
            Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
        const uint32_t language = Load32(kConsoleLanguage);
        // Each campaign: {.., +2 marks (1 it was downloaded, 2 stands in the file), +4 number, +8 name, +136 text, +392 numbers of its levels}
        const uint32_t campaign = Element(Load32(kCampaigns), index, kCampaignBytes), levels = campaign + 392;
        Store16(campaign + 2, (isDownloaded ? 1 : 0) | (Word(description + 16) & 2));
        Store32(campaign + 4, Word(description + 12));
        CopyText(campaign + 8, description + 20 + language * kNameLetters * 2, kNameLetters);
        CopyText(campaign + 136, description + 1556 + language * kTextLetters * 2, kTextLetters);
        if (!swapsBytes)
            Call(ctx, base, memory_fill, levels, kNone, kLevels * 4);
        for (uint32_t i = 0; i < kLevels; ++i)
            Store32(levels + i * 4, Word(description + 4628 + i * 4));
    }
    Add(base, kLevelsLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLevelsLock);
})

// Begins to make a new file on a storage device, in the background. The caller looks into the given places for how it goes.
//   In:  r3 user: whose file
//        r4 name: its name
//        r5 kind: what kind of file
//        r6 hasWorked: gets 1 when it worked
//        r7 isDone: gets 1 when it is over
//        r8 file: gets the number of the file
//   Out: r3 = the number of the task
// (name unconfirmed)
H3_REPLACE_INT(821E7D88, stored_file_create_begin, {
    constexpr uint32_t kStoredFileMakeWork = 0x821EA230;
    const uint32_t user = ctx.r3.u32, name = ctx.r4.u32, kind = ctx.r5.u32, hasWorked = ctx.r6.u32, isDone = ctx.r7.u32, file = ctx.r8.u32;
    GuestFrame frame(ctx, base, 304);
    Barrier();
    // Nothing has happened yet. Other threads read these three, so each is seen before the next one is written
    Exchange(base, hasWorked, 0u);
    Barrier();
    Exchange(base, isDone, 0u);
    Barrier();
    Exchange(base, file, kNone);
    // What the task has to know: {+0 user, +4 kind, +8, +12 and +16 the three places, +20 the name, at most 127 letters}
    Store32(frame.Address(0), user);
    Store32(frame.Address(4), kind);
    Store32(frame.Address(8), hasWorked);
    Store32(frame.Address(12), isDone);
    Store32(frame.Address(16), file);
    for (uint32_t i = 0; i < 128; ++i)
    {
        const uint32_t letter = Load16(name + i * 2);
        Store16(frame.Address(20) + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(frame.Address(274), 0);
    // A task for the thread that works in the background
    return Call(ctx, base, file_work_add, 5u, frame.Address(0), 8u, kStoredFileMakeWork, isDone, 1u);
})

// Begins to delete a file on a storage device, in the background.
//   In:  r3 user: whose file
//        r4 file: the number of the file
//        r5 hasWorked: gets 1 when it worked
//        r6 isDone: gets 1 when it is over
//   Out: r3 = the number of the task
// (name unconfirmed)
H3_REPLACE_INT(821E7E70, stored_file_delete_begin, {
    constexpr uint32_t kStoredFileWorkIsOver = 0x821EA3F8;
    const uint32_t user = ctx.r3.u32, file = ctx.r4.u32, hasWorked = ctx.r5.u32, isDone = ctx.r6.u32;
    GuestFrame frame(ctx, base, 304);
    Barrier();
    // Nothing has happened yet; other threads read these
    Exchange(base, hasWorked, 0u);
    Barrier();
    Exchange(base, isDone, 0u);
    // What the task has to know, 16 bytes. It runs on the thread that works in the background
    Store32(frame.Address(0), user);
    Store32(frame.Address(4), hasWorked);
    Store32(frame.Address(8), isDone);
    Store32(frame.Address(12), file);
    return Call(ctx, base, file_work_add, 5u, frame.Address(0), 8u, kStoredFileWorkIsOver, isDone, 1u);
})

// Begins to change the name or the description of a stored file, in the background.
//   In:  r3 user: whose file
//        r4 file: the number of the file
//        r5 name: the new name, or 0
//        r6 text: the new description, or 0
//        r7 hasWorked: gets 1 when it worked
//        r8 isDone: gets 1 when it is over
//   Out: r3 = the number of the task, or none when nothing is to be changed
// (name unconfirmed)
H3_REPLACE_INT(821E7F08, stored_file_rename_begin, {
    constexpr uint32_t kStoredFileRenameWork = 0x821EA490;
    const uint32_t user = ctx.r3.u32, file = ctx.r4.u32, name = ctx.r5.u32, text = ctx.r6.u32, hasWorked = ctx.r7.u32, isDone = ctx.r8.u32;
    GuestFrame frame(ctx, base, 320);
    if (name == 0 && text == 0)
        return kNone;
    Barrier();
    // Nothing has happened yet; other threads read these
    Exchange(base, hasWorked, 0u);
    Barrier();
    Exchange(base, isDone, 0u);
    // What the task has to know, 24 bytes. It runs on the thread that works in the background
    Store32(frame.Address(0), user);
    Store32(frame.Address(4), file);
    Store32(frame.Address(8), name);
    Store32(frame.Address(12), text);
    Store32(frame.Address(16), hasWorked);
    Store32(frame.Address(20), isDone);
    return Call(ctx, base, file_work_add, 5u, frame.Address(0), 8u, kStoredFileRenameWork, isDone, 1u);
})

// Fills in the head of a file that is made from the running game, such as a film or a picture: name, who made it and when, and from
// which game.
//   In:  r3 newHead: gets the head
//        r4 second: only handed on
//        r5 kind
//        r6 name
//        r7 description
//        r8: only handed on
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E8CE0, stored_file_head_make_for_game, {
    const h3::native::Whole sixth{ctx.r8.u64};
    const uint32_t newHead = ctx.r3.u32, second = ctx.r4.u32, kind = ctx.r5.u32, name = ctx.r6.u32, description = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // A random number, so that the file can be told from all others
    Call(ctx, base, XNetRandom, frame.Address(0), 8u);
    const uint32_t head = Call(ctx, base, saved_file_make_head, newHead, second, kind, name, description,
        h3::native::Whole{Load64(frame.Address(0))}, sixth);
    // Campaign, level, kind of game, the number of the game and the difficulty
    Store32(newHead + 220, Load32(TlsSlot(ctx, kGame) + 44));
    Store32(newHead + 224, Load32(TlsSlot(ctx, kGame) + 48));
    Store32(newHead + 228, Load32(TlsSlot(ctx, kGame) + 568));
    Store64(newHead + 240, Load64(TlsSlot(ctx, kGame) + 24));
    Store32(newHead + 232, SignedShort(TlsSlot(ctx, kGame) + 332));
    // Only in a match that the server has put together: the group of game lists
    if (Load8(TlsSlot(ctx, kGame) + 468) == 0)
        return head;
    Store16(newHead + 236, Load16(TlsSlot(ctx, kGame) + 476));
    return head;
})

// Writes a text about a stored file for the menu: name, who made it, when, or how long it is. Which one is asked for by a number.
//   In:  r3 head: the head of the file
//        r4 which: which text
//        r5 out: gets the text
//   Out: r3 = 1 when there is one
H3_REPLACE_INT(821E92B0, stored_file_head_get_text, {
    const uint32_t head = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    // The description in wide letters
    Call(ctx, base, utf8_string_to_wide, head + 40, frame.Address(80), 128u);
    // The head: {+0 its number, +8 the name, +40 the description, +168 who made it, +184 what kind, +192 the maker's number,
    // +200 how large, +208 the date, +216 how many seconds long, +220 campaign, +224 level, +228 kind of game, +232 difficulty,
    // +236 the group of game lists, +240 the number of the game}
    const uint64_t gameNumber = Load64(head + 240);
    const uint32_t hopper = Load16(head + 236);
    const uint32_t difficulty = Load32(head + 232);
    const uint32_t kind = Load32(head + 228);
    const uint32_t level = Load32(head + 224);
    const uint32_t campaign = Load32(head + 220);
    const uint32_t seconds = Load32(head + 216);
    const uint64_t date = Load64(head + 208);
    const uint64_t sizeInBytes = Load64(head + 200);
    const uint32_t type = Load32(head + 184);
    const uint64_t number = Load64(head);
    // Many of the arguments go onto the stack
    Store32(frame.Address(76), out);
    Store32(frame.Address(68), which);
    Store64(frame.Address(56), gameNumber);
    Store16(frame.Address(54), hopper);
    Store32(frame.Address(44), difficulty);
    Store32(frame.Address(36), kind);
    Store32(frame.Address(28), level);
    Store32(frame.Address(20), campaign);
    Store32(frame.Address(12), seconds);
    Store64(frame.Address(0), date);
    return Call(ctx, base, stored_file_text_write, h3::native::Whole{number}, head + 8, frame.Address(80), head + 168, type, 0u, 0u,
        h3::native::Whole{sizeInBytes});
})

// Writes the head of a stored file into a message for the other consoles, each number with as many bits as it needs.
//   In:  r3 the head
//        r4 stream: the message
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(821E9518, stored_file_head_write, {
    const uint32_t head = ctx.r3.u32, stream = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const auto WriteWhole = [&](uint32_t at) { Call(ctx, base, bitstream_write_bits_64, stream, h3::native::Whole{Load64(at)}, 64u); };
    // Writes a text letter by letter with its end, but not more letters than it has room for. +48 of the message counts how many bits all
    // texts together need at the most: all letters, or one for an empty text
    const auto WriteText = [&](uint32_t text, uint32_t room, uint32_t bits) {
        const auto Letter = [&](uint32_t i) { return bits == 16 ? uint32_t(Load16(text + i * 2)) : uint32_t(Load8(text + i)); };
        Store32(stream + 48, (Letter(0) != 0 ? room : 1) * bits + Load32(stream + 48));
        for (uint32_t i = 0; i < room; ++i)
        {
            const uint32_t letter = Letter(i);
            Call(ctx, base, bitstream_write_bits, stream, letter, bits);
            if (letter == 0)
                break;
        }
    };
    WriteWhole(head);
    // The name, the description, and who made it
    WriteText(head + 8, 16, 16);
    WriteText(head + 40, 128, 8);
    WriteText(head + 168, 16, 8);
    // What kind of file it is
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 184) + 1, 5u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(head + 188)));
    // The maker's number, how large the file is, and the date
    WriteWhole(head + 192);
    WriteWhole(head + 200);
    WriteWhole(head + 208);
    // How many seconds a film is long, campaign and level, kind of game, difficulty, the group of game lists, and the number of the game
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 216), 32u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 220), 32u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 224), 32u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 228), 4u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(head + 232) + 1, 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(head + 236)), 16u);
    WriteWhole(head + 240);
    return stream;
})

// The same for an entry in a list of files, whose head lies a bit differently.
//   In:  r3 entry: the entry of the list
//        r4 which: which text
//        r5 out: gets the text
//   Out: r3 = 1 when there is one
// (name unconfirmed)
H3_REPLACE_INT(821E9C20, listed_file_get_text, {
    const uint32_t entry = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // number,
    // how long}
    // The head of an entry: {+0 its number, +8 the name, +40 the description, +296 who made it, +312 what kind, +328 how large,
    // +336 the date, +344 how many seconds long, +348 campaign, +352 level, +356 kind of game, +360 difficulty, +364 the group
    // of game lists, +368 the number of the game}
    const uint64_t gameNumber = Load64(entry + 368);
    const uint32_t hopper = Load16(entry + 364);
    const uint32_t difficulty = Load32(entry + 360);
    const uint32_t kind = Load32(entry + 356);
    const uint32_t level = Load32(entry + 352);
    const uint32_t campaign = Load32(entry + 348);
    const uint32_t seconds = Load32(entry + 344);
    const uint64_t date = Load64(entry + 336);
    const uint64_t sizeInBytes = Load64(entry + 328);
    const uint32_t type = Load32(entry + 312);
    const uint64_t number = Load64(entry);
    // Many of the arguments go onto the stack
    Store32(frame.Address(76), out);
    Store32(frame.Address(68), which);
    Store64(frame.Address(56), gameNumber);
    Store16(frame.Address(54), hopper);
    Store32(frame.Address(44), difficulty);
    Store32(frame.Address(36), kind);
    Store32(frame.Address(28), level);
    Store32(frame.Address(20), campaign);
    Store32(frame.Address(12), seconds);
    Store64(frame.Address(0), date);
    // Which text is wanted decides the number that the menu asks for
    return Call(ctx, base, stored_file_text_write, h3::native::Whole{number}, entry + 8, entry + 40, entry + 296, type, 0u, 0u,
        h3::native::Whole{sizeInBytes});
})

// Gives back the name that files of a kind have on the storage device.
//   In:  r3 the kind, 0 to 13
//   Out: r3 = the name
// (name unconfirmed)
H3_REPLACE_INT(821E9CA8, stored_file_kind_get_name, {
    constexpr uint32_t kNoKind = 0x8203D24C, kFlagRules = 0x8203D2D8, kSlayerRules = 0x8203D2E4, kOddballRules = 0x8203D2F4, kKingRules = 0x8203D304,
        kJuggernautRules = 0x8203D314, kTerritoriesRules = 0x8203D324, kAssaultRules = 0x8203D334, kInfectionRules = 0x8203D344,
            kVipRules = 0x8203D354,
        kForgeMap = 0x8203D360, kFilm_ = 0x8203D36C, kFilmPiece = 0x8203D37C, kScreenshot = 0x8203D38C, kUnknown = 0x8203D398;
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    // The table of the names is made on the stack: 1 to 9 the rules of the kinds of games, 10 a map from Forge, 11 a film, 12 a
    // piece of
    // a film, 13 a picture
    Store32(frame.Address(0), kNoKind);
    Store32(frame.Address(4), kFlagRules);
    Store32(frame.Address(8), kSlayerRules);
    Store32(frame.Address(12), kOddballRules);
    Store32(frame.Address(16), kKingRules);
    Store32(frame.Address(20), kJuggernautRules);
    Store32(frame.Address(24), kTerritoriesRules);
    Store32(frame.Address(28), kAssaultRules);
    Store32(frame.Address(32), kInfectionRules);
    Store32(frame.Address(36), kVipRules);
    Store32(frame.Address(40), kForgeMap);
    Store32(frame.Address(44), kFilm_);
    Store32(frame.Address(48), kFilmPiece);
    Store32(frame.Address(52), kScreenshot);
    // Any other kind is "<unknown>"
    if (kind <= 13)
        return Load32((kind << 2) + frame.Address(0));
    return kUnknown;
})

// Begins to copy a file to another storage device, in the background. The memory for copying is as large as can be had, from 64 KB down
// to 4 KB.
//   In:  r3 user: whose file
//        r5 from: where the file comes from
//        r7 hasWorked: gets 1 when it worked
//        r8 isDone: gets 1 when it is over
//        r9 file: gets the number of the new file
//   Out: r3 = the number of the task, or none
// (name unconfirmed)
H3_REPLACE_INT(821E9F60, stored_file_copy_to_device_begin, {
    const uint32_t user = ctx.r3.u32, from = ctx.r5.u32, hasWorked = ctx.r7.u32, isDone = ctx.r8.u32, file = ctx.r9.u32;
    constexpr uint32_t kSnippetFile = 0x82040AF8, kStoredFileCopyWork = 0x821EA650, kFilmPiece = 13;
    GuestFrame frame(ctx, base, 720);
    // 64 KB, or half of that again and again; less than 4 KB makes no sense
    uint32_t size = 0x10000, memory = Call(ctx, base, shared_heap_allocate, size);
    while (memory == 0 && size >= 4096)
    {
        size /= 2;
        memory = Call(ctx, base, shared_heap_allocate, size);
    }
    Barrier();
    Exchange(base, hasWorked, 0u);
    Barrier();
    Exchange(base, isDone, 0u);
    if (memory == 0)
        return kNone;
    const auto GiveUp = [&] {
        Call(ctx, base, shared_heap_free, memory);
        return uint32_t(kNone);
    };
    // Each of the four users has a device of 672 bytes. (The original works out the user from the place of the user's data)
    const uint32_t deviceUser = uint32_t(int32_t(user * 2512) / 2512), device = deviceUser * 672 + kStoredFiles;
    // Is the device still there, with room for one more file?
    if (!True(Call(ctx, base, allocation_is_live, device)) || int32_t(Call(ctx, base, content_catalogue_free_slots, device, kFilmPiece)) <= 0)
        return GiveUp();
    const uint32_t storedKind = Call(ctx, base, list_kind_to_stored_kind, kFilmPiece), kindText = frame.Address(64), path = frame.Address(352);
    Call(ctx, base, stored_kind_get_text, storedKind, kindText);
    // Make a new packet for it
    const uint32_t item = Call(ctx, base, content_catalogue_create_item, device, from, kindText, kFilmPiece, 1u, 0u, 1u);
    if (item == kNone || !True(Call(ctx, base, content_file_get_path, device, item, path)))
        return GiveUp();
    // The file in the packet is called after its kind
    Call(ctx, base, csnzappendf, path, 256u, Call(ctx, base, stored_file_kind_get_name, storedKind));
    // What the task has to know (see stored_file_copy_work), 288 bytes from +64 on, and how it is entered (+4 to +52)
    Call(ctx, base, memory_fill, frame.Address(64), 0u, 288u);
    Store32(frame.Address(36), isDone);
    Store32(frame.Address(64), 0);
    Store32(frame.Address(88), memory);
    Store32(frame.Address(92), size);
    Store32(frame.Address(100), hasWorked);
    Store32(frame.Address(52), frame.Address(72));
    Store32(frame.Address(28), kStoredFileCopyWork);
    Store32(frame.Address(108), user);
    Store32(frame.Address(44), frame.Address(68));
    Store32(frame.Address(20), frame.Address(64));
    Store32(frame.Address(4), 8);
    Store32(frame.Address(112), item);
    Store32(frame.Address(12), 5);
    Store32(frame.Address(104), 5);
    Store32(frame.Address(116), 1);
    // The piece of a film was made in this file; the task copies it into the packet
    const uint32_t copyTask = Call(ctx, base, stored_file_copy_begin, kSnippetFile, path);
    Store32(file, item);
    return copyTask != kNone ? copyTask : GiveUp();
})

// Notes for the caller that a task with a file is over, and whether it worked.
//   In:  r3 worked: whether it worked
//        r5 hasWorked: gets that
//        r6 isDone: gets 1
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821EA1C0, stored_file_work_note_end, {
    const uint32_t worked = ctx.r3.u32, hasWorked = ctx.r5.u32, isDone = ctx.r6.u32;
    Barrier();
    // Whether it worked is written first, and only then that it is over: other threads wait for that
    if (!True(worked))
    {
        Exchange(base, hasWorked, 0u);
        Barrier();
        // It is over
        Exchange(base, isDone, 1u);
        return 1;
    }
    Exchange(base, hasWorked, uint32_t(uint8_t(worked)));
    Barrier();
    Exchange(base, isDone, 1u);
    return 1;
})

// The task that makes a new file on a storage device: chooses a folder for its kind, makes the file and gives its number back.
//   In:  r3 task: what to do
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821EA230, stored_file_make_work, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t kind = Load32(task + 4);
    // Makes a packet for the file, with the name (+20) that the player sees, and the file inside of it
    const auto MakeFile = [&] {
        // Each kind of file from 1 on (see stored_file_kind_get_name) has another number in the list of the device
        constexpr uint32_t kTypes[13] = {3, 4, 5, 6, 7, 8, 9, 11, 10, 1, 12, 13, 14};
        if (kind - 1 > 12)
            return false;
        const uint32_t name = Call(ctx, base, stored_file_kind_get_name, kind), user = Load32(task), packetAt = frame.Address(0),
                       path = frame.Address(16);
        if (!True(Call(ctx, base, content_file_begin_writing, user, kTypes[kind - 1], task + 20, name, path, packetAt)))
            return false;
        // A packet has to be open before one can reach what is in it
        const uint32_t packet = Load32(packetAt), device = user * 672 + kStoredFiles;
        if (packet == kNone || !True(Call(ctx, base, content_file_open, device, packet, 1u)))
            return false;
        const bool isMade = True(Call(ctx, base, file_create, path));
        Call(ctx, base, content_file_let_go, device, packet, 1u);
        // It didn't work: throw the packet away
        if (!isMade)
        {
            Call(ctx, base, content_catalogue_remove, device, packet);
            return false;
        }
        // Tell the caller which packet it is
        const uint32_t out = Load32(task + 16);
        Barrier();
        Exchange(base, out, packet);
        return true;
    };
    const uint32_t isMade = MakeFile() ? 1u : 0u;
    return Call(ctx, base, stored_file_work_note_end, isMade, 0u, Load32(task + 8), Load32(task + 12));
})

// The task that copies a file to another storage device, and at the end writes the new head.
//   In:  r3 task: what to do {+0 stage, .., +24 memory, .., +36 where to say that it worked, +40 the last stage, +44 user, +48 file, +52 1 if
//          the head has to be written anew}
//   Out: r3 = 0 while it goes on, 1 when it is over, or the number of a problem
// (name unconfirmed)
H3_REPLACE_INT(821EA650, stored_file_copy_work, {
    constexpr uint32_t kCopyStages = 5, kFilm = 11, kStoredKinds = 14, kDeviceBytes = 672, kDescriptionBytes = 248;
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t stage = Load32(task), makesNewHead = Load32(task + 52), file = Load32(task + 48);
    const uint32_t device = kStoredFiles + Load32(task + 44) * kDeviceBytes;
    const auto GiveMemoryBack = [&] {
        if (const uint32_t memory = Load32(task + 24); memory != 0)
            Call(ctx, base, shared_heap_free, memory);
    };
    // The first 5 stages copy the bytes
    if (stage < kCopyStages)
    {
        const uint32_t state = Call(ctx, base, file_copy_step, task);
        if (state != 1)
            return state;
        const uint32_t hasWorked = Load32(Load32(task + 36));
        Barrier();
        if (hasWorked == 1)
        {
            // All is copied: go on to stage 5, and take back that it worked, until the head is done, too
            Store32(task, kCopyStages);
            Barrier();
            Exchange(base, Load32(task + 36), 0u);
            return 0;
        }
        GiveMemoryBack();
        return state;
    }

    // Then the head: take the description that the console keeps, and write it as the head of the new file
    const auto WriteHead = [&](uint32_t kind) {
        const uint32_t description = frame.Address(0), path = frame.Address(256);
        if (!True(Call(ctx, base, content_file_get_place, device, file, path)) || !True(Call(ctx, base, content_file_check_head, device, file)))
            return false;
        Call(ctx, base, memory_fill, description, 0u, kDescriptionBytes);
        if (!True(Call(ctx, base, content_file_get_description, device, file, description)))
            return false;
        Call(ctx, base, content_file_get_name, device, file, description + 8, 16u);
        return True(Call(ctx, base, content_file_set_description, device, file, description))
            && True(Call(ctx, base, stored_file_write_head_to, path, description, kind));
    };
    bool hasWorked = true;
    if (int32_t(stage) <= int32_t(Load32(task + 40)))
    {
        hasWorked = false;
        uint32_t storedKind = kNone;
        // Is the device still there?
        if (True(Call(ctx, base, allocation_is_live, device)) && file != kNone)
        {
            if (makesNewHead == 0)
                hasWorked = True(Call(ctx, base, content_file_check_head, device, file));
            else
            {
                const uint32_t kind = Call(ctx, base, content_file_get_kind, device, file);
                storedKind = Call(ctx, base, list_kind_to_stored_kind, kind);
                hasWorked = storedKind < kStoredKinds && WriteHead(kind);
            }
            Call(ctx, base, content_file_let_go, device, file, 1u);
        }
        // The film is stored now: the newest one in the folder for films isn't needed any more
        const uint32_t name = frame.Address(0);
        if (hasWorked && storedKind == kFilm && True(Call(ctx, base, film_find_newest, name)))
            Call(ctx, base, file_delete, Call(ctx, base, file_reference_make, frame.Address(256), name, 0u));
    }
    // Tell the caller whether it worked
    Barrier();
    Exchange(base, Load32(task + 36), hasWorked ? 1u : 0u);
    GiveMemoryBack();
    return 1;
})

// Reads the head of a stored file: its first 576 bytes, in which the piece "chdr" is looked for.
//   In:  r3 the file
//        r4 out: gets the head, 248 bytes
//   Out: r3 = 1 when there is a right one
H3_REPLACE_INT(821EA8E8, stored_file_head_read, {
    const uint32_t file = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 640);
    const uint32_t isAtBegin = Call(ctx, base, file_set_position, file, 0u, 0u);
    if (!True(isAtBegin))
        return 0;
    const uint32_t isRead = Call(ctx, base, file_read_bytes, file, 576u, 0u, frame.Address(32));
    if (!True(isRead))
        return 0;
    Store32(frame.Address(20), 0);
    // Is it a file with pieces, and do its bytes stand in the other order?
    const uint32_t isFile = Call(ctx, base, file_read_header_block, frame.Address(32), 576u, frame.Address(16), frame.Address(20));
    if (!True(isFile))
        return 0;
    const uint32_t headerSize = Load32(frame.Address(20));
    const uint32_t swapsBytes = Load8(frame.Address(16));
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(24), 0);
    const uint32_t begin = frame.Address(32);
    const uint32_t firstPiece = headerSize + begin;
    // "chdr"
    const uint32_t isFound = Call(ctx, base, file_read_block, firstPiece, frame.Address(608) - firstPiece, swapsBytes,
        0x63686472u, 9u, frame.Address(20), frame.Address(24), 0u);
    if (!True(isFound))
        return 0;
    const uint32_t found = Load32(frame.Address(24));
    if (found != 0 && swapsBytes == 0)
    {
        // A file with turned bytes isn't read. After 4 bytes come the 248 of the head
        Call(ctx, base, memory_copy, out, found + 4, 248u);
        return Call(ctx, base, film_head_is_in_order, out);
    }
    return 0;
})

// Puts a new head into a stored file: reads the first 576 bytes, changes the piece "chdr" in them, writes them back and makes the check
// sum anew.
//   In:  r3 file: the open file
//        r4 head: the new head
//        r5 signing: handed on: how the check sum is made
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(821EA9F0, stored_file_head_replace, {
    const uint32_t file = ctx.r3.u32, head = ctx.r4.u32, signing = ctx.r5.u32;
    GuestFrame frame(ctx, base, 656);
    const uint32_t isHeadRight = Call(ctx, base, film_head_is_in_order, head);
    if (!True(isHeadRight))
        return 0;
    const uint32_t isAtBegin = Call(ctx, base, file_set_position, file, 0u, 0u);
    if (!True(isAtBegin))
        return 0;
    const uint32_t isRead = Call(ctx, base, file_read_bytes, file, 576u, 0u, frame.Address(32));
    if (!True(isRead))
        return 0;
    Store32(frame.Address(20), 0);
    // Is it a file with pieces, and do its bytes stand in the other order?
    const uint32_t isFile = Call(ctx, base, file_read_header_block, frame.Address(32), 576u, frame.Address(16),
        frame.Address(20));
    if (!True(isFile))
        return 0;
    const uint32_t headerSize = Load32(frame.Address(20));
    const uint32_t swapsBytes = Load8(frame.Address(16));
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(24), 0);
    const uint32_t begin = frame.Address(32);
    const uint32_t firstPiece = headerSize + begin;
    // "chdr"
    const uint32_t isFound = Call(ctx, base, file_read_block, firstPiece, frame.Address(608) - firstPiece, swapsBytes,
        0x63686472u, 9u, frame.Address(20), frame.Address(24), 0u);
    if (!True(isFound))
        return 0;
    const uint32_t found = Load32(frame.Address(24));
    if (found == 0 || swapsBytes != 0)
        return 0;
    // The new head takes the place of the old one: 248 bytes, 4 behind the beginning of the piece's content
    Call(ctx, base, memory_copy, found + 4, head, 248u);
    const uint32_t isAtBeginAgain = Call(ctx, base, file_set_position, file, 0u, 0u);
    if (!True(isAtBeginAgain))
        return 0;
    const uint32_t isWritten = Call(ctx, base, file_write, file, 576u, frame.Address(32));
    if (True(isWritten))
    {
        // The check sum over the whole file
        return Call(ctx, base, stored_file_change_head, file, head, signing);
    }
    return 0;
})

// Looks whether a file with this number is already on a storage device.
//   In:  r3 device: which device
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821EB290, stored_file_number_is_known, {
    const uint32_t device = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint64_t number = ctx.r4.u64;
    GuestFrame frame(ctx, base, 288);
    // 672 bytes for the device of each user
    const uint32_t deviceBytes = device * 672;
    const uint32_t deviceState = deviceBytes + kStoredFiles;
    const uint32_t isLive = Call(ctx, base, allocation_is_live, deviceState);
    if (!True(isLive))
        return 0;
    // Go through all its files; the head of each begins with its number
    const uint32_t first = Call(ctx, base, content_catalogue_first, deviceState);
    if (first == kNone)
        return 0;
    for (uint32_t file = first; file != kNone; file = Call(ctx, base, content_catalogue_next, deviceState, file))
    {
        const uint32_t description = Call(ctx, base, content_file_get_description, deviceState, file, frame.Address(0));
        if (True(description) && Load64(frame.Address(0)) == number)
            return 1;
    }
    return 0;
})

// Writes one of the texts about a stored file: name, description, who made it, when, how large it is, or how long a film is. The number says which
// text of the page is wanted: a value, or the word in front of it.
//   In:  r4 name: its name
//        r5 description: its description
//        r6 maker: who made it
//        r7 kind: what kind of file it is: 11 and 12 are a film and a piece of one
//        r10 size: how large it is, 8 bytes; on the stack: +80 the date (8 bytes), +92 how many seconds a film is long, +148 which text, +156 where
//        to write it
//   Out: r3 = 1 when there is a text
// (name unconfirmed)
H3_REPLACE_INT(821EB338, stored_file_text_write, {
    const uint32_t name = ctx.r4.u32, description = ctx.r5.u32, maker = ctx.r6.u32, kind = ctx.r7.u32;
    const uint64_t size = ctx.r10.u64;
    const uint32_t callersStack = ctx.r1.u32, seconds = Load32(callersStack + 92), which = Load32(callersStack + 148),
        out = Load32(callersStack + 156);
    constexpr uint32_t kBlank = 0x820587A8;
    constexpr uint32_t kFilm = 11, kPieceOfFilm = 12, kLastKind = 13;
    // Their names in the game: these three are texts of the head itself
    constexpr uint32_t kNameLabel = 668, kDescriptionText = 670;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (which >= kNameLabel && which <= kDescriptionText)
    {
        Call(ctx, base, wchar_string_copy_1024, out, which == kDescriptionText ? description : name);
        return 1;
    }
    // The first line: who made it
    if (which == menu::kMetadataLine1Label)
    {
        Store16(out, 0);
        const uint32_t globals = Call(ctx, base, user_interface_shared_globals_get), texts = globals != 0 ? Load32(globals + 28) : kNone;
        return texts != kNone ? Call(ctx, base, text_list_read, texts, menu::kMetadataAuthor, out) : 0;
    }
    if (which == menu::kMetadataLine1)
    {
        Call(ctx, base, text_widen_1024, out, maker);
        return 0;
    }
    // Without a size nothing else is known about it: a blank
    if (size == 0)
    {
        Call(ctx, base, wchar_string_copy_1024, out, kBlank);
        return 1;
    }
    if (which == menu::kSize)
        return Call(ctx, base, size_get_text, uint32_t(size), out);

    // The other lines: date and size, and for films the length between them
    const bool isFilm = kind == kFilm || kind == kPieceOfFilm, isOther = !isFilm && kind >= 1 && kind <= kLastKind;
    const uint32_t sizeLine = isFilm ? menu::kMetadataLine4 : menu::kMetadataLine3, sizeLabel = isFilm ? menu::kMetadataLine4Label
        : menu::kMetadataLine3Label;
    if (which == menu::kMetadataLine2Label || which == menu::kMetadataLine3Label || which == menu::kMetadataLine4Label)
    {
        if (!isFilm && !isOther)
            return 0;
        if (which == menu::kMetadataLine2Label)
            return Call(ctx, base, string_id_get_text, menu::kMetadataDate, out);
        if (which == sizeLabel)
            return Call(ctx, base, string_id_get_text, menu::kMetadataSize, out);
        return isFilm ? Call(ctx, base, string_id_get_text, menu::kMetadataLength, out) : 0;
    }
    if (which != menu::kMetadataLine2 && which != menu::kMetadataLine3 && which != menu::kMetadataLine4)
        return 0;
    uint32_t isDone = 0;
    Store16(out, 0);
    if (isFilm || isOther)
    {
        if (which == menu::kMetadataLine2)
            isDone = Call(ctx, base, time_get_date_text, h3::native::Whole{ Load64(callersStack + 80) }, out);
        else if (which == sizeLine)
            isDone = Call(ctx, base, size_get_text, uint32_t(size), out);
        else if (isFilm)
            isDone = Call(ctx, base, time_print, seconds, 0u, 0u, out);
    }
    // It counts, too, if something was written
    return int32_t(Call(ctx, base, wide_text_get_length, out)) > 0 ? 1 : isDone;
})

// Lets the zlib library pack or unpack bytes and says how far it came.
//   In:  r3 packs: 1 to pack, 0 to unpack
//        r5 state: the state of the library {+0 from, +4 how many bytes, .., +12 to, +16 how much room}
//        r6 from: where the bytes come from
//        r7 size: how many there are
//        r8 used: gets how many were used
//        r9 to: where the result goes
//        r10 room: how much room is there
//        on the stack: gets how many bytes were written; 1 if these are the last bytes; gets a 1 when the end was reached
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(821EC090, zlib_pack_or_unpack, {
    const uint32_t packs = ctx.r3.u32, state = ctx.r5.u32, from = ctx.r6.u32, size = ctx.r7.u32, used = ctx.r8.u32, to = ctx.r9.u32,
        room = ctx.r10.u32;
    const uint32_t written = Load32(ctx.r1.u32 + 84), isLast = Load8(ctx.r1.u32 + 95), isAtEnd = Load32(ctx.r1.u32 + 100);
    enum : uint32_t { kMayWait = 0, kFinish = 4 };       // Z_NO_FLUSH, Z_FINISH
    enum : uint32_t { kIsGood = 0, kIsEndOfStream = 1 };  // Z_OK, Z_STREAM_END
    GuestFrame frame(ctx, base, 64);
    Store32(state, from);
    Store32(state + 4, size);
    Store32(state + 12, to);
    Store32(state + 16, room);
    const uint32_t answer = True(packs) ? Call(ctx, base, deflate, state, isLast != 0 ? kFinish : kMayWait) : Call(ctx, base, inflate, state,
        kMayWait);
    if (answer != kIsGood && answer != kIsEndOfStream)
        return 0;
    // How far did it come?
    const uint32_t roomLeft = Load32(state + 16);
    Store32(used, size - Load32(state + 4));
    Store32(written, room - roomLeft);
    if (isLast != 0 && answer == kIsEndOfStream)
        Store8(isAtEnd, 1);
    return 1;
})

// Begins to write bytes into an open file, in the background.
//   In:  r3 the file
//        r4 from: the bytes
//        r5 size: how many
//        r6 position: where in the file
//        r7 marks: bit 1: empty the drive's memory at the end
//        r8 kind: the kind of task
//        r9 priority: how important it is
//        r10 marksToo: a byte for the task; what it says isn't known; on the stack: +84 gets how many were written, +92 gets 1 when it is over
//   Out: r3 = the number of the task
H3_REPLACE_INT(821ED668, file_write_begin, {
    constexpr uint32_t kFileWriteWork = 0x821EF398;
    const uint32_t isDone = Load32(ctx.r1.u32 + 92);
    const uint32_t written = Load32(ctx.r1.u32 + 84);
    const uint32_t file = ctx.r3.u32, from = ctx.r4.u32, size = ctx.r5.u32, position = ctx.r6.u32, marks = ctx.r7.u32, kind = ctx.r8.u32;
    const uint32_t priority = ctx.r9.u32, marksToo = ctx.r10.u32;
    GuestFrame frame(ctx, base, 368);
    Store32(frame.Address(24), 0);
    const uint32_t writtenAt = written;
    // Nothing is written yet; other threads read this
    if (writtenAt != 0)
    {
        Barrier();
        Exchange(base, writtenAt, 0u);
    }
    // What the task has to know: 288 bytes, first all 0
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Store32(frame.Address(0), file);
    Store32(frame.Address(4), from);
    Store32(frame.Address(8), size);
    Store32(frame.Address(12), position);
    Store32(frame.Address(16), writtenAt);
    Store32(frame.Address(24), marks);
    Store8(frame.Address(28), marksToo);
    // A thread in the background does it, piece by piece
    return Call(ctx, base, file_work_add, priority, frame.Address(0), kind, kFileWriteWork, isDone, 1u);
})

// Begins to make a file as long as it has to be, in the background.
//   In:  r3 the file
//        r4 size: its new length
//        r6 priority: how important it is
//        r7 hasWorked: gets 1 when it worked
//        r8 isDone: gets 1 when it is over
//   Out: r3 = the number of the task
H3_REPLACE_INT(821ED718, file_set_size_begin, {
    constexpr uint32_t kFileSetSizeWork = 0x821EF6C8;
    const uint32_t file = ctx.r3.u32, size = ctx.r4.u32, priority = ctx.r6.u32, hasWorked = ctx.r7.u32, isDone = ctx.r8.u32;
    GuestFrame frame(ctx, base, 336);
    // It hasn't worked yet; other threads read this
    if (hasWorked != 0)
    {
        Barrier();
        Exchange(base, hasWorked, 0u);
    }
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Store32(frame.Address(0), file);
    Store32(frame.Address(4), size);
    Store32(frame.Address(8), hasWorked);
    return Call(ctx, base, file_work_add, priority, frame.Address(0), 8u, kFileSetSizeWork, isDone, 1u);
})

// Begins to read a whole file into memory, in the background.
//   In:  r3 path: the file
//        r4 to: where the bytes go
//        r5 size: how much room is there
//        r6 sizeRead: gets how many came
//        r7 kind: the kind of task
//        r9 hasWorked: gets 1 when it worked
//        r10 isDone: gets 1 when it is over
//   Out: r3 = the number of the task
H3_REPLACE_INT(821ED7A8, file_read_whole_begin, {
    constexpr uint32_t kFileReadWholeWork = 0x821EF810;
    const uint32_t path = ctx.r3.u32, to = ctx.r4.u32, size = ctx.r5.u32, sizeRead = ctx.r6.u32, kind = ctx.r7.u32, hasWorked = ctx.r9.u32;
    const uint32_t isDone = ctx.r10.u32;
    GuestFrame frame(ctx, base, 368);
    if (hasWorked != 0)
    {
        Barrier();
        Exchange(base, hasWorked, 0u);
    }
    if (sizeRead != 0)
        Store32(sizeRead, 0);
    // What the task has to know: {+0 the path, +256 where to, +260 the room, +264, +268 the two places to tell, +272, +276 the
    // open file}
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Call(ctx, base, csstrncpy, frame.Address(0), path, 256u);
    Store8(frame.Address(255), 0);
    Store32(frame.Address(256), to);
    Store32(frame.Address(260), size);
    Store32(frame.Address(264), sizeRead);
    Store32(frame.Address(268), hasWorked);
    // Nothing is open yet
    Store32(frame.Address(272), kNone);
    Store32(frame.Address(276), kNone);
    return Call(ctx, base, file_work_add, 5u, frame.Address(0), kind, kFileReadWholeWork, isDone, 1u);
})

// Begins to write a whole file, in the background.
//   In:  r3 path: the file
//        r4 from: the bytes
//        r5 size: how many
//        r6 fourth: kept for the task
//        r7 kind: the kind of task
//        r9 hasWorked: gets 1 when it worked
//        r10 isDone: gets 1 when it is over
//   Out: r3 = the number of the task
H3_REPLACE_INT(821ED870, file_write_whole_begin, {
    constexpr uint32_t kFileWriteWholeWork = 0x821EF998;
    const uint32_t path = ctx.r3.u32, from = ctx.r4.u32, size = ctx.r5.u32, fourth = ctx.r6.u32, kind = ctx.r7.u32, hasWorked = ctx.r9.u32;
    const uint32_t isDone = ctx.r10.u32;
    GuestFrame frame(ctx, base, 368);
    // It hasn't worked yet; other threads read this
    if (hasWorked != 0)
    {
        Barrier();
        Exchange(base, hasWorked, 0u);
    }
    // What the task has to know: {+0 the path, +256 the bytes, +260 how many, +264, +268 the place to tell, +272 the open file}
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 288u);
    Call(ctx, base, csstrncpy, frame.Address(0), path, 256u);
    Store8(frame.Address(255), 0);
    Store32(frame.Address(256), from);
    Store32(frame.Address(260), size);
    Store32(frame.Address(264), fourth);
    Store32(frame.Address(268), hasWorked);
    Store32(frame.Address(272), kNone);
    return Call(ctx, base, file_work_add, 5u, frame.Address(0), kind, kFileWriteWholeWork, isDone, 1u);
})
