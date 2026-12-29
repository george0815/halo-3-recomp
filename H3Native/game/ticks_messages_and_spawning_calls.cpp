// One tick of the game, and what comes with it: packing everything that changes a tick, the messages that wait, the state that is read back from a
// film, writing a large file in pieces, and bringing a player into the world.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82098160, simulation_apply_before_game);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(82098870, players_count_active);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A2810, player_action_write);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(820A4098, match_read_step);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820A5810, simulation_event_list_encode);
H3_GAME_FUNCTION(820A58D0, message_list_empty);
H3_GAME_FUNCTION(820A6118, key_table_entry_set);
H3_GAME_FUNCTION(820A6230, film_record_step);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820A6830, simulation_update_apply);
H3_GAME_FUNCTION(820A6CF8, saved_files_update);
H3_GAME_FUNCTION(820A6F80, cinematic_sounds_update);
H3_GAME_FUNCTION(820A70C0, players_update_before_game);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A8A60, ai_step);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C4020, game_engine_update);
H3_GAME_FUNCTION(820D3D40, recordings_step);
H3_GAME_FUNCTION(820D3F88, match_statistics_update);
H3_GAME_FUNCTION(820D43F0, hs_threads_update);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D5D60, update_phases_count_work);
H3_GAME_FUNCTION(820D5EF8, breakable_surfaces_flush);
H3_GAME_FUNCTION(820D6028, objects_step);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82102B88, object_changes_flush);
H3_GAME_FUNCTION(82102C08, characters_update_stand_ins);
H3_GAME_FUNCTION(821032D8, physics_world_step);  // sound_system_step
H3_GAME_FUNCTION(821075A0, transform_records_refresh);
H3_GAME_FUNCTION(82107688, objects_interpolate);
H3_GAME_FUNCTION(821108A8, objects_update);
H3_GAME_FUNCTION(82112D58, impacts_update);
H3_GAME_FUNCTION(82115BF8, breakable_pieces_update);
H3_GAME_FUNCTION(82116060, effects_update);
H3_GAME_FUNCTION(82116870, lights_update);
H3_GAME_FUNCTION(82117508, game_engine_update_round);
H3_GAME_FUNCTION(82117850, players_update_after_game);
H3_GAME_FUNCTION(82118E90, campaign_points_update);
H3_GAME_FUNCTION(821195B0, checkpoint_update);
H3_GAME_FUNCTION(82119858, cinematic_update_screen);
H3_GAME_FUNCTION(82119B98, online_activity_countdowns_update);
H3_GAME_FUNCTION(8211A8C0, player_feedback_step);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A41C0, listeners_update);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);  // game_globals_option_304_active_not_3
H3_GAME_FUNCTION(821B9548, level_update_active_rooms);  // game_update_clusters
H3_GAME_FUNCTION(821B98B8, requests_random_seed_advance);
H3_GAME_FUNCTION(821B99D8, campaign_players_update);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821D9BD8, player_get_model_tags);
H3_GAME_FUNCTION(821DA4A0, player_move_next_to);
H3_GAME_FUNCTION(821DAB48, player_change_spawn_number);
H3_GAME_FUNCTION(821DABD0, player_get_spawn_place);
H3_GAME_FUNCTION(821DF5D8, player_give_things_from_last_level);
H3_GAME_FUNCTION(821E26B8, drawing_set_request);
H3_GAME_FUNCTION(821E2908, film_update_fast_forward);  // round_update_fade
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EE518, stream_finish_pieces);
H3_GAME_FUNCTION(821EED68, file_reader_next_buffer);
H3_GAME_FUNCTION(821FC628, sounds_make_quiet);
H3_GAME_FUNCTION(822032F0, camera_prepare);
H3_GAME_FUNCTION(8220AF70, player_get_colors);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221560, bitstream_write_bits_64);
H3_GAME_FUNCTION(822239F0, game_allegiance_set_pair);
H3_GAME_FUNCTION(82240EA0, team_object_clear);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(8227B2B8, player_give_start_weapons);
H3_GAME_FUNCTION(82281228, film_step_tick);
H3_GAME_FUNCTION(82290F80, scripted_camera_update);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82328558, unit_add_equipment);
H3_GAME_FUNCTION(82354DE0, player_model_apply_customization);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(823AE760, bitstream_write_camera_change);
H3_GAME_FUNCTION(823AEA30, bitstream_write_state_check);
H3_GAME_FUNCTION(8240FC68, bitstream_write_launch);
H3_GAME_FUNCTION(8244A578, screen_fade_update);
H3_GAME_FUNCTION(82472720, player_input_history_reset);
H3_GAME_FUNCTION(82474FF0, first_person_update);
H3_GAME_FUNCTION(82476988, first_person_set_body);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258EFF0, game_controlfp);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // All that is needed for one tick, for films and for other consoles {+0 number, +4 bits: 1 the world moves, +8 which players, one bit each, +12
    // more bits, +16 what each one does, 116 bytes each, +1872 and which of them are changed, .., +5184 checks, .., +5232 and +5260 messages}
    constexpr uint32_t kActions = 16, kActionSize = 116, kPlayerCount = 16;
    bool Has(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
}

// One tick of the whole game, 30 times a second: reads what the players do, and then moves everything one step, in a fixed order: scripts, creatures,
// objects, physics, effects, rules of the game, checkpoints, menus. When the world stands still only the first and the last part are done.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A39F0, game_tick, {
    constexpr uint32_t kTickRuns = 0xF835, kCountdownRuns = 0xF828, kCountdownIsOver = 0xF829, kCountdown = 0xF82C;  // in the game's state
    constexpr uint32_t kFormat = 0x82000D3C, kStatusLine = 0x82000E24;
    constexpr uint32_t kScriptPlacesSize = 20;
    constexpr uint32_t kTimerSize = 20;  // slots
    constexpr uint32_t kUserCount = 4, kTwoSeconds = 0x820242D8;
    GuestFrame frame(ctx, base, 5456);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t after = frame.Address(32), update = frame.Address(64);
    const uint32_t messages = update + 5232, lateMessages = update + 5260;
    const auto GameTime = [&] { return TlsSlot(ctx, kGameTime); };
    const auto WorldMoves = [&] { return (Load16(update + 4) & 1) != 0; };
    {
        const uint32_t clock = GameTime();
        Store8(TlsSlot(ctx, kGame) + kTickRuns, 1);
        Store16(update + 4, 0);
        Store16(after, 0);
        Call(ctx, base, status_line_print, kStatusLine, kFormat, Load32(clock + 12));
    }
    if (Load8(kChecksRounding) != 0)
        Call(ctx, base, game_controlfp, 0x0100001Fu, 0x000FFFFFu);

    // What do the players do in this tick?
    Call(ctx, base, match_read_step, 1u, update, after);
    Call(ctx, base, film_record_step, update);
    Store32(kLineCount, 0);
    Store32(TlsSlot(ctx, tls::kImplicitGeometry), 0);
    for (uint32_t i = 0; i < 128; ++i)
        Store32(TlsSlot(ctx, tls::kRipples) + 36 + i * 40, kNone);
    Store8(TlsSlot(ctx, tls::kDamageGlobals) + 2060, 1);
    Call(ctx, base, simulation_update_apply, update);
    Call(ctx, base, saved_files_update);
    if (WorldMoves())
    {
        if (Load32(kDisplaySettings) != 0)
        {
            const uint32_t signs = TlsSlot(ctx, tls::kChudGlobalData);  // {(bool) .., 40 bytes each, .., +320 when it was}
            Store32(signs + 320, Load32(GameTime() + 12));
            for (uint32_t i = 0; i < 8; ++i)
                Store8(signs + 1 + i * 40, 0);
        }
        Call(ctx, base, cinematic_sounds_update);
        Call(ctx, base, players_update_before_game, update);
        Call(ctx, base, listeners_update, 0u);
        Call(ctx, base, requests_random_seed_advance, update);
        Call(ctx, base, ai_step);
        Call(ctx, base, recordings_step);
        Call(ctx, base, game_engine_update);
        Call(ctx, base, match_statistics_update);

        // Ends the scenes whose object is gone
        for (int32_t i = 0; i < int32_t(Load32(TlsSlot(ctx, tls::kCinematicNow) + 16)); ++i)
        {
            if (const uint32_t object = Load32(TlsSlot(ctx, tls::kCinematicNow) + 52 + uint32_t(i) * 40); object != kNone)
            {
                if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) == 0)
                    Call(ctx, base, team_object_clear, uint32_t(i));
            }
        }

        // Scripts may change these values, but only for themselves
        Copy(kScreenColorsKept, TlsSlot(ctx, tls::kHueSaturation), kScriptPlacesSize);
        Call(ctx, base, hs_threads_update);
        Copy(TlsSlot(ctx, tls::kHueSaturation), kScreenColorsKept, kScriptPlacesSize);

        // Moves everything in the world
        Call(ctx, base, level_update_active_rooms);
        Call(ctx, base, update_phases_count_work);
        Call(ctx, base, breakable_surfaces_flush);
        Call(ctx, base, objects_step);
        Call(ctx, base, object_changes_flush);
        Call(ctx, base, characters_update_stand_ins);
        Call(ctx, base, physics_world_step);
        Call(ctx, base, transform_records_refresh);
        Call(ctx, base, objects_interpolate);
        Call(ctx, base, objects_update);
        Call(ctx, base, impacts_update);
        Call(ctx, base, breakable_pieces_update);
        Call(ctx, base, effects_update);
        Call(ctx, base, lights_update);
        Call(ctx, base, game_engine_update_round);
        Call(ctx, base, players_update_after_game);
        Call(ctx, base, campaign_points_update);

        // Timers {.., +6 how many ticks each time, .., +12 how often still, +14 ticks until the next time, ..}
        const uint32_t timers = TlsSlot(ctx, tls::kAllegiances) + 4;
        for (int32_t i = 0; i < Short(TlsSlot(ctx, tls::kAllegiances)); ++i)
        {
            const uint32_t timer = timers + uint32_t(i) * kTimerSize;
            if (Short(timer + 14) <= 0)
                continue;
            const int32_t ticks = int16_t(Short(timer + 14) - 1);
            Store16(timer + 14, uint32_t(ticks));
            if (ticks != 0)
                continue;
            const int32_t times = int16_t(Short(timer + 12) - 1);
            Store16(timer + 12, uint32_t(times));
            if (times == 0)
                Call(ctx, base, game_allegiance_set_pair, timer, 0u, 0u, 1u);
            else
                Store16(timer + 14, Load16(timer + 6));
        }
        Call(ctx, base, campaign_players_update);

        // A countdown: something happens two seconds before its end, but not while a film is played
        const uint32_t game = TlsSlot(ctx, kGame);
        if (Load8(game + kCountdownRuns) != 0 && int32_t(Load32(game + kCountdown)) > 0)
        {
            const int32_t left = int32_t(Load32(game + kCountdown)) - 1;
            Store32(game + kCountdown, uint32_t(left));
            if (Load8(game + kCountdownIsOver) == 0 && !(Single(Real(GameTime() + 8) * Single(double(left))) > Real(kTwoSeconds)))
            {
                if (!True(Call(ctx, base, game_is_playback)))
                    Call(ctx, base, sounds_make_quiet);
                Store8(TlsSlot(ctx, kGame) + kCountdownIsOver, 1);
            }
        }
        Call(ctx, base, checkpoint_update);
        Call(ctx, base, cinematic_update_screen);
        Call(ctx, base, screen_fade_update, TlsSlot(ctx, tls::kDepthOfField));
        Call(ctx, base, online_activity_countdowns_update);

        // The arms and weapons that each of the players at this console sees
        for (uint32_t user = 0; user < kUserCount; ++user)
        {
            const uint32_t unit = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 200 + user * 4);
            if (True(Call(ctx, base, first_person_set_body, user, unit, 0u)))
                Call(ctx, base, first_person_update, user);
        }
        Call(ctx, base, player_feedback_step);
        const uint32_t notes = TlsSlot(ctx, tls::kObservers);
        for (const uint32_t at : {3877u, 3878u})
        {
            if (Load8(notes + at) != 0)
                Store8(notes + at, 0);
        }
        Call(ctx, base, scripted_camera_update);
    }
    else
        Call(ctx, base, object_changes_flush);

    // Tells the others what has happened, and gives the messages of this tick back
    Call(ctx, base, simulation_apply_before_game, update, after);
    if (WorldMoves())
        Store32(GameTime() + 12, Load32(GameTime() + 12) + 1);
    if (Load8(messages) != 0)
    {
        Call(ctx, base, message_list_empty, messages);
        Store8(messages, 0);
    }
    if (Load8(lateMessages) != 0)
        Call(ctx, base, message_list_empty, lateMessages);
    Call(ctx, base, status_line_print, kStatusLine, 0u);
    return ctx.r3.u32;
})

// Packs all that is needed for one tick, so that a film or another console can play it exactly the same way. First comes for each list which
// players it has something for, and then only those.
//   In:  r3 stream: the stream of bits
//        r4 the tick: see above
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A55F0, tick_update_write, {
    constexpr uint32_t kChanged = 1872, kChangedNumbers = 1876, kChangedValues = 1940, kChangedSize = 124;
    constexpr uint32_t kHasConsoles = 3924, kConsoles = 3928, kConsoleSize = 6;  // the addresses of the consoles in the network
    constexpr uint32_t kEntries = 4028, kEntrySize = 72;
    constexpr uint32_t kFirstCheck = 5184, kSecondCheck = 5188, kHasFilm = 5192, kFilm = 5196, kMessages = 5232, kLateMessages = 5260;
    const uint32_t stream = ctx.r3.u32, tick = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteSwitch = [&](uint32_t value) { Call(ctx, base, bitstream_write_bool, stream, value); };
    // Which tick it is, what kind, which players do something
    Write(Load32(tick), 32);
    Write(uint32_t(Short(tick + 4)), 4);
    Write(Load32(tick + 8), 16);
    Write(Load32(tick + 12), 27);
    // What each player does: sticks and buttons
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if (Has(Load32(tick + 8), i))
            Call(ctx, base, player_action_write, stream, tick + kActions + i * kActionSize);

    // Players who changed, with numbers to check that all consoles agree about them
    Write(Load32(tick + kChanged), 16);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if (Has(Load32(tick + kChanged), i))
        {
            Write(Load32(tick + kChangedNumbers + i * 4), 32);
            Call(ctx, base, bitstream_write_state_check, stream, tick + kChangedValues + i * kChangedSize);
        }

    // Which consoles take part, if that has changed
    WriteSwitch(Load8(tick + kHasConsoles));
    if (Load8(tick + kHasConsoles) != 0)
    {
        const uint32_t consoles = tick + kConsoles;  // {which ones, one bit each, +4 their addresses}
        Write(Load32(consoles), 16);
        for (uint32_t i = 0; i < kPlayerCount; ++i)
        {
            if (!Has(Load32(consoles), i))
                continue;
            uint64_t address = 0;
            for (uint32_t j = 0; j < kConsoleSize; ++j)
                address = address << 8 | Load8(consoles + 4 + i * kConsoleSize + j);
            Call(ctx, base, bitstream_write_bits_64, stream, Whole{address}, kConsoleSize * 8);
        }
    }

    // What was launched
    Write(Load32(tick + kEntries), 16);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if (Has(Load32(tick + kEntries), i))
            Call(ctx, base, bitstream_write_launch, stream, tick + kEntries + 4 + i * kEntrySize, 0u);

    // The camera of a film
    Write(Load32(tick + kHasFilm), 1);
    if ((Load32(tick + kHasFilm) & 1) != 0)
        Call(ctx, base, bitstream_write_camera_change, stream, tick + kFilm);
    // Two numbers that show later if a console went another way
    Write(Load32(tick + kFirstCheck), 32);
    Write(Load32(tick + kSecondCheck), 32);
    WriteSwitch(0);
    // And the messages of this tick
    Call(ctx, base, simulation_event_list_encode, tick + kMessages, stream);
    Call(ctx, base, simulation_event_list_encode, tick + kLateMessages, stream);
    return ctx.r3.u32;
})

// Empties a list of messages, and gives the memory of each one back.
//   In:  r3 the list {(bool) it is used, +4 how many are open, +8 how many bytes these have, +12 how many are in it, +16 their bytes, +20 the first
//        message {.., +4 the next one, +8 its size, .., 16 bytes in all before its content}, +24 the last one}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A58D0, message_list_empty, {
    constexpr uint32_t kHeaderSize = 16, kFirst = 20, kLast = 24;
    constexpr uint32_t kGetSize = 4, kFree = 0;  // functions of the one who gives memory
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(list) == 0)
        return ctx.r3.u32;
    while (Load32(list + kFirst) != 0)
    {
        // Takes the first one out of the list
        const uint32_t message = Load32(list + kFirst), bytes = Load32(message + 8) + kHeaderSize;
        Store32(list + kFirst, Load32(message + 4));
        Store32(list + 12, Load32(list + 12) - 1);
        Store32(list + 16, Load32(list + 16) - bytes);
        Store32(message + 4, 0);
        if (Load32(list + kFirst) == 0)
            Store32(list + kLast, 0);

        // Then it isn't open any more, and its memory is free
        Store32(list + 4, Load32(list + 4) - 1);
        Store32(list + 8, Load32(list + 8) - bytes);
        const uint32_t heap = Load32(Load32(kNetworkHeap));
        CallMethod(ctx, base, heap, kGetSize, message, frame.Address(0));
        const uint32_t owner = Load32(kNetworkHeap), heapNow = Load32(owner);
        CallMethod(ctx, base, heapNow, kFree, message, kNone);
        Store32(owner + 4, Load32(owner + 4) - 1);
    }
    return ctx.r3.u32;
})

// Notes what was read for a tick, and when it is from a film also how far the film is now. At the film's end the game is told so.
//   In:  r3 the tick: see above
//        r4 more: more about it: {.., +8 its place in the film}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A5FD8, tick_update_accept, {
    constexpr uint32_t kGameRuns = 1, kIsPlayed = 0xF820;  // in the game's state
    constexpr uint32_t kFilmEnded = 3;
    const uint32_t tick = ctx.r3.u32, more = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, key_table_entry_set, tick, more);
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && Load8(game + kIsPlayed) != 0 && Load8(game) == 0 && Load8(game + kGameRuns) != 0;
    // The rest is only for films
    if (!isRunning || !True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    atomics::Exchange(base, kFilmTick, Load32(more + 8));
    Call(ctx, base, drawing_set_request, Load32(tick + 5192), tick + 5196);
    if (True(Call(ctx, base, game_is_playback_not_3)))
        Call(ctx, base, film_update_fast_forward, Load32(more + 8));
    if (!True(Call(ctx, base, film_is_watched)) || True(Call(ctx, base, film_step_tick, tick, more)))
        return ctx.r3.u32;
    // There is no next tick: the film is over
    if (Load8(kFilmHasProblem) == 0)
    {
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, kFilmEnded);
    }
    return ctx.r3.u32;
})

// Puts data into a file that is written in the background: into one of two buffers. When that is full it is written, and the other one is
// used.
//   In:  r3 the file: {.., +4 two buffers, 32 bytes each: {address, +4 size, .., +12 written, +16 how full, +20 bytes to write, +24
//          bytes that were written, +28 (byte) it is free}, .., +104 mode, +108 state, .., +116 and +120 place in the file, .., +128 which
//          buffer, .., +134 (byte) it went wrong, +135 (byte) it has to wait for the other buffer}
//        r4 the data
//        r5 left: how many bytes
//        r6 out: where to put how many of them it took
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A6598, file_writer_put, {
    constexpr uint32_t kIsOff = 1;
    constexpr uint32_t kWasWritten = 0x82084F90;           // the function that tells if a buffer has been written
    constexpr uint32_t kReads = 1, kWrites = 1;            // a mode in which nothing can be put, and a state
    const uint32_t file = ctx.r3.u32, out = ctx.r6.u32;
    uint32_t data = ctx.r4.u32;
    int32_t left = ctx.r5.s32;
    GuestFrame frame(ctx, base, 64);
    const auto Buffer = [&] { return file + 4 + Load32(file + 128) * 32; };
    Store32(out, 0);
    // Can it be written at all? A file that is open for reading can't
    if (Load32(kFilesAreOff) == kIsOff || !True(Call(ctx, base, stream_can_be_written, file)) || Load32(kFilesAreOff) == kIsOff)
        return ctx.r3.u32;
    if (Load32(file + 104) == kReads)
        return ctx.r3.u32;
    // It was read before: finish that, and begin to write at the same place
    if (Load32(file + 104) > kReads && Load32(file + 108) != kWrites)
    {
        Call(ctx, base, stream_finish_pieces, file);
        const uint32_t place = Load32(file + 120);
        Store32(file + 128, 0);
        Store32(file + 108, kWrites);
        Store32(file + 116, place);
    }
    if (Load8(file + 135) != 0)
    {
        // The other buffer has to be written first. Was all of it written?
        const uint32_t buffer = Buffer();
        Call(ctx, base, wait_until_done, buffer + 28, kWasWritten, 0u, 0u, 0u, 0u);
        atomics::Barrier();
        if (Load32(buffer + 24) == Load32(buffer + 20))
        {
            const uint32_t empty = Buffer();
            atomics::Barrier();
            atomics::Exchange(base, empty + 20, 0);
            Store32(empty + 24, 0);
            Store32(empty + 16, 0);
            Store32(empty + 12, 0);
            atomics::Barrier();
            atomics::Exchange(base, empty + 28, 1);
        }
        else
            Store8(file + 134, 1);
        Store8(file + 135, 0);
    }
    // Fill the buffer. When it is full, send it off and go on with the other one
    while (left > 0)
    {
        const uint32_t buffer = Buffer(), used = Load32(buffer + 16);
        const int32_t room = int32_t(Load32(buffer + 4) - used), part = left > room ? room : left;
        if (part > 0)
        {
            Call(ctx, base, memory_copy, Load32(buffer) + used, data, uint32_t(part));
            Store32(buffer + 16, Load32(buffer + 16) + uint32_t(part));
        }
        else
            Call(ctx, base, file_reader_next_buffer, file);
        data += uint32_t(part);
        left -= part;
        Store32(out, Load32(out) + uint32_t(part));
        // Something went wrong (a full disk, for example): stop
        if (Load8(file + 134) != 0)
            break;
    }
    // Then the file is of no use any more
    if (Load8(file + 134) != 0)
        return Call(ctx, base, stream_close, file);
    Store32(file + 120, Load32(file + 120) + Load32(out));
    return ctx.r3.u32;
})

// Brings a player into the world: finds a place, makes their body (or takes one that was kept for them) and gives it its first weapons.
// All that is still known from the player's last life is forgotten.
//   In:  r3 the player
//        r4 wantedPlace: where to, or 0: at one of the starting places
//   Out: r3 = 1 if it worked (1 byte)
// (name unconfirmed)
H3_REPLACE_INT(820A79F8, player_spawn, {
    enum : uint32_t { kCampaign = 1, kMultiplayer = 2 };
    constexpr uint32_t kPlayerSize = 880, kWasThere = 8, kIsBackInCoop = 0x800, kWaitsForLife = 0xC000;  // bits of a player
    constexpr uint32_t kKeptBody = 208, kCreatures = 0x1003, kUp = 0x8203AAE4;
    constexpr uint32_t kProfiles = 584, kProfileSize = 84, kCoopProfile = 0x8203CD30;  // starting profiles; the name of one of them
    const uint32_t player = ctx.r3.u32, wantedPlace = ctx.r4.u32;
    GuestFrame frame(ctx, base, 688);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = TlsElement(ctx, kPlayers, player, kPlayerSize);
    const uint32_t search = frame.Address(16), place = frame.Address(16), looks = frame.Address(40);
    const auto Mode = [&] { return Load32(TlsSlot(ctx, kGame) + 16); };
    // Which of the four ways to choose the first weapons. 1 to 3 have a meaning only in some parts of the campaign
    const auto Choice = [&] { return int32_t(int8_t(Load8(record + 687))); };
    const auto BeginPlayers = [&] { BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers)); };
    const auto NextPlayer = [&] {
        const uint32_t next = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, next);
        return next;
    };

    // Gives the body its weapons in the campaign: by the scenario's starting profiles
    const auto GiveFirstWeapons = [&](uint32_t unit, uint32_t mode) {
        const uint32_t scenario = Load32(kScenario), isFirstLife = ~Load32(record + 4) >> 3 & 1;
        const bool hasChoice = Choice() > 0 && Choice() < 4;
        int32_t profile = (isFirstLife != 0 ? 1 : 0) + (hasChoice ? 2 : 0);
        if (isFirstLife != 0 && !hasChoice && mode == kCampaign && int32_t(Call(ctx, base, players_count_active)) > 1)
            for (int32_t i = 0; i < int32_t(Load32(scenario + kProfiles)); ++i)
                if (Call(ctx, base, game_strncmp, Load32(scenario + kProfiles + 4) + uint32_t(i) * kProfileSize, kCoopProfile, 32u) == 0)
                {
                    profile = i;
                    break;
                }
        const int32_t last = int32_t(Load32(scenario + kProfiles)) - 1;
        if (profile > last)
            profile = last;

        // In some missions the players get back what they had
        bool hasWeapons = false;
        if (isFirstLife == 0 && (Load16(scenario + 2) & 0x20) != 0)
        {
            BeginPlayers();
            uint32_t next = NextPlayer();
            for (uint32_t i = 0; next != 0 && i < 4; ++i)
            {
                if (Load32(search + 8) == player)
                {
                    const uint32_t kept = TlsSlot(ctx, kGame) + 348 + i * 30;
                    hasWeapons = kept != 0 && True(Call(ctx, base, player_give_things_from_last_level, kept, unit));
                    break;
                }
                next = NextPlayer();
            }
        }
        if (!hasWeapons && profile >= 0 && profile < int32_t(Load32(scenario + kProfiles)))
            Call(ctx, base, unit_add_equipment, unit, uint32_t(int32_t(int16_t(profile))), 1u, isFirstLife);
    };

    const auto MakeBody = [&] {
        // In the campaign there may be a body from before
        if (Mode() == kCampaign)
        {
            const uint32_t old = Load32(record + 48);
            Store32(record + 48, kNone);
            if (old != kNone)
            {
                if ((Load32(Data(ctx, old) + 4) >> 7 & 1) != 0)
                    Call(ctx, base, object_set_frozen, old, 0u);
                if ((Load32(Data(ctx, old) + 276) >> 2 & 1) == 0)
                {
                    // It is still alive: the player goes on with it
                    Call(ctx, base, object_set_active, old);
                    Call(ctx, base, object_set_hidden, old, 0u);
                    Call(ctx, base, player_set_unit, player, old);
                    return true;
                }
                Call(ctx, base, object_delete, old);
            }
        }
        // New bodies come from the host
        if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
            return true;
        const uint32_t yaw = frame.Address(32), pitch = frame.Address(56), kind = frame.Address(64), variant = frame.Address(68);
        // Where, with which direction, and what do they look like?
        if (!True(Call(ctx, base, player_get_spawn_place, player, place, yaw, pitch)))
            return false;
        Call(ctx, base, player_get_model_tags, player, kind, variant);
        const uint32_t bodyTag = Load32(kind);
        if (bodyTag == kNone)
            return false;

        // {.., +12 variant, .., +28 place, +40 forward, +52 up, .., +92 player, .., +100 team, .., +116 which colors, +120 colors, ..}
        const uint32_t description = frame.Address(80);
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        const auto KeptBody = [&] { return Load32(TlsSlot(ctx, tls::kPlayersGlobals) + kKeptBody); };
        uint32_t unit = KeptBody();
        const bool wasKept = unit != kNone && Call(ctx, base, object_try_and_get_and_verify_type, unit, kCreatures) != 0;
        // A body that was kept for them: only put it there
        if (wasKept)
        {
            if (wantedPlace != 0)
                Copy(place, wantedPlace, 12);
            ctx.f1.f64 = Real(yaw);
            Call(ctx, base, vector_from_angle, looks);
            Call(ctx, base, object_move_and_tell, KeptBody(), place, looks, kUp, 0u, 0u);
            Call(ctx, base, object_set_hidden, KeptBody(), 0u);
            Call(ctx, base, object_set_active, KeptBody());
            unit = KeptBody();
            Store32(TlsSlot(ctx, tls::kPlayersGlobals) + kKeptBody, kNone);
        }
        else
        {
            const uint32_t colors = frame.Address(480), hasColors = frame.Address(0);
            // A new body: describe it (kind, place, direction, player, team, colors), and make it
            Call(ctx, base, object_description_begin, description, bodyTag, kNone, 0u);
            const double angle = Real(yaw);
            Store32(description + 12, Load32(variant));
            Copy(description + 28, place, 12);
            ctx.f1.f64 = angle;
            Call(ctx, base, vector_from_angle, description + 40);
            Store32(description + 92, player);
            Copy(description + 52, kUp, 12);
            Store32(description + 100, Load32(record + 312));
            uint32_t team = 0;
            if (Mode() == kMultiplayer)
                team = True(Call(ctx, base, engine_has_teams)) ? Load32(record + 312) : kNone;
            Call(ctx, base, player_get_colors, player, record + 112, team, colors, hasColors);
            if (Load8(hasColors) != 0)
            {
                Store32(description + 116, Load32(description + 116) | 7);
                Call(ctx, base, memory_copy, description + 120, colors, 48u);
            }
            if (Mode() != kCampaign)
                Call(ctx, base, player_model_apply_customization, record + 112, description);
            if (wantedPlace != 0)
                Copy(description + 28, wantedPlace, 12);
            Copy(looks, description + 40, 12);
            unit = Call(ctx, base, object_new, description);
            if (unit == kNone)
                return false;
            // Some starting places look up or down
            if (const double up = Real(pitch); up != Real(kZero))
            {
                StoreFloat(pitch, angle);
                StoreFloat(pitch + 4, up);
                const uint32_t data = Data(ctx, unit);
                Call(ctx, base, vector3d_from_angles, data + 412, pitch);
                Copy(looks, data + 412, 12);
            }
        }
        if (unit == kNone)
            return false;
        // It is the player's body now. Tell the rules of the match and the other consoles
        Call(ctx, base, player_set_unit, player, unit);
        Call(ctx, base, game_mode_objects_attach, unit);
        Call(ctx, base, object_changed, unit, 0x4000u);
        Call(ctx, base, player_set_facing, player, looks);
        Call(ctx, base, player_change_spawn_number, player);
        const uint32_t mode = Mode();
        // Weapons: the rules of the match say which; in the campaign the scenario does
        if (mode == kMultiplayer)
            Call(ctx, base, player_give_start_weapons, unit);
        else if (!wasKept)
            GiveFirstWeapons(unit, mode);
        return true;
    };
    if (!MakeBody())
        return 0;

    // Forgets the last life
    Store32(record + 4, Load32(record + 4) & ~kWaitsForLife);
    StoreFloat(record + 692, Real(kZero));
    Store32(record + 688, 0);
    Store16(record + 664, 0);
    Store16(record + 666, 0);
    uint32_t controller = kNone;
    // All controllers of this player begin anew, too: buttons, effects, camera
    while (player != kNone)
    {
        controller = Call(ctx, base, player_next_user_get, player, controller);
        if (controller == kNone)
            break;
        Call(ctx, base, player_input_history_reset, controller);
        const uint32_t input = TlsSlot(ctx, tls::kPlayerEffects) + 52 + controller * 164;
        for (uint32_t i = 24; i < 76; i += 4)
            Store32(input + i, 0);
        Store16(input + 128, 0);
        Store16(input + 130, 0);
        Store8(input + 140, Load8(input + 140) & ~3u);
        Call(ctx, base, camera_prepare, TlsSlot(ctx, tls::kObservers) + 4 + controller * 968);
    }

    // For how many seconds nobody can hurt it
    uint32_t seconds = 1;
    if (Mode() == kMultiplayer)
        if (const uint32_t wanted = Load8(TlsSlot(ctx, kGame) + 16 + 552 + 271); wanted > 1)
            seconds = wanted;
    Store32(record + 760, kNone);
    Store16(record + 684, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)) * seconds);
    const uint32_t bits = Load32(record + 4);
    Store8(record + 686, bits >> 3 & 1);
    if (Mode() == kCampaign && (bits & kWasThere) != 0 && Choice() != 0 && Choice() != 1)
    {
        // It begins next to the first other player that is alive
        BeginPlayers();
        for (uint32_t other = NextPlayer(); other != 0; other = NextPlayer())
        {
            const uint32_t unit = Load32(other + 40);
            if (unit == kNone || (Load32(other + 4) & kWasThere) != 0)
                continue;
            Call(ctx, base, object_get_origin, unit, place);
            Call(ctx, base, player_move_next_to, player, unit, place, 1u, 1u);
            break;
        }
    }
    if (Mode() == kCampaign && True(Call(ctx, base, game_has_several_coop_players)))
        Store32(record + 4, Load32(record + 4) | kIsBackInCoop);
    Store32(record + 4, Load32(record + 4) & ~kWasThere);
    return 1;
})
