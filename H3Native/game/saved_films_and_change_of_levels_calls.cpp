// Functions for watching saved films (pausing, jumping, cutting out clips) and for the change from one level to another.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82084C68, game_playback_is_active);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(82198E00, level_unload);
H3_GAME_FUNCTION(82199618, level_loading_begin_without_parts);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219B310, game_save_now);
H3_GAME_FUNCTION(8219C388, big_buffer_get);
H3_GAME_FUNCTION(8219C418, packed_state_release);
H3_GAME_FUNCTION(8219C470, packed_state_pack_now);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(821AC878, memory_leave_level);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821B1658, level_data_loader_close_level);
H3_GAME_FUNCTION(821B7258, game_dispose_from_old_map);
H3_GAME_FUNCTION(821B76A8, game_options_new);
H3_GAME_FUNCTION(821B8750, game_options_add_own_player);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(821E0A50, saved_film_begin_program);
H3_GAME_FUNCTION(821E0B68, saved_film_initialize_for_new_map_helper);
H3_GAME_FUNCTION(821E1010, saved_film_read_block_header);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E1BF0, film_jump_to_tick);
H3_GAME_FUNCTION(821E1E68, film_clip_get_state);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(821E2DA0, film_set_speed);
H3_GAME_FUNCTION(821E3058, film_end);
H3_GAME_FUNCTION(821E3248, film_can_be_changed);
H3_GAME_FUNCTION(821E40F8, level_data_close);
H3_GAME_FUNCTION(821E4188, level_stage_begin);
H3_GAME_FUNCTION(821E4238, level_stage_change);
H3_GAME_FUNCTION(821E4770, game_note_end_in_log);
H3_GAME_FUNCTION(821E62F8, campaign_description_read_file);
H3_GAME_FUNCTION(821E64C8, level_description_read_file);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(821EDFF0, stream_buffers_dispose);
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EE750, stream_seek);
H3_GAME_FUNCTION(821EE928, stream_get_place);
H3_GAME_FUNCTION(821F6118, sound_pages_wait_and_release);
H3_GAME_FUNCTION(821F7750, local_player_set_unit);
H3_GAME_FUNCTION(82206C00, game_engine_end_on_level);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(8227E688, film_read_state_of_game);
H3_GAME_FUNCTION(8227EC20, film_write_state_of_game);
H3_GAME_FUNCTION(8227ED00, film_file_finish);
H3_GAME_FUNCTION(8227F650, film_buffers_try_take);
H3_GAME_FUNCTION(8227FE30, film_find_jump_target);
H3_GAME_FUNCTION(8227FF48, film_states_clear);
H3_GAME_FUNCTION(822805C8, film_clip_begin);
H3_GAME_FUNCTION(822814F8, film_clip_store_begin);
H3_GAME_FUNCTION(822818E8, film_make_free_name);
H3_GAME_FUNCTION(822819A8, film_make_description);
H3_GAME_FUNCTION(82281B00, film_clip_fill_block);
H3_GAME_FUNCTION(82283548, stored_files_note_level);  // levels_dispose_from_old_map_helper
H3_GAME_FUNCTION(82284458, content_catalogue_remove);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(8239EBC8, keyboard_task_begin);
H3_GAME_FUNCTION(8239FC68, simulation_send_waiting_reset);
H3_GAME_FUNCTION(823A2818, network_request_leaving);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823BD1F8, simulation_tell_film_jump);
H3_GAME_FUNCTION(8246F138, test_version_has_few_levels);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(8247BAB8, user_find_who_may_keep_films);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8259F738, XEnableScreenSaver);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // What is being done with a piece of a film (kClipState): after the player has typed a name, and perhaps a description, it is written
    enum ClipState : uint32_t { kNoClip = 0, kIsThere = 4, kAsksForName = 7, kIsWritten = 11, kIsThrownAway = 15 };
    // What didn't work; the names are in the game's list
    enum FilmProblem : uint32_t { kFailedToStartRecording = 4, kFailedToDelete = 8, kFailedToCommit = 9 };

    // The player should be told of a problem, but only of one at a time
    void NoteFilmProblem(uint32_t what)
    {
        if (Load8(kFilmHasProblem) != 0)
            return;
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, what);
    }
    // Closes the file with the piece. Its last block may still wait to be written
    uint32_t CloseClipFile(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kIsOpenForWriting = 1;
        if (Load32(kClipFileState) == kIsOpenForWriting)
            Call(ctx, base, film_clip_fill_block);
        return Call(ctx, base, stream_close, kClipFile);
    }
}

// Sets how fast a saved film is played.
//   In:  f1 speed: 1 is the usual speed; values below 0 count as 0, and there is a largest one
//   Out: r3 = 1 if it can be changed now
// (name unconfirmed)
H3_REPLACE_INT(821E11F0, film_request_speed, {
    constexpr uint32_t kFastest = 0x820242D4;  // 3.0
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t canBeChanged = Call(ctx, base, film_can_be_changed);
    // Between 0 (the film stands still) and the largest speed
    if (!True(canBeChanged))
        return 0;
    const double zero = Real(kZero);
    if (speed > zero)
    {
        const double fastest = Real(kFastest);
        // Faster than possible: take the largest
        if (!(speed < fastest))
        {
            StoreFloat(kFilmSpeed, fastest);
            return 1;
        }
        StoreFloat(kFilmSpeed, speed);
        return 1;
    }
    StoreFloat(kFilmSpeed, zero);
    return 1;
})

// Switches a special way of playing a film on or off, where the console shows exactly what the players saw. All cameras are set back.
//   In:  r3 isOn: 1 or 0
H3_REPLACE_INT(821E1290, saved_film_set_repro_mode, {
    const uint32_t isOn = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kIsReproMode = 0x8295E5A9, kUsers = 4;
    // It is so already
    if (Load8(kIsReproMode) == (isOn & 0xFF))
        return isOn;
    Store8(kIsReproMode, isOn);
    // Only while a level runs and a film is played, there are cameras to set back
    const uint32_t isRunning = Call(ctx, base, game_in_progress);
    if (!True(isRunning))
        return isRunning;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback))
        return isPlayback;
    // From +184 on the player whom the camera of each user follows, +180 how many cameras do so, and from +216 on (a byte for each player)
    // which cameras follow this one
    const auto Users = [&] { return TlsSlot(ctx, tls::kPlayerMappingGlobals); };
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t followedAt = 184 + user * 4, followed = Load32(Users() + followedAt);
        if (followed == kNone)
            continue;
        Call(ctx, base, local_player_set_unit, user, kNone);
        const uint32_t camerasOfPlayer = Users() + 216 + (followed & 0xFFFF);
        Store8(camerasOfPlayer, Load8(camerasOfPlayer) & ~ShiftBit(user));
        Store32(Users() + followedAt, kNone);
        Store16(Users() + 180, Load16(Users() + 180) - 1);
    }
    const uint32_t isStillPlayback = Call(ctx, base, game_is_playback);
    return True(isStillPlayback) ? Call(ctx, base, controllers_give_to_players, 1u) : isStillPlayback;
})

// Writes the state of the game into the film when a recording begins, so that it can start from there later.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E1378, film_write_first_state, {
    constexpr uint32_t kFilmIsBroken = 0x8295E59C;
    GuestFrame frame(ctx, base, 48);
    // Only once, before the first tick is written
    if (Load32(kFilmFileTick) != 0)
        return ctx.r3.u32;
    const uint32_t bytesAt = frame.Address(4), sizeAt = frame.Address(0);
    Store32(bytesAt, 0);
    Store32(sizeAt, 0);
    // Take the memory for a packed state; nobody else may use it meanwhile
    const uint32_t hasMemory = Call(ctx, base, big_buffer_get, kPackedState);
    uint32_t last = hasMemory;
    bool isWritten = false;
    if (True(hasMemory))
    {
        // It goes into the film with the tick 0
        isWritten = True(Call(ctx, base, packed_state_pack_now, kPackedState, 0u, 1u, bytesAt, sizeAt)) &&
            True(Call(ctx, base, film_write_state_of_game, vars::kFilmFile, 0u, Load32(bytesAt), Load32(sizeAt)));
        last = Call(ctx, base, packed_state_release, kPackedState);
    }
    if (!isWritten)
        Store8(kFilmIsBroken, 1);
    return last;
})

// Tells how long the film still is.
//   Out: r3 = how many ticks
// (name unconfirmed)
H3_REPLACE_INT(821E14B8, film_get_ticks_left, {
    if (Load32(vars::kFilmFile) != 0)
        return 0;
    return Load32(kFilmLastTick) - Load32(kFilmFileTick);
})

// Asks for a jump in the film that is played, to one of the states of the game that were stored on the way.
//   In:  r3 direction: 1 back, 2 forward
//   Out: r3 = the number of the stored state, or kNone; 0 if it isn't possible now
// (name unconfirmed)
H3_REPLACE_INT(821E16F0, film_request_jump, {
    const uint32_t direction = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t canBeChanged = Call(ctx, base, film_can_be_changed);
    if (!True(canBeChanged))
        return canBeChanged;
    const uint32_t result = Call(ctx, base, film_find_jump_target, direction);
    if (result == kNone)
        return result;
    // The film's next step does it
    Store32(kFilmJump, direction);
    return result;
})

// Begins to cut a clip out of the film at the present place.
// (name unconfirmed)
H3_REPLACE_INT(821E1750, film_begin_clip, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t isWatching = Call(ctx, base, film_is_watched);
    if (!True(isWatching))
        return isWatching;
    // There is a clip already
    if (Load32(kClipState) != 0)
        return isWatching;
    const uint32_t followed = Call(ctx, base, game_or_film_position_get);
    // Only with one player at the console
    if (followed != kNone)
        return followed;
    if (Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) != 1)
        return followed;
    // Somebody must be signed in, and not only as a guest, or the clip couldn't be kept
    const uint32_t user = Call(ctx, base, user_find_who_may_keep_films);
    if (user == kNone)
        return user;
    const uint32_t hasFile = Call(ctx, base, film_buffers_try_take);
    if (!True(hasFile))
        return hasFile;
    const uint32_t isBegun = Call(ctx, base, film_clip_begin);
    // It didn't work: tell the player
    if (!True(isBegun))
    {
        // The player is told of one problem at a time. 4 is the game's "failed_to_start_recording"
        if (Load8(kFilmHasProblem) != 0)
            return isBegun;
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, 4);
        return isBegun;
    }
    // A clip is recorded at the usual speed
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, film_set_speed, isBegun, 1u);
    return isBegun;
})

// Saves the clip that was cut out of a film.
//   In:  r3 controller: whose clip it is
// (name unconfirmed)
H3_REPLACE_INT(821E1848, film_save_clip, {
    constexpr uint32_t kClipDescription = 0x82793838;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Only while a film is watched, and there is a clip
    const uint32_t isWatching = Call(ctx, base, film_is_watched);
    if (!True(isWatching) || Load32(kClipState) != kIsThere)
        return isWatching;
    // All that belongs to it must be in its file
    const uint32_t isClosed = CloseClipFile(ctx, base);
    if (!True(isClosed))
    {
        NoteFilmProblem(kFailedToCommit);
        return isClosed;
    }
    // It gets a name and a description, and then the writing begins
    Store32(kClipController, controller);
    Call(ctx, base, film_make_free_name, controller, kClipName);
    const uint32_t description = Call(ctx, base, film_make_description, Load32(kClipController), kClipDescription);
    Store32(kClipState, kIsWritten);
    return description;
})

// Stores the clip that was cut out of a film, under a name that the player types first.
//   In:  r3 controller: whose clip it is
// (name unconfirmed)
H3_REPLACE_INT(821E1948, film_clip_save_with_name, {
    constexpr uint32_t kSourceFile = 0x82040B28, kMostLetters = 256;
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Only while a film is watched, and there is a clip
    const uint32_t isWatching = Call(ctx, base, film_is_watched);
    if (!True(isWatching) || Load32(kClipState) != kIsThere)
        return isWatching;
    // All that belongs to it must be in its file
    const uint32_t isClosed = CloseClipFile(ctx, base);
    if (!True(isClosed))
    {
        NoteFilmProblem(kFailedToCommit);
        return isClosed;
    }
    // The console's own keyboard asks for the name
    const uint32_t task = Call(ctx, base, keyboard_task_begin, kSourceFile, 0u, controller, 0u, 0u, 0u, uint32_t(kMostLetters));
    Store32(kClipTask, task);
    if (task == 0)
    {
        NoteFilmProblem(kFailedToCommit);
        return task;
    }
    // The clip gets its name when the player is ready
    Store32(kClipController, controller);
    Store32(kClipState, kAsksForName);
    return task;
})

// Throws the clip away that was cut out of a film, and goes back to the place where it began.
// (name unconfirmed)
H3_REPLACE_INT(821E1A58, film_clip_delete, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t isWatching = Call(ctx, base, film_is_watched);
    if (!True(isWatching) || Load32(kClipState) != kIsThere)
        return isWatching;
    // First back to its beginning
    const uint32_t canJump = Call(ctx, base, film_jump_to_tick, Load32(kClipBegin), 1u);
    if (!True(canJump))
    {
        NoteFilmProblem(kFailedToDelete);
        return canJump;
    }
    // Then its file is closed, and nobody uses it any more
    const uint32_t isClosed = CloseClipFile(ctx, base);
    if (True(isClosed))
        Store32(kClipState, kIsThrownAway);
    else
        NoteFilmProblem(kFailedToDelete);
    return isClosed;
})

// Ends the film when one is played.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E1B58, film_end_if_playing, {
    GuestFrame frame(ctx, base, 16);
    // Does a level run? {(byte) it is stopped, +1 (byte) it runs, .., +63520 (byte) it is loaded}
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0 && Load8(TlsSlot(ctx, kGame) +
        1) != 0))
        return ctx.r3.u32;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback))
        return isPlayback;
    const uint32_t isPlaybackNot3 = Call(ctx, base, game_is_playback_not_3);
    // There are kinds of playing a film. What the third one is isn't known
    if (!True(isPlaybackNot3))
        return isPlaybackNot3;
    return Call(ctx, base, film_end);
})

// Asks for a jump to a certain tick of the film.
//   In:  r3 the tick
//        r4 isForClip: 1 if this is for a clip
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(821E1BF0, film_jump_to_tick, {
    const uint32_t tick = ctx.r3.u32, isForClip = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t isWatching = Call(ctx, base, film_is_watched);
    if (!True(isWatching))
        return 0;
    const uint32_t isActive = Call(ctx, base, game_playback_is_active);
    // Only to a tick that was already played
    if (True(isActive) || int32_t(tick) > int32_t(Load32(kFilmTick)))
        return 0;
    ctx.f1.f64 = Real(kOne);
    // It runs fast up to that tick, and then at the usual speed
    Call(ctx, base, film_set_speed, isActive, 1u);
    Store32(kFilmForwardTick, tick);
    Store8(kFilmForwardIsJump, isForClip);
    return 1;
})

// Is called when the film has arrived at the new place.
//   In:  r3 place: which of the places that were kept
//        r4 step: the step of the match that belongs to it
//        r5 memory: the state of the game, which was just loaded
//        r6 memorySize: how many bytes it has
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E1C98, film_jump_has_ended, {
    const uint32_t place = ctx.r3.u32, step = ctx.r4.u32, memory = ctx.r5.u32, memorySize = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t out = place;
    // A clip waits for it
    if (Load32(kFilmForwardTick) != kNone && Load32(kClipState) != 0)
        out = Call(ctx, base, film_clip_store_begin, step, memory, memorySize);
    // Does a level run? Then all other consoles that watch go to the same place
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0))
        return out;
    return Call(ctx, base, simulation_tell_film_jump, Load32(kSimulationWorld), 0u, place, step);
})

// Goes back to the beginning of the film.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E2300, film_begin_again, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Does a level run? {(byte) it is stopped, +1 (byte) it runs, .., +63520 (byte) it is loaded}
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0 && Load8(TlsSlot(ctx, kGame) +
        1) != 0))
        return ctx.r3.u32;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback))
        return isPlayback;
    const uint32_t isPlaybackNot3 = Call(ctx, base, game_is_playback_not_3);
    if (!True(isPlaybackNot3))
        return isPlaybackNot3;
    const uint32_t isPossible = Call(ctx, base, film_buffers_try_take);
    // The memory for films is in use
    if (!True(isPossible))
        return isPossible;
    // The film's next step jumps to tick 0
    Store32(kFilmJumpTick, 0);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, film_set_speed, isPossible, 0u);
    return isPossible;
})

// Sets the cameras back after the film has jumped to another place, and connects the players anew.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E23C8, film_set_cameras_after_jump, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kCampaign = 1, kUsers = 4, kDirectorSize = 352, kFliesFreely = 1;
    // Only when a film is shown
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return ctx.r3.u32;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (!True(isPlayback))
        return isPlayback;
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
        Call(ctx, base, game_save_now);
    // The controllers get their players back
    const uint32_t scope = frame.Address(0);
    Store32(scope, Call(ctx, base, resource_loader_hold_for_thread));
    if (True(Call(ctx, base, game_is_playback)))
        Call(ctx, base, controllers_give_to_players, 1u);
    uint32_t last = Call(ctx, base, thread_scratch_release, scope);
    Store32(kFilmTurnCameras, 0);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        // Does this user watch a player?
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            continue;
        last = CallMethod(ctx, base, TlsSlot(ctx, tls::kDirectors) + user * kDirectorSize, 0);
        // A camera that flies freely stays, but doesn't move on: forget where it wanted to go
        if (last == kFliesFreely)
        {
            const double longAgo = -Real(kFilmFadeInTime);
            Store8(TlsSlot(ctx, tls::kDirectors) + user * kDirectorSize + 344, 0);
            StoreFloat(TlsSlot(ctx, tls::kDirectors) + 1460, longAgo);
            StoreFloat(TlsSlot(ctx, tls::kDirectors) + 1464, longAgo);
        }
    }
    return last;
})

// Reads the state of the game from the beginning of the film.
//   Out: r3 = 1 if it worked; otherwise the player is told
// (name unconfirmed)
H3_REPLACE_INT(821E2528, film_read_first_state, {
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kIsState = 1, kFailedToLoadGameState = 14;
    const auto ReadState = [&]
    {
        // Not while a film is recorded
        const uint32_t stateAt = Load32(kFilmFirstPlace);
        if (Load32(vars::kFilmFile) != 0 || stateAt == kNone || Load8(kPackedState) == 0)
            return false;
        // Remember where in the file the reading is
        const uint32_t placeBefore = Call(ctx, base, stream_get_place, kFilmStream), block = frame.Address(0);
        bool isRead = false;
        if (True(Call(ctx, base, stream_seek, kFilmStream, stateAt)))
        {
            // At that place there must be a header for a state
            Store32(block + 8, kNone);
            if (True(Call(ctx, base, saved_film_read_block_header, block)) && Load32(block) == kIsState)
            {
                const uint32_t room = Load32(kPackedStateRoom), bytes = Load32(kPackedStateData);
                Store32(block, 0);
                isRead = True(Call(ctx, base, film_read_state_of_game, vars::kFilmFile, 0u, bytes, room, block, block + 8));
                if (isRead)
                    Store32(kPackedStateSize, Load32(block));
            }
        }
        // Go back to where the file was
        return True(Call(ctx, base, stream_seek, kFilmStream, placeBefore)) && isRead;
    };
    if (ReadState())
        return 1;
    // The player is told of one problem at a time
    if (Load8(kFilmHasProblem) == 0)
    {
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, kFailedToLoadGameState);
    }
    return 0;
})

// Tells whether the film can jump to another chapter.
//   In:  r3 chapter: how many chapters forward, or back if below 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821E2728, film_has_chapter, {
    const uint32_t chapter = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPossible = Call(ctx, base, film_buffers_try_take);
    if (True(isPossible))
    {
        const uint32_t target = Call(ctx, base, film_find_jump_target, chapter);
        if (target != kNone)
            return 1;
    }
    return 0;
})

// Ends the watching of a film: notes the time, and tells the session.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E3058, film_end, {
    GuestFrame frame(ctx, base, 16);
    // Once is enough
    if (Load8(kFilmHasEnded) != 0)
        return ctx.r3.u32;
    Store8(kFilmHasEnded, 1);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kFilmEndTime, now);
    const uint32_t isPlaybackNot3 = Call(ctx, base, game_is_playback_not_3);
    if (!True(isPlaybackNot3))
        return isPlaybackNot3;
    // Does a level run? Then all other consoles that watch end it as well (1)
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0 && Load8(TlsSlot(ctx, kGame) +
        1) != 0))
        return isPlaybackNot3;
    return Call(ctx, base, simulation_tell_film_jump, Load32(kSimulationWorld), 1u, kNone, kNone);
})

// Tells whether the speed or place of the film can be changed now: not while it jumps, ends, or saves a clip.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821E3248, film_can_be_changed, {
    GuestFrame frame(ctx, base, 16);
    // It is being changed already, or there is no film, or it is over
    if (Load8(kFilmSpeedIsSet) != 0 || !True(Call(ctx, base, game_is_playback_not_3)) || Load8(kFilmHasEnded) != 0)
        return 0;
    // Not while a clip is made
    if (Call(ctx, base, film_clip_get_state) != 0)
        return 0;
    // While it jumps, this is where it goes to
    const uint32_t goal = Load32(kFilmShownTick);
    return goal == kNone || int32_t(Load32(kFilmTick)) >= int32_t(goal) ? 1 : 0;
})

// Asks the main loop to begin another game soon, or to leave the match when there is none.
//   In:  r3 options: the options of the game, or 0 to begin nothing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E3508, main_request_next_game, {
    constexpr uint32_t kHasNoOptions = 0x8295E717, kRequestTime = 0x8295E718, kNextOptions = 0x8295E720;
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The options of a game are 63,504 bytes: the map, the rules, the players
    if (options != 0)
        Call(ctx, base, memory_copy, kNextOptions, options, 0xF810u);
    Store8(kStaysInMatch, 1);
    Store8(kHasNoOptions, (options == 0 ? 1u : 0u));
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kRequestTime, now);
    if (options != 0)
        return now;
    // No other game: leave the match. State 5 of the network is "leaving"
    if (Load8(kLifeCycle) == 0 || Load32(kLifeCycleState) == 0)
        return Call(ctx, base, network_leave_all_sessions);
    return Call(ctx, base, network_request_leaving, 0u);
})

// Ends the level that runs, and arranges the memory for what comes next.
//   In:  r3 options: the options of the next game, or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E3E38, level_end_and_change_memory, {
    constexpr uint32_t kNoText = 0x820009C0, kFinishText = 0x8203CFD4;
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Nothing may be drawn while the level's pictures go away
    const uint32_t window = Call(ctx, base, graphics_chip_take);
    // All parts of the program let go of the level, if one runs
    if (TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0 && Load8(TlsSlot(ctx, kGame) + 1) != 0)
    {
        Call(ctx, base, game_note_end_in_log, kFinishText);
        Call(ctx, base, game_engine_end_on_level);
        Call(ctx, base, simulation_send_waiting_reset);
        Call(ctx, base, level_loading_begin_without_parts);
        Call(ctx, base, game_dispose_from_old_map);
    }
    const uint32_t kindNow = Load32(kLevelState);
    // 0 and 1: no level has been loaded
    if (kindNow != 0 && kindNow != 1)
    {
        uint32_t stage = 0;
        // 6: only the memory was arranged. 2 to 5: files are open and data are loaded, which go first
        if (kindNow != 2 && kindNow != 3 && kindNow != 4 && kindNow != 5)
        {
            Call(ctx, base, memory_leave_level, 5u);
            stage = 4;
        }
        else
        {
            Call(ctx, base, level_data_close);
            Store32(kLevelState, 4);
            Call(ctx, base, csstrncpy, kLevelName, kNoText, 260u);
            Store8(kLevelIsLoading, 0);
            Call(ctx, base, level_unload);
            stage = 5;
        }
        Call(ctx, base, memory_leave_level, stage);
        Store32(kLevelState, 0);
    }
    // The memory for the next kind of level
    Call(ctx, base, level_stage_change, options);
    return Call(ctx, base, graphics_chip_release, window);
})

// The memory for levels has borders that are nested: adds two more levels to the list, which begin with the same borders as the present one.
// (name unconfirmed)
H3_REPLACE_INT(821E3F70, memory_stage_push_twice, {
    constexpr uint32_t kLevelBytes = 20, kIsArranged = 6;  // for each level {.., where the free memory begins, +4 where it ends}
    const uint32_t level = Load32(kMemoryLevel);
    for (const uint32_t next : {level + 1, level + 2})
    {
        Copy(kMemoryBegins + next * kLevelBytes, kMemoryBegins + (next - 1) * kLevelBytes, kLevelBytes);
        Store32(kMemoryLevel, next);
    }
    // Nothing is loaded so far
    Store32(kLevelState, kIsArranged);
    return ctx.r3.u32;
})

// Closes the files of a level and forgets the texts that came with it.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E40F8, level_data_close, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, level_data_loader_close_level, Load32(kDataLoader));
    // No sound may play any more that comes from the level's files
    const uint32_t done = Call(ctx, base, sound_pages_wait_and_release);
    const uint32_t language = Load32(kLoadedLanguage);
    Store8(Load32(kSoundPieces) + 41, 0);
    // No texts are loaded
    if (language == kNone)
        return done;
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals != 0)
    {
        const uint32_t packOffset = language * 68;
        const uint32_t pack = packOffset + globals;
        // The game's globals tag has a part of 68 bytes for each language. Forget where its texts are
        if (Load32(pack + 508) != 0)
        {
            Store32(pack + 444, 0);
            Store32(pack + 448, 0);
            Store32(pack + 508, 0);
        }
    }
    Store32(kLoadedLanguage, kNone);
    return done;
})

// Arranges the memory for a certain kind of level: one more level of nested borders, and then eight parts of the program can take their share.
//   In:  r3 stage: the kind: 1 main menu, 2 multiplayer, 3 a film of it, 4 campaign, 5 a film of it, 6 the map 3130
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4188, level_stage_begin, {
    const uint32_t stage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kBeginFunctions = 0x820394FC, kLevelBytes = 20, kParts = 8;
    // The new entry of the list begins with the same borders as the one before
    const uint32_t next = Load32(kMemoryLevel) + 1;
    Copy(kMemoryBegins + next * kLevelBytes, kMemoryBegins + (next - 1) * kLevelBytes, kLevelBytes);
    Store32(kMemoryLevel, next);
    Store32(kLevelStage, stage);
    // The table has 8 bytes for each part: {what it does at the end, what it does at the beginning}. Not every part has something to do
    uint32_t answer = stage;
    for (uint32_t i = 0; i < kParts; ++i)
        if (const uint32_t function = Load32(kBeginFunctions + i * 8); function != 0)
            answer = CallIndirect(ctx, base, function, stage);
    return answer;
})

// Finds out which kind of level comes next, and arranges the memory anew if it is another kind than now.
//   In:  r3 options: the options of the next game, or 0 for none
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4238, level_stage_change, {
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The functions for the end stand in a table of pairs
    constexpr uint32_t kFirstEndFunction = 0x820394F8, kLastEndFunction = 0x82039530;
    enum Stage : uint32_t
    {
        kNoLevel = 0,
        kMenuLevel = 1,
        kMultiplayerLevel = 2,
        kMultiplayerFilm = 3,
        kCampaignLevel = 4,
        kCampaignFilm = 5,
        kLevelOfItsOwn = 6  // the map 3130 needs memory of its own kind
    };
    uint32_t wanted = kNoLevel;
    if (options != 0)
    {
        const uint32_t kindOfGame = Load32(options);
        const bool isFilm = Load16(options + 304) != 0;
        if (kindOfGame == 1)
            wanted = isFilm ? kCampaignFilm : Load32(options + 32) == 3130 ? kLevelOfItsOwn : kCampaignLevel;
        else if (kindOfGame == 2)
            wanted = isFilm ? kMultiplayerFilm : kMultiplayerLevel;
        else if (kindOfGame == 3)
            wanted = kMenuLevel;
    }
    // Nothing to do if it is the same kind as now
    const uint32_t stage = Load32(kLevelStage);
    if (stage == wanted)
        return options;
    uint32_t answer = options;
    if (int32_t(stage) > 0)
    {
        // End the old one: the functions for the end, from the last to the first
        for (uint32_t at = kLastEndFunction; at >= kFirstEndFunction; at -= 8)
            if (const uint32_t function = Load32(at); function != 0)
                CallIndirect(ctx, base, function);
        answer = Call(ctx, base, memory_leave_level, 4u);
        Store32(kLevelStage, kNoLevel);
    }
    return wanted != kNoLevel ? Call(ctx, base, level_stage_begin, wanted) : answer;
})

// Makes the options of a "game" for the main menu, which is a level, too.
//   In:  r3 options: where to put them
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E45B0, game_options_make_for_menu, {
    constexpr uint32_t kPlace = 0x8296E068;
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 896);
    Call(ctx, base, game_options_new, options);
    Store32(options, 3);
    // The menu's level may be in an extra file; copy its path while nobody changes it
    Call(ctx, base, lock_take, 22u);
    Call(ctx, base, memory_copy, frame.Address(0), kPlace, 864u);
    // Now the other threads may use it again
    Call(ctx, base, lock_release, 22u);
    Call(ctx, base, csstrncpy, options + 36, frame.Address(328), 260u);
    Store8(options + 295, 0);
    return Call(ctx, base, game_options_add_own_player, 1u, options);
})

// Puts together the note that a campaign level has ended. In this version of the game nobody writes it anywhere.
//   In:  r3 reason: a text that says why it ended
// (name unconfirmed)
H3_REPLACE_INT(821E4770, game_note_end_in_log, {
    constexpr uint32_t kMainText = 0x8203B254, kGameText = 0x8203CD44;
    const uint32_t reason = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Does a level run? {(byte) it is stopped, +1 (byte) it runs, .., +63520 (byte) it is loaded}
    if (!(TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0 && Load8(TlsSlot(ctx, kGame) +
        1) != 0))
        return reason;
    // Only in the campaign (1)
    if (Load32(TlsSlot(ctx, kGame) + 16) != 1)
        return reason;
    if (Load8(TlsSlot(ctx, kGame) + 58772) == 0)
        return reason;
    const uint32_t text = frame.Address(48);
    Call(ctx, base, argument_list_initialize, text, 0u, reason, 2u, kMainText, kGameText);
    return text;
})

// Notes that the list of levels has changed.
// (name unconfirmed)
H3_REPLACE_INT(821E4A28, levels_note_change, {
    constexpr uint32_t kPlace = 0x827DB5EB;
    Store8(kPlace, 1);
    return ctx.r3.u32;
})

// Writes what has gathered in a buffer into its file.
//   In:  r3 buffer: {file, memory, size, how much is in it}
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821E4F80, write_buffer_flush, {
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (int32_t(Load32(buffer + 12)) <= 0)
        return 1;
    const uint32_t isWritten = Call(ctx, base, file_write, Load32(buffer), Load32(buffer + 8), Load32(buffer + 4));
    Store32(buffer + 12, 0);
    return isWritten;
})

// Counts the letters of a text, but at most 128.
//   In:  r3 the text
//   Out: r3 = how many
H3_REPLACE_INT(821E4FD0, text_get_length_up_to_128, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kMost = 128;
    uint32_t length = 0;
    while (length < kMost && Load8(text + length) != 0)
        ++length;
    return length;
})

// Tells the part for the list of levels that a level has ended.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821E51E8, levels_dispose_from_old_map, {
    // 3 is the main menu: from now on no level is in use
    return Call(ctx, base, stored_files_note_level, ((Load32(TlsSlot(ctx, kGame) + 16) - 3) == 0 ? 1u : 0u));
})

// Tells whether a level may be played. In special versions of the game (such as the public test before it came out), only some can.
//   In:  r3 level: the number of the level
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821E5828, level_is_allowed_in_test_version, {
    const uint32_t level = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isTestVersion = Call(ctx, base, test_version_has_few_levels);
    // Three levels of the public test
    if (True(isTestVersion))
    {
        return level == 310 || level == 340 || level == 360 ? 1 : 0;
    }
    const uint32_t isOtherVersion = Call(ctx, base, test_version_lacks_campaign);
    if (True(isOtherVersion))
    {
        return level == 310 || level == 340 || level == 360 || level == 350 || level == 30 ? 1 : 0;
    }
    return 1;
})

// Gives the name of the level that this console plays now.
//   In:  r3 out: where to put it
//        r4 size: how many letters fit there
// (name unconfirmed)
H3_REPLACE_INT(821E5B00, levels_get_name_of_running, {
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kLevelsLock = 22;
    Store16(out, 0);
    // The number of the campaign (or -1), and that of the map
    const uint32_t mapAt = frame.Address(0), campaignAt = frame.Address(4);
    if (Load8(kLevelsAreReady) == 0 || !True(Call(ctx, base, network_session_get_map_ids, campaignAt, mapAt)) || Load32(mapAt) == kNone)
        return out;
    // Look for it in the list of campaign levels or in that of maps, which another thread could change
    const uint32_t map = Load32(mapAt), level = frame.Address(16), iterator = frame.Address(20);
    Call(ctx, base, lock_take, kLevelsLock);
    Store32(iterator, Load32(Load32(campaignAt) == kNone ? kMatchLevels : kCampaignLevels));
    FillWords(iterator + 4, kNone, 2);
    do
        Store32(level, Call(ctx, base, data_iterator_next, iterator));
    while (Load32(level) != 0 && Load32(Load32(level) + 4) != map);
    if (Load32(level) != 0)
        Call(ctx, base, ustrncpy, out, Load32(level) + 8, size);
    Call(ctx, base, lock_release, kLevelsLock);
    return out;
})

// Does one step of the search for files that describe levels: first begins it, then reads one file each time.
//   In:  r3 state: {the step; +4 the state of the search}
//   Out: r3 = 1 when all are read
// (name unconfirmed)
H3_REPLACE_INT(821E5CD0, levels_search_descriptions_step, {
    constexpr uint32_t kFolderName = 0x82000E18, kAllFiles = 0x8203BAF8, kInfoFormat = 0x8203D188, kCampaignEnding = 0x8203D190,
        kMapInfoEnding = 0x8203D19C;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 848);
    const uint32_t step = Load32(state);
    // Step 0: look into the folder "d:\\maps\\info"
    if (step < 1)
    {
        Store32(kMapsFolder, kFolderName);
        // The name of the folder is put together from two parts
        Call(ctx, base, text_print_limited, frame.Address(320), 256u, kInfoFormat, kFolderName);
        const uint32_t folder = Call(ctx, base, file_reference_make, frame.Address(48), frame.Address(320), 1u);
        Call(ctx, base, file_search_begin, Load32(state + 4), 0u, folder, kAllFiles);
        Store32(state, Load32(state) + 1);
    }
    else if (step == 1)
    {
        // Step 1: one file each time, until there are no more
        const uint32_t isThere = Call(ctx, base, file_search_next, Load32(state + 4), frame.Address(48), frame.Address(32));
        if (True(isThere))
        {
            // The ending of the file's name tells the kind
            // 1 is the whole path, 8 only the ending
            Call(ctx, base, file_reference_get_path, frame.Address(48), 1u, frame.Address(320));
            Call(ctx, base, file_reference_get_path, frame.Address(48), 8u, frame.Address(576));
            const uint32_t isCampaign = Call(ctx, base, csstricmp, frame.Address(576), kCampaignEnding);
            if (isCampaign == 0)
            {
                Call(ctx, base, campaign_description_read_file, frame.Address(48), frame.Address(320), 0u);
            }
            else
            {
                const uint32_t isLevel = Call(ctx, base, csstricmp, frame.Address(576), kMapInfoEnding);
                if (isLevel == 0)
                    Call(ctx, base, level_description_read_file, frame.Address(48), frame.Address(320), 0u);
            }
        }
        else
        {
            // No more files. Step 2 means that all are read
            Call(ctx, base, file_search_end, Load32(state + 4));
            Store32(state, Load32(state) + 1);
        }
    }
    return ((Load32(state) - 2) == 0 ? 1u : 0u);
})

// Prepares the part for saved films when the program starts.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821E72F8, saved_film_initialize, {
    constexpr uint32_t kKinds = 14, kNumbersInPreferences = 0x2C174, kLockOfPreferences = 57, kThreadWithoutState = 3;
    GuestFrame frame(ctx, base, 112);
    const uint32_t isTaken = frame.Address(0);
    Store32(kSavedFilmSettings, 0);
    // No level so far, so there are no names of maps and rules for stored files
    Store32(kSaveTexts, 0);
    Store32(kSaveTextMapVariant, 0);
    Store32(kSaveTextGameVariant, 0);
    Store32(kSaveTextCampaignMap, 0);
    Store32(kSaveTextDifficulty, 0);
    // For 14 kinds of files the number that the next name gets, such as "Film 12". They are kept in the state that all threads share
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        uint32_t number = 0;
        // Before the threads run, and in one kind of thread, that state can't be read
        if (Load32(kThreadsRun) != 0 && TlsSlot(ctx, tls::kThreadIndex) != kThreadWithoutState)
        {
            // Open it, if this thread hasn't done so already. No other thread may change it then
            Store8(isTaken, 0);
            if (TlsSlot(ctx, tls::kPreferences) == 0)
            {
                Call(ctx, base, lock_take, kLockOfPreferences);
                Store8(isTaken, 1);
                Store32(Load32(ctx.r13.u32) + tls::kPreferences, kSharedGameState);
            }
            number = Load32(TlsSlot(ctx, tls::kPreferences) + kNumbersInPreferences + kind * 4);
            Call(ctx, base, stored_settings_release, isTaken);
        }
        Store32(kNextFileNumbers + kind * 4, number);
    }
    return Call(ctx, base, saved_film_begin_program);
})

// Prepares the film for a new level, and forgets the names of the map and the rules of the one before.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821E73F8, saved_film_initialize_for_new_map, {
    Store32(kSavedFilmSettings, 0);
    // They are put into the names of stored files
    Store32(kSaveTexts, 0);
    Store32(kSaveTextMapVariant, 0);
    Store32(kSaveTextGameVariant, 0);
    Store32(kSaveTextCampaignMap, 0);
    Store32(kSaveTextDifficulty, 0);
    return Call(ctx, base, saved_film_initialize_for_new_map_helper);
})

// Ends the recording or playing when a level ends.
//   Out: r3 as it came, or a leftover
H3_REPLACE_INT(821E7420, saved_film_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 16);
    // The main menu (3) has no film
    if (Load32(TlsSlot(ctx, kGame) + 16) == 3)
        return ctx.r3.u32;
    // The same level begins again, so the film goes on
    if (Load8(kLevelIsKept) != 0)
        return ctx.r3.u32;
    Call(ctx, base, film_file_close);
    Call(ctx, base, film_states_clear);
    // While a film plays, the console doesn't darken the screen. Now it may again
    const uint32_t done = Call(ctx, base, XEnableScreenSaver, 1u);
    Store8(kFilmSoundWaits, 1);
    return done;
})

// Ends the part for saved films together with the program.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821E7490, saved_film_dispose, {
    constexpr uint32_t kFileFunctions = 0x8275DDC0;
    GuestFrame frame(ctx, base, 16);
    // Write what is still waiting, and close the file
    Call(ctx, base, film_file_finish, vars::kFilmFile);
    const uint32_t isClosed = Call(ctx, base, stream_buffers_dispose, kFilmStream, kFileFunctions);
    Store8(vars::kFilm, 0);
    Store8(kFilmsAreReady, 0);
    return isClosed;
})

// Begins to read what a player has stored (films, rules, maps), if somebody with a profile sits at the controller.
//   In:  r3 controller: 0 to 3
// (name unconfirmed)
H3_REPLACE_INT(821E7B48, controller_update_files_of_player, {
    const uint32_t controller = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // 2512 bytes for each user of the console
    const uint32_t offset = controller * 2512;
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, offset + kConsoleUsers);
    if (!True(isSignedIn))
        return isSignedIn;
    const uint32_t device = Call(ctx, base, controller_get_storage, controller, 0u);
    // No place to store files was chosen
    if (device == kNone)
        return device;
    // 672 bytes for each user's list of files. What it has from this place is read anew
    const uint32_t listOffset = controller * 672;
    const uint32_t list = listOffset + kStoredFiles;
    Call(ctx, base, content_file_let_go, list, device, 1u);
    return Call(ctx, base, content_catalogue_remove, list, device);
})
