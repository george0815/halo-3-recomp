// Commands of the level scripts for players, sounds, displays, objectives, saving and multiplayer.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include <algorithm>

namespace simulation = h3::native::simulation;  // how this console works together with others
namespace game_events = h3::native::game_events;

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081FF0, csstrstr);  // sound_class_enable_ducker
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);  // game_is_cooperative
H3_GAME_FUNCTION(82098870, players_count_active);  // game_coop_player_count
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D45D0, hs_thread_array_cursor_next);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);  // object_wake_physics
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F3F40, players_find_incoming_projectile);
H3_GAME_FUNCTION(820F7AD8, effects_contain_a_player);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(821194D8, game_over_latch_set);  // game_lost
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(8217A670, game_time_get_seconds);  // interpolator_restart_all
H3_GAME_FUNCTION(821A01F0, font_set_emergency);
H3_GAME_FUNCTION(821A2F38, sound_predict_load);
H3_GAME_FUNCTION(821A9CD0, designer_zone_activate);
H3_GAME_FUNCTION(821A9F50, main_request_zone_set_load);  // switch_zone_set
H3_GAME_FUNCTION(821A9FD8, main_request_zone_set_change);  // prepare_to_switch_to_zone_set
H3_GAME_FUNCTION(821B4308, tag_resource_is_loaded);  // tag_is_active
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821B8D38, game_award_level_complete_achievements);
H3_GAME_FUNCTION(821B9010, game_won);
H3_GAME_FUNCTION(821B9180, game_insertion_point_unlock);
H3_GAME_FUNCTION(821D7098, game_time_set_speed);
H3_GAME_FUNCTION(821DEE60, players_scan_flags);
H3_GAME_FUNCTION(821E11F0, film_request_speed);
H3_GAME_FUNCTION(821E1290, saved_film_set_repro_mode);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F7410, user_next_active_get);  // player_training_activate_flashlight
H3_GAME_FUNCTION(821F9E68, sound_global_effect_set);
H3_GAME_FUNCTION(821FA140, sound_group_end);
H3_GAME_FUNCTION(821FB270, sound_classes_set_gain);  // sound_class_set_gain_db
H3_GAME_FUNCTION(821FD138, sound_impulse_trigger);
H3_GAME_FUNCTION(821FD238, sound_impulse_start_3d);
H3_GAME_FUNCTION(821FD398, sound_impulse_mark_as_outro);
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(821FDD60, sound_impulse_time);
H3_GAME_FUNCTION(821FDE38, sound_impulse_language_time);
H3_GAME_FUNCTION(821FDF68, sound_impulse_time_2);
H3_GAME_FUNCTION(82200528, looping_sound_find_newest);
H3_GAME_FUNCTION(82200768, sound_looping_stop);
H3_GAME_FUNCTION(822085C8, engine_round_counts);  // mp_round_started
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(822166D8, player0_get_looking_up);
H3_GAME_FUNCTION(82216740, player_control_set_pitch);
H3_GAME_FUNCTION(82216A40, player_control_set_blend);
H3_GAME_FUNCTION(82216B08, player_control_lock_gaze);
H3_GAME_FUNCTION(82217E10, session_get_highest_finished_difficulty);
H3_GAME_FUNCTION(822242A0, player_training_activate);
H3_GAME_FUNCTION(82240830, cinematic_subtitle);
H3_GAME_FUNCTION(82240FE8, film_scene_forget);  // cinematic_destroy
H3_GAME_FUNCTION(82241CA0, recorded_animation_play);
H3_GAME_FUNCTION(82241F08, recorded_animation_find);
H3_GAME_FUNCTION(82242A50, curve_cosine);
H3_GAME_FUNCTION(82242BA8, interpolator_find);
H3_GAME_FUNCTION(82242D10, interpolator_shape_fraction);
H3_GAME_FUNCTION(82242E10, interpolator_begin_change);  // interpolator_start
H3_GAME_FUNCTION(82242E90, interpolator_get_current_value);
H3_GAME_FUNCTION(82242F20, interpolator_evaluate_at_time_fraction);
H3_GAME_FUNCTION(82242FF0, interpolator_evaluate_at_time);
H3_GAME_FUNCTION(82243100, interpolator_evaluate_at_time_delta);
H3_GAME_FUNCTION(82243388, game_safe_to_save);
H3_GAME_FUNCTION(8224D098, hs_runtime_start_scripts);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(822879A8, sound_effect_find);
H3_GAME_FUNCTION(8228A720, sound_set_filter_level);
H3_GAME_FUNCTION(8229AB28, mp_respawn_override_timers);
H3_GAME_FUNCTION(8229AC18, mp_object_set_team);
H3_GAME_FUNCTION(822BB518, object_list_walk);
H3_GAME_FUNCTION(8231C860, named_object_make);
H3_GAME_FUNCTION(82327610, units_find_playing_animation);
H3_GAME_FUNCTION(8235C388, item_find_with_count_354);
H3_GAME_FUNCTION(82364118, add_recycling_volume);
H3_GAME_FUNCTION(8236D508, unit_state_change);  // motor_set_state
H3_GAME_FUNCTION(823A53C0, user_has_achievement);
H3_GAME_FUNCTION(823A5458, user_give_achievement);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(8244D6D0, scripted_exposure_start);
H3_GAME_FUNCTION(8244D778, scripted_exposure_set);  // render_exposure_set_environment_darken
H3_GAME_FUNCTION(82458828, set_performance_throttle);
H3_GAME_FUNCTION(82458B80, get_performance_throttle);
H3_GAME_FUNCTION(82471900, range_set_from_duration);  // chud_cinematic_fade
H3_GAME_FUNCTION(824728E0, chud_texture_cam);
H3_GAME_FUNCTION(8247C8A0, user_settings_set_look_inversion);  // controller_set_look_invert
H3_GAME_FUNCTION(8247CF80, user_settings_set_insertion_point);
H3_GAME_FUNCTION(82487830, hud_show_again_for_all);
H3_GAME_FUNCTION(82487930, play_cortana_effect);
H3_GAME_FUNCTION(82491A20, hud_nav_points_remove_flag);
H3_GAME_FUNCTION(824FAAC8, fighting_character_find);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82506518, hs_scripts_forget_threads);
H3_GAME_FUNCTION(825066F0, object_attach_actor);
H3_GAME_FUNCTION(825067A8, object_list_attach_actors);
H3_GAME_FUNCTION(82506880, object_list_detach_actors);
H3_GAME_FUNCTION(825083B8, ai_make_allegiance);
H3_GAME_FUNCTION(8250AFA8, script_place_characters);
H3_GAME_FUNCTION(8250B100, ai_place_squad);
H3_GAME_FUNCTION(8250B180, ai_kill);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::game::EngineOfMatch;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::scripts;
    using namespace h3::native::vars;

    // Where the addresses of some of the game's tables are

    // The handle of the next player who is in the game, or kNone after the last one
    uint32_t NextPlayer(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        const uint32_t index = Call(ctx, base, data_next_index, TlsSlot(ctx, kPlayers), uint32_t(uint16_t(player + 1))),
            table = TlsSlot(ctx, kPlayers);
        return index == kNone ? kNone : Load16(Load32(table + 68) + index * Load32(table + 36)) << 16 | index;
    }
    // Which achievement has this name? kNone if none has
    uint32_t FindAchievement(uint32_t name)
    {
        constexpr uint32_t kNames = 0x82027298, kCount = 49;
        for (uint32_t i = 0; i < kCount; ++i)
        {
            if (Load32(kNames + i * 4) == name)
                return i;
        }
        return kNone;
    }

    // The wishes for the main loop to store or load the state for tests: a switch for each, and the name of the file (64 bytes)
    constexpr uint32_t kCoreSaveWish = 0x82948F7D, kCoreLoadWish = 0x82948F7E, kCoreFileName = 0x82948F7F;
    constexpr uint32_t kUsualCoreName = 0x8203B24C;  // "core"
    void WishForCore(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t fileName)
    {
        Store8(wish, 1);
        Call(ctx, base, csstrncpy, kCoreFileName, fileName, 64u);
        Store8(kMainWishCore, 0);
    }
    // The answer to a script that asks for a value of one of the level's named numbers. If it wants a share, the value is changed into a share of
    // the way from the lowest to the highest number. In "place" is which number it is; the answer is put together there too
    uint32_t AnswerNamedNumber(PPCContext& ctx, uint8_t* base, uint32_t thread, uint32_t place, double value, bool wantsShare)
    {
        if (wantsShare)
        {
            ctx.f1.f64 = value;
            Call(ctx, base, interpolator_shape_fraction, Load32(place));
            value = ctx.f1.f64;
        }
        StoreFloat(place, value);
        return Answer(ctx, base, thread, Load32(place));
    }

    // Halo 3's terminals have numbers from 1 on, and the players' part of the game state keeps one bit for each. Is it set for this object?
    //   bitsAt: where in that part the bits are (2 bytes): kTerminalsRead or kTerminalsOpened
    constexpr uint32_t kTerminalsRead = 212, kTerminalsOpened = 214;
    bool HasTerminalBit(const PPCContext& ctx, uint32_t object, uint32_t bitsAt)
    {
        constexpr uint32_t kIsTerminal = 1 << 4;  // of the kinds of objects
        const uint32_t data = Data(ctx, object);
        if ((ShiftBit(Signed8(Load8(data + 154))) & kIsTerminal) == 0)
            return false;
        const int32_t terminal = Short(TagData(Load32(data)) + 408);
        return terminal > 0 && (ShiftBit(uint32_t(terminal - 1)) & SignedShort(TlsSlot(ctx, tls::kPlayersGlobals) + bitsAt)) != 0;
    }
}

// Keeps a number between two others: gives the first, but not less than the second and not more than the third.
// In scripts: "pin".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
//   The script gets: a fraction
H3_REPLACE_INT(822BC240, hs_pin, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    uint32_t answer = arguments;
    // 0 means: the script isn't finished with working out the arguments, so there is nothing to do yet
    if (arguments == 0)
        return answer;
    const double lowest = Real(arguments + 4);
    const double given = Real(arguments);
    const double highest = Real(arguments + 8);
    // Not less than the lower border
    double atLeast = 0;
    if (given > lowest)
        atLeast = given;
    else
        atLeast = lowest;
    // .. and not more than the upper one. The original works the first step out a second time here
    double pinned = 0;
    if (atLeast < highest)
    {
        if (given > lowest)
            pinned = given;
        else
            pinned = lowest;
    }
    else
        pinned = highest;
    return Answer(ctx, base, thread, RealAsWord(pinned));
})

// What some commands do that have no use in the finished game: nothing. The answer is 0.
// In scripts: "ai_allow_dormant" and "ai_playfight".
//   The script gives: {a set of animations, +4 a name, +8 a character or vehicle, +12 a marked place, +16 a number}
// (name unconfirmed)
H3_REPLACE_INT(822DBB00, hs_print_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, 0);
})

// A trigger volume that loads another set of level parts when a player enters it works, or not.
// In scripts: "zone_set_trigger_volume_enable".
//   The script gives: {a name, +4 yes or no}
H3_REPLACE_INT(822BCC68, hs_zone_set_trigger_volume_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t mayLoad = Load8(arguments + 4), name = Load32(arguments), scenario = Load32(kScenario);
    // The level has a list of the volumes that load parts: +632 how many, +636 where they are, 8 bytes each
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 632)); ++i)
    {
        // +4 is the number of the trigger volume; its own list (+612) has 68 bytes for each, first the name
        const uint32_t volume = SignedShort(Load32(scenario + 636) + i * 8 + 4);
        if (volume == kNone || Load32(volume * 68 + Load32(scenario + 612)) != name)
            continue;
        // One bit for each volume, 32 in a word, from +164 of the players' part of the game state on. It says "switched off"
        const uint32_t word = TlsSlot(ctx, tls::kPlayersGlobals) + 164 + (i >> 5) * 4, bit = ShiftBit(i & 31), oldBits = Load32(word);
        Store32(word, mayLoad != 0 ? oldBits & ~bit : oldBits | bit);
    }
    return Answer(ctx, base, thread, 0);
})

// A border that gently pushes players back works, or not.
// In scripts: "soft_ceiling_enable".
//   The script gives: {a name, +4 yes or no}
H3_REPLACE_INT(822BD490, hs_soft_ceiling_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t isOn = Load8(arguments + 4), name = Load32(arguments), scenario = Load32(kScenario);
    // The level's list of soft borders: +572 how many, +576 where they are, 12 bytes each, the name at +4
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 572)); ++i)
    {
        if (Load32(Load32(scenario + 576) + i * 12 + 4) != name)
            continue;
        // One bit for each border, 32 in a word. Here it says "switched on"
        const uint32_t word = TlsSlot(ctx, tls::kSoftSurfaces) + (i >> 5) * 4, bit = ShiftBit(i & 31), oldBits = Load32(word);
        Store32(word, isOn != 0 ? oldBits | bit : oldBits & ~bit);
    }
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a list of objects}
// (name unconfirmed)
H3_REPLACE_INT(822BF278, hs_command_121, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_walk, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a list of objects}
// (name unconfirmed)
H3_REPLACE_INT(822BF2E8, hs_command_123, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_walk, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Turns the objects of the multiplayer games on or off.
// In scripts: "game_engine_objects".
//   The script gets: a list of objects
H3_REPLACE_INT(822BFAC8, hs_game_engine_objects, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The answer is a new list; NONE when there is no room for one more
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list != kNone)
    {
        // Only while one of the ten kinds of multiplayer games runs, and only if that kind has anything of its own
        const uint32_t game = TlsSlot(ctx, tls::kGameEngineGlobals);
        if (EngineOfMatch(ctx) != 0)
        {
            // Puts each object that belongs to the game into the list: +81232 how many, then 16 bytes for each, the object first
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(game + 81232)); ++i)
                Call(ctx, base, object_list_link_new, list, Load32(game + 81236 + i * 16));
        }
    }
    return Answer(ctx, base, thread, list);
})

// Gives a random number between two others.
// In scripts: "real_random_range".
//   The script gives: {a fraction, +4 a fraction}
//   The script gets: a fraction
H3_REPLACE_INT(822BFC40, hs_real_random_range, {
    constexpr uint32_t kHalfwordToFraction = 0x82000B34;  // 0.000015259022
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double from = Real(arguments);
    const double to = Real(arguments + 4);
    // The game's own next random number. All consoles make the same ones, so this has to happen in the same order everywhere
    const uint32_t oldSeed = Load32(TlsSlot(ctx, tls::kRandomState));
    const uint32_t scaledSeed = oldSeed * 0x19660D;
    const uint32_t newSeed = scaledSeed + 0x3C6EF35F;
    Store32(TlsSlot(ctx, tls::kRandomState), newSeed);
    // The upper 16 bits become a number from 0 to 1, and that one a number between the two borders
    const double toFraction = Real(kHalfwordToFraction);
    return Answer(ctx, base, thread,
        RealAsWord(Single(Single(Single(double(newSeed >> 16)) * toFraction) * Single(to - from) + from)));
})

// A command of the level scripts whose name isn't known. Asks the same question about a character as the next two commands, with 0 as the
// third argument.
//   The script gives: {a character or vehicle, +4 a value}
//   The script gets: yes or no
// (name unconfirmed)
H3_REPLACE_INT(822BFFE8, hs_command_162, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, recorded_animation_play, Load32(arguments), uint32_t(Load16(arguments + 4)), 0u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a character or vehicle, +4 a value}
//   The script gets: yes or no
// (name unconfirmed)
H3_REPLACE_INT(822C0068, hs_command_163, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, recorded_animation_play, Load32(arguments), uint32_t(Load16(arguments + 4)), 8u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a vehicle, +4 a value}
//   The script gets: yes or no
// (name unconfirmed)
H3_REPLACE_INT(822C00E8, hs_command_164, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, recorded_animation_play, Load32(arguments), uint32_t(Load16(arguments + 4)), 16u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a character or vehicle}
// (name unconfirmed)
H3_REPLACE_INT(822C0168, hs_command_165, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t entry = Call(ctx, base, recorded_animation_find, Load32(arguments), 0u);
    // The two lowest bits at +10 are set; what they mean isn't known
    if (entry != 0)
        Store16(entry + 10, uint32_t(Load16(entry + 10)) | 3);
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known. Gives a time of a character's entry (the one that the command before marks), changed
// from the game's ticks into the scripts' own ones, of which there are 30 in a second.
//   The script gives: {a character or vehicle}
//   The script gets: a number
// (name unconfirmed)
H3_REPLACE_INT(822C01F0, hs_command_166, {
    constexpr uint32_t kScriptTicksPerSecond = 0x8202AF7C;  // 30.0
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t entry = Call(ctx, base, recorded_animation_find, unit, 0u);
    uint32_t scriptTicks = 0;
    // The entry has to belong to this character still
    if (entry != 0 && Load32(entry + 4) == unit)
    {
        const uint32_t ticks = Load16(entry + 8);
        const double scriptTicksPerSecond = Real(kScriptTicksPerSecond);
        const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
        const double half = Real(kHalf);
        // Ticks x seconds per tick x 30, and a half, so that it is rounded
        scriptTicks = uint32_t(ppc::Fctiwz(Single((Single(Single(double(int32_t(ticks))) * secondsPerTick)) * scriptTicksPerSecond + half)));
    }
    return Answer(ctx, base, thread, ShortAsWord(scriptTicks));
})

// Turns lights on or off, for the developers.
// In scripts: "render_lights".
//   The script gives: {yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C02C8, hs_render_lights, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    Store8(TlsSlot(ctx, tls::kLightGlobals) + 8, flag);
    return Answer(ctx, base, thread, FlagAsWord(flag));
})

// Sets the colors of the finished picture back to what is usual.
// In scripts: "render_postprocess_color_tweaking_reset".
H3_REPLACE_INT(822C0A40, hs_render_postprocess_color_tweaking_reset, {
    constexpr uint32_t kRenderPostprocessSaturation = 0x830F5C84, kRenderPostprocessRedFilter = 0x830F5C88,
        kRenderPostprocessGreenFilter = 0x830F5C8C, kRenderPostprocessBlueFilter = 0x830F5C90;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Forgets the colors that were kept, then full strength (1) for everything
    StoreFloat(kScreenColorsKept, Real(kZero));
    const double one = Real(kOne);
    StoreFloat(kRenderPostprocessSaturation, one);
    StoreFloat(kRenderPostprocessRedFilter, one);
    StoreFloat(kRenderPostprocessGreenFilter, one);
    StoreFloat(kRenderPostprocessBlueFilter, one);
    return Answer(ctx, base, thread, 0);
})

// What some commands do that have no use in the finished game: nothing. The answer is 0.
// In scripts: "ai_is_attacking" and "ai_rotate_scenario".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a fraction}
//   The script gets: yes or no
H3_REPLACE_INT(822C1B10, hs_preferred_animation_list_add_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, FlagAsWord(0));
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a character or vehicle, +4 characters}
// (name unconfirmed)
H3_REPLACE_INT(822C4C50, hs_command_325, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_attach_actor, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a list of objects, +4 characters}
// (name unconfirmed)
H3_REPLACE_INT(822C4CC0, hs_command_326, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_attach_actors, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a character or vehicle}
// (name unconfirmed)
H3_REPLACE_INT(822C4D30, hs_command_327, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    // Only a character that the game itself plays has an actor, its number is at +364 of the body
    if (unit != kNone)
    {
        const uint32_t actor = Load32(Data(ctx, unit) + 364);
        if (actor != kNone)
            Call(ctx, base, actor_delete, actor, 0u);
    }
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a list of objects}
// (name unconfirmed)
H3_REPLACE_INT(822C4DD0, hs_command_328, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_detach_actors, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Has a player finished the campaign on easy?
// In scripts: "campaign_is_finished_easy".
//   The script gets: yes or no
H3_REPLACE_INT(822C8798, hs_campaign_is_finished_easy, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(4), 0);
    Call(ctx, base, session_get_highest_finished_difficulty, frame.Address(0));
    Store8(frame.Address(4), (uint32_t(std::countl_zero(Signed8(Load8(frame.Address(0))))) != 0 ? 1u : 0u));
    return Answer(ctx, base, thread, Load32(frame.Address(4)));
})

// Has a player finished the campaign on normal?
// In scripts: "campaign_is_finished_normal".
//   The script gets: yes or no
H3_REPLACE_INT(822C87F0, hs_campaign_is_finished_normal, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The call gives back the hardest level (one byte) on which somebody has finished it: 1 normal, 2 heroic, 3 legendary
    Store32(frame.Address(4), 0);
    Call(ctx, base, session_get_highest_finished_difficulty, frame.Address(0));
    const uint32_t yes = int8_t(uint32_t(Load8(frame.Address(0)))) < 1 ? 0u : 1u;
    Store8(frame.Address(4), yes);
    return Answer(ctx, base, thread, Load32(frame.Address(4)));
})

// Has a player finished the campaign on heroic?
// In scripts: "campaign_is_finished_heroic".
//   The script gets: yes or no
H3_REPLACE_INT(822C8848, hs_campaign_is_finished_heroic, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The hardest level (one byte) on which somebody has finished it: 1 normal, 2 heroic, 3 legendary
    Store32(frame.Address(4), 0);
    Call(ctx, base, session_get_highest_finished_difficulty, frame.Address(0));
    const uint32_t yes = int8_t(uint32_t(Load8(frame.Address(0)))) < 2 ? 0u : 1u;
    Store8(frame.Address(4), yes);
    return Answer(ctx, base, thread, Load32(frame.Address(4)));
})

// Has a player finished the campaign on legendary?
// In scripts: "campaign_is_finished_legendary".
//   The script gets: yes or no
H3_REPLACE_INT(822C88A0, hs_campaign_is_finished_legendary, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The hardest level (one byte) on which somebody has finished it: 1 normal, 2 heroic, 3 legendary
    Store32(frame.Address(4), 0);
    Call(ctx, base, session_get_highest_finished_difficulty, frame.Address(0));
    const uint32_t yes = int8_t(uint32_t(Load8(frame.Address(0)))) < 3 ? 0u : 1u;
    Store8(frame.Address(4), yes);
    return Answer(ctx, base, thread, Load32(frame.Address(4)));
})

// Gives how hard the game is; easy counts as normal. Outside of the campaign the answer is always normal.
// In scripts: "game_difficulty_get".
//   The script gets: a difficulty
H3_REPLACE_INT(822D3FA8, hs_game_difficulty_get, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // +16 is the kind of game (1 the campaign), +332 how hard: 0 easy, 1 normal, 2 heroic, 3 legendary
    const uint32_t kindOfGame = Load32(TlsSlot(ctx, kGame) + 16);
    const uint32_t difficulty = kindOfGame == 1 ? SignedShort(TlsSlot(ctx, kGame) + 332) : 1;
    uint32_t atLeastNormal = 0;
    // At least normal: scripts that only know normal, heroic and legendary don't have to think of easy
    if (int16_t(difficulty) <= 1)
    {
        atLeastNormal = 1;
    }
    else if (kindOfGame == 1)
        atLeastNormal = SignedShort(TlsSlot(ctx, kGame) + 332);
    else
        atLeastNormal = 1;
    return Answer(ctx, base, thread, ShortAsWord(atLeastNormal));
})

// Gives how hard the game is, as it was chosen.
// In scripts: "game_difficulty_get_real".
//   The script gets: a difficulty
H3_REPLACE_INT(822D4038, hs_game_difficulty_get_real, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only the campaign (kind 1) has a difficulty; everything else counts as normal
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const uint32_t difficulty = SignedShort(TlsSlot(ctx, kGame) + 332);
        return Answer(ctx, base, thread, ShortAsWord(difficulty));
    }
    return Answer(ctx, base, thread, ShortAsWord(1));
})

// Gives the number of the point at which the players have begun the level.
// In scripts: "game_insertion_point_get".
//   The script gets: a number
H3_REPLACE_INT(822D4098, hs_game_insertion_point_get, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Only the campaign (kind 1) has such points; 0 is the beginning of the level
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const uint32_t insertionPoint = SignedShort(TlsSlot(ctx, kGame) + 334);
        return Answer(ctx, base, thread, ShortAsWord(insertionPoint));
    }
    return Answer(ctx, base, thread, ShortAsWord(0));
})

// No player looks through a scope any more.
// In scripts: "players_unzoom_all".
H3_REPLACE_INT(822D42D0, hs_players_unzoom_all, {
    const uint32_t thread = ctx.r4.u32;
    // Four controllers, 236 bytes each: +58 is how far the scope is on (NONE: not at all), +212 a mark that belongs to it
    for (uint32_t user = 0; user < 4; ++user)
    {
        const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * 236;
        Store16(control + 58, kNone);
        Store8(control + 212, 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Players can't pick up weapons, or can again.
// In scripts: "player_disable_weapon_pickup".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D4418, hs_player_disable_weapon_pickup, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 6, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Players can turn their view, or can't.
// In scripts: "player_camera_control".
//   The script gives: {yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822D4620, hs_player_camera_control, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    // The lowest bit says "the view stays where it is", so it is the other way round than what the script gives
    const uint32_t oldBits = Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 12);
    if (flag == 0)
    {
        Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 12, oldBits | 1);
        return Answer(ctx, base, thread, FlagAsWord(flag));
    }
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 12, oldBits & ~1u);
    return Answer(ctx, base, thread, FlagAsWord(flag));
})

// Has a player pressed the button for jumping since the last reset?
// In scripts: "player_action_test_jump".
//   The script gets: yes or no
H3_REPLACE_INT(822D46E8, hs_player_action_test_jump, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 1) & 1));
})

// Has a player pulled the first trigger since the last reset?
// In scripts: "player_action_test_primary_trigger".
//   The script gets: yes or no
H3_REPLACE_INT(822D4730, hs_player_action_test_primary_trigger, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 4) & 1));
})

// Has a player pulled the trigger for grenades since the last reset?
// In scripts: "player_action_test_grenade_trigger".
//   The script gets: yes or no
H3_REPLACE_INT(822D4778, hs_player_action_test_grenade_trigger, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 5) & 1));
})

// Has a player pressed the button for the light since the last reset?
// In scripts: "player_action_test_vision_trigger".
//   The script gets: yes or no
H3_REPLACE_INT(822D47C0, hs_player_action_test_vision_trigger, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 20) & 1));
})

// Has a player pressed the button for the scope since the last reset?
// In scripts: "player_action_test_zoom".
//   The script gets: yes or no
H3_REPLACE_INT(822D4808, hs_player_action_test_zoom, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 9) & 1));
})

// Has a player pressed the button that changes weapons since the last reset?
// In scripts: "player_action_test_rotate_weapons".
//   The script gets: yes or no
H3_REPLACE_INT(822D4850, hs_player_action_test_rotate_weapons, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 7) & 1));
})

// Has a player pressed the button that changes grenades since the last reset?
// In scripts: "player_action_test_rotate_grenades".
//   The script gets: yes or no
H3_REPLACE_INT(822D4898, hs_player_action_test_rotate_grenades, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 8) & 1));
})

// Has a player pressed the button for striking since the last reset?
// In scripts: "player_action_test_melee".
//   The script gets: yes or no
H3_REPLACE_INT(822D48E0, hs_player_action_test_melee, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 6) & 1));
})

// Has a player pressed the button for using things since the last reset? From now on the game takes note of that button.
// In scripts: "player_action_test_action".
//   The script gets: yes or no
H3_REPLACE_INT(822D4928, hs_player_action_test_action, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 0 in both words: watch this button, and keep it from doing what it usually does
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4) | 1);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8) | 1);
    // Which of the watched buttons were pressed, one bit each. This word is kept for all consoles alike
    const uint32_t pressedButtons = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord(pressedButtons & 1));
})

// Has a player pressed the button for "yes" since the last reset? From now on the game takes note of that button.
// In scripts: "player_action_test_accept".
//   The script gets: yes or no
H3_REPLACE_INT(822D4990, hs_player_action_test_accept, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 2 in both words: watch this button, and keep it from doing what it usually does
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4) | 4);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8) | 4);
    const uint32_t pressedButtons = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((pressedButtons >> 2) & 1));
})

// Has a player pressed the button for "back" since the last reset? From now on the game takes note of that button.
// In scripts: "player_action_test_cancel".
//   The script gets: yes or no
H3_REPLACE_INT(822D49F8, hs_player_action_test_cancel, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 3 in both words: watch this button, and keep it from doing what it usually does
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 4) | 8);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8) | 8);
    const uint32_t pressedButtons = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((pressedButtons >> 3) & 1));
})

// Has a player looked up since the last reset?
// In scripts: "player_action_test_look_relative_up".
//   The script gets: yes or no
H3_REPLACE_INT(822D4A60, hs_player_action_test_look_relative_up, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 10) & 1));
})

// Has a player looked down since the last reset?
// In scripts: "player_action_test_look_relative_down".
//   The script gets: yes or no
H3_REPLACE_INT(822D4AA8, hs_player_action_test_look_relative_down, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 11) & 1));
})

// Has a player looked left since the last reset?
// In scripts: "player_action_test_look_relative_left".
//   The script gets: yes or no
H3_REPLACE_INT(822D4AF0, hs_player_action_test_look_relative_left, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 12) & 1));
})

// Has a player looked right since the last reset?
// In scripts: "player_action_test_look_relative_right".
//   The script gets: yes or no
H3_REPLACE_INT(822D4B38, hs_player_action_test_look_relative_right, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 13) & 1));
})

// Has a player looked in all four directions since the last reset?
// In scripts: "player_action_test_look_relative_all_directions".
//   The script gets: yes or no
H3_REPLACE_INT(822D4B80, hs_player_action_test_look_relative_all_directions, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord(((value & 0x3C00) != 0 ? 1u : 0u)));
})

// Has a player moved in all four directions since the last reset?
// In scripts: "player_action_test_move_relative_all_directions".
//   The script gets: yes or no
H3_REPLACE_INT(822D4BD8, hs_player_action_test_move_relative_all_directions, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord(((value & 0x3C000) != 0 ? 1u : 0u)));
})

// Has a player pressed the button that skips a cinematic since the last reset?
// In scripts: "player_action_test_cinematic_skip".
//   The script gets: yes or no
H3_REPLACE_INT(822D4C30, hs_player_action_test_cinematic_skip, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 25) & 1));
})

// Has a player pressed Start since the last reset?
// In scripts: "player_action_test_start".
//   The script gets: yes or no
H3_REPLACE_INT(822D4C78, hs_player_action_test_start, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 18) & 1));
})

// Has a player pressed Back since the last reset?
// In scripts: "player_action_test_back".
//   The script gets: yes or no
H3_REPLACE_INT(822D4CC0, hs_player_action_test_back, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 19) & 1));
})

// Has the first player looked up? For the first steps of the game.
// In scripts: "player0_looking_up".
//   The script gets: yes or no
H3_REPLACE_INT(822D4D08, hs_player0_looking_up, {
    constexpr uint32_t kFarEnough = 0x827614F0;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, player0_get_looking_up);
    const double pitch = ctx.f1.f64;
    // How far the view is turned up now, against the angle that counts as "looks up"
    const uint32_t yes = pitch < Real(kFarEnough) ? 0u : 1u;
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Has the first player looked down? For the first steps of the game.
// In scripts: "player0_looking_down".
//   The script gets: yes or no
H3_REPLACE_INT(822D4D58, hs_player0_looking_down, {
    constexpr uint32_t kFarEnough = 0x827614F0;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, player0_get_looking_up);
    const double pitch = ctx.f1.f64;
    // Down is a negative angle, so it is turned round before it is compared
    const uint32_t yes = -pitch < Real(kFarEnough) ? 0u : 1u;
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Turns the first player's view up or down to this angle, over some ticks.
// In scripts: "player0_set_pitch".
//   The script gives: {a fraction, +4 a number}
H3_REPLACE_INT(822D4DB0, hs_player0_set_pitch, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, player_control_set_pitch, 0u, 0u, Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Turns the second player's view up or down to this angle, over some ticks.
// In scripts: "player1_set_pitch".
//   The script gives: {a fraction, +4 a number}
H3_REPLACE_INT(822D4E28, hs_player1_set_pitch, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, player_control_set_pitch, 1u, 0u, Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Turns the third player's view up or down to this angle, over some ticks.
// In scripts: "player2_set_pitch".
//   The script gives: {a fraction, +4 a number}
H3_REPLACE_INT(822D4EA0, hs_player2_set_pitch, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, player_control_set_pitch, 2u, 0u, Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Turns the fourth player's view up or down to this angle, over some ticks.
// In scripts: "player3_set_pitch".
//   The script gives: {a fraction, +4 a number}
H3_REPLACE_INT(822D4F18, hs_player3_set_pitch, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, player_control_set_pitch, 3u, 0u, Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Begins the test whether players can look up, for the training.
// In scripts: "player_action_test_look_up_begin".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822D4F90, hs_player_action_test_look_up_begin, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double second = Real(arguments + 4);
    const double first = Real(arguments);
    const uint32_t oldBits = Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8);
    // Two bits hold the usual buttons back while the player tries, a third one in the first word says that "up" is wanted
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, oldBits | 4096);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, (oldBits | 4096) | 8192);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals), Load32(TlsSlot(ctx, tls::kPlayerControlGlobals)) | 0x200000);
    // The two angles between which the view has to go
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1408, second);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1412, first);
    return Answer(ctx, base, thread, 0);
})

// Begins the test whether players can look down, for the training.
// In scripts: "player_action_test_look_down_begin".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822D5038, hs_player_action_test_look_down_begin, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double second = Real(arguments + 4);
    const double first = Real(arguments);
    const uint32_t oldBits = Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8);
    // The same two bits as for "up", but another one in the first word: "down" is wanted
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, oldBits | 4096);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, (oldBits | 4096) | 8192);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals), Load32(TlsSlot(ctx, tls::kPlayerControlGlobals)) | 0x400000);
    // The two angles between which the view has to go
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1408, second);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1412, first);
    return Answer(ctx, base, thread, 0);
})

// Ends the test whether players can look up or down.
// In scripts: "player_action_test_look_pitch_end".
H3_REPLACE_INT(822D50E0, hs_player_action_test_look_pitch_end, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    const uint32_t oldBits = Load32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8);
    // Takes away what the two tests have set: 0x1000 and 0x2000 here, 0x200000 (up) and 0x400000 (down) in the first word
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, oldBits & 0xFFFFEFFF);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals) + 8, oldBits & 0xFFFFCFFF);
    const uint32_t oldWishes = Load32(TlsSlot(ctx, tls::kPlayerControlGlobals));
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals), oldWishes & 0xFFDFFFFF);
    Store32(TlsSlot(ctx, tls::kPlayerControlGlobals), oldWishes & 0xFF9FFFFF);
    // .. and the two angles
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1408, zero);
    StoreFloat(TlsSlot(ctx, tls::kPlayerControlGlobals) + 1412, zero);
    return Answer(ctx, base, thread, 0);
})

// Has a player pushed the look stick forward since the last reset?
// In scripts: "player_action_test_lookstick_forward".
//   The script gets: yes or no
H3_REPLACE_INT(822D5138, hs_player_action_test_lookstick_forward, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord((value >> 23) & 1));
})

// Has a player pulled the look stick back since the last reset?
// In scripts: "player_action_test_lookstick_backward".
//   The script gets: yes or no
H3_REPLACE_INT(822D5180, hs_player_action_test_lookstick_backward, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load8(TlsSlot(ctx, tls::kPlayerControlDeterministic));
    return Answer(ctx, base, thread, FlagAsWord(value & 1));
})

// Begins the level anew.
// In scripts: "map_reset".
H3_REPLACE_INT(822D51C8, hs_map_reset, {
    const uint32_t thread = ctx.r4.u32;
    Store8(kMainWishRestart, 1);
    Store8(kMainWishRestartKind, 0);
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a number}
// (name unconfirmed)
H3_REPLACE_INT(822D51F0, hs_command_739, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, main_request_zone_set_load, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Changes to another set of the level's parts.
// In scripts: "switch_zone_set".
//   The script gives: {a set of level parts}
H3_REPLACE_INT(822D5260, hs_switch_zone_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, main_request_zone_set_load, SignedShort(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets the game run slower or faster: goes from the first speed to the second one within some seconds. 1 is the usual speed.
// In scripts: "game_rate".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822D5330, hs_game_rate, {
    constexpr uint32_t kFastest = 0x82024264, kSlowest = 0x8203385C;  // 5 and 0.2
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double slowest = Real(kSlowest), fastest = Real(kFastest), zero = Real(kZero), seconds = Real(arguments + 8);
    const auto Pin = [&](double speed) { return !(speed > slowest) ? slowest : speed < fastest ? speed : fastest; };
    const double first = Pin(Real(arguments)), second = Pin(Real(arguments + 4));
    // With a time: notes {time gone by, whole time, from, to}, and the clock does the rest. Without: at once the second speed
    if (seconds > zero)
    {
        const uint32_t change = TlsSlot(ctx, kGameTime) + 24;
        StoreFloat(change, zero);
        StoreFloat(change + 4, seconds);
        StoreFloat(change + 8, first);
        StoreFloat(change + 12, second);
    }
    ctx.f1.f64 = seconds > zero ? first : second;
    Call(ctx, base, game_time_set_speed);
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
// (name unconfirmed)
H3_REPLACE_INT(822D7178, hs_command_857, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, game_won);
    return Answer(ctx, base, thread, 0);
})

// The players have lost, or not.
// In scripts: "game_lost".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D71B0, hs_game_lost, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, game_over_latch_set, uint32_t(Load8(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Do several players play the campaign together?
// In scripts: "game_is_cooperative".
//   The script gets: yes or no
H3_REPLACE_INT(822D7248, hs_game_is_cooperative, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isCooperative = Call(ctx, base, game_has_several_coop_players);
    return Answer(ctx, base, thread, FlagAsWord(isCooperative));
})

// Is this one of the makers' tests?
// In scripts: "game_is_playtest".
//   The script gets: yes or no
H3_REPLACE_INT(822D7290, hs_game_is_playtest, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load8(TlsSlot(ctx, kGame) + 318);
    return Answer(ctx, base, thread, FlagAsWord(value));
})

// Players may use their flashlights, or not.
// In scripts: "game_in_progress".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D72D8, hs_game_can_use_flashlights, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    // Only when something changes
    if (Load8(TlsSlot(ctx, tls::kLightGlobals)) != flag)
    {
        Store8(TlsSlot(ctx, tls::kLightGlobals), flag);
        const uint32_t isInProgress = Call(ctx, base, game_in_progress);
        if (True(isInProgress))
        {
            // Notes the tick from which on they may be used, so that the hint about it can come some time later
            Store32(TlsSlot(ctx, tls::kLightGlobals) + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
            return Answer(ctx, base, thread, 0);
        }
        Store32(TlsSlot(ctx, tls::kLightGlobals) + 4, 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets the players begin the level at this point from now on.
// In scripts: "game_insertion_point_unlock".
//   The script gives: {a number}
H3_REPLACE_INT(822D7388, hs_game_insertion_point_unlock, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, game_insertion_point_unlock, uint32_t(Load16(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Players can't begin the level at this point any more.
// In scripts: "game_insertion_point_lock".
//   The script gives: {a number}
H3_REPLACE_INT(822D73F8, hs_game_insertion_point_lock, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t point = Load16(arguments);
    // There are four such points in a level, and only in the campaign (kind of game 1). Watching a film must not change what is
    // stored for the players
    if (point < 4 && Load32(TlsSlot(ctx, kGame) + 16) == 1 && !True(Call(ctx, base, game_is_playback)))
    {
        // Which level this is, from its two numbers
        const uint32_t level = Call(ctx, base, campaign_get_index_of_level, Load32(TlsSlot(ctx, kGame) + 44), Load32(TlsSlot(ctx, kGame) + 48));
        // For each of the four users who is there: stores that this point is closed (the 0)
        for (uint32_t user = 0; user != kNone; user = NextUser(user))
        {
            const uint32_t userOffset = user * 2512;
            if (True(Call(ctx, base, user_is_present, kConsoleUsers + userOffset)))
                Call(ctx, base, user_settings_set_insertion_point, kUserSettingsKept + userOffset, Signed16(level), point, 0u, 1u);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known. Asks whether the user of a controller has an achievement.
//   The script gives: {a controller, +4 the achievement's name}
//   The script gets: yes or no
// (name unconfirmed)
H3_REPLACE_INT(822D74F8, hs_command_872, {
    constexpr uint32_t kUsers = 4;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The answer is a byte in a word
    const uint32_t answer = frame.Address(0);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t controller = SignedShort(arguments), achievement = FindAchievement(Load32(arguments + 4));
    Store8(answer, controller < kUsers && achievement != kNone ? Call(ctx, base, user_has_achievement, controller, achievement) : 0);
    return Answer(ctx, base, thread, Load32(answer));
})

// A command of the level scripts whose name isn't known. Gives the user of a controller an achievement.
//   The script gives: {a controller, +4 the achievement's name}
// (name unconfirmed)
H3_REPLACE_INT(822D75E8, hs_command_873, {
    constexpr uint32_t kUsers = 4;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t controller = SignedShort(arguments), achievement = FindAchievement(Load32(arguments + 4));
    if (controller < kUsers && achievement != kNone)
        Call(ctx, base, user_give_achievement, controller, achievement);
    return Answer(ctx, base, thread, 0);
})

// Loads the stored state of the game from a file, for the developers.
// In scripts: "core_load".
H3_REPLACE_INT(822D76B0, hs_core_load, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    WishForCore(ctx, base, kCoreLoadWish, kUsualCoreName);
    return Answer(ctx, base, thread, 0);
})

// Loads the stored state of the game from the file with this name, for the developers.
// In scripts: "core_load_name".
//   The script gives: {a text}
H3_REPLACE_INT(822D7718, hs_core_load_name, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    WishForCore(ctx, base, kCoreLoadWish, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Stores the state of the game in a file, for the developers.
// In scripts: "core_save".
H3_REPLACE_INT(822D77B0, hs_core_save, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    WishForCore(ctx, base, kCoreSaveWish, kUsualCoreName);
    return Answer(ctx, base, thread, 0);
})

// Stores the state of the game in the file with this name, for the developers.
// In scripts: "core_save_name".
//   The script gives: {a text}
H3_REPLACE_INT(822D7818, hs_core_save_name, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    WishForCore(ctx, base, kCoreSaveWish, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Is it a good moment to save: no danger near?
// In scripts: "game_safe_to_save".
//   The script gets: yes or no
H3_REPLACE_INT(822D78C0, hs_game_safe_to_save, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, game_safe_to_save);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Is it calm enough for somebody to talk? Not while something dangerous flies toward a player or while one of the marks about the players
// says that there is a fight.
// In scripts: "game_safe_to_speak".
//   The script gets: yes or no
H3_REPLACE_INT(822D7908, hs_game_safe_to_speak, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Two answers lie on the stack: +4 what the script gets, and the search needs a place at +8
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), 0);
    const uint32_t incomingProjectile = Call(ctx, base, players_find_incoming_projectile, frame.Address(8));
    if (!True(incomingProjectile))
    {
        // Looks at all players; the first of the two marks counts here
        Call(ctx, base, players_scan_flags, frame.Address(0), frame.Address(1));
        if (Load8(frame.Address(0)) == 0)
            Store8(frame.Address(4), 1);
        else
            Store8(frame.Address(4), 0);
    }
    else
    {
        Store8(frame.Address(4), 0);
    }
    return Answer(ctx, base, thread, Load32(frame.Address(4)));
})

// Is it quiet? No, if one of five things goes on: something flies toward a player, somebody has thrown something, an effect is at a player,
// a character plays an animation, or one of the game's own characters fights.
// In scripts: "game_all_quiet".
//   The script gets: yes or no
H3_REPLACE_INT(822D7990, hs_game_all_quiet, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The functions note here what they have found; nobody asks for it. The answer is a byte in a word
    const uint32_t found = frame.Address(0), answer = frame.Address(4);
    Store32(found, kNone);
    Store32(answer, 0);
    // One question after the other; the first yes ends it
    const bool isLoud = True(Call(ctx, base, players_find_incoming_projectile, found)) || True(Call(ctx, base, item_find_with_count_354, found))
        || True(Call(ctx, base, effects_contain_a_player)) || True(Call(ctx, base, units_find_playing_animation, found))
            || True(Call(ctx, base, fighting_character_find, found));
    Store8(answer, isLoud ? 0 : 1);
    return Answer(ctx, base, thread, Load32(answer));
})

// Gives up a save that waits for a good moment.
// In scripts: "game_save_cancel".
H3_REPLACE_INT(822D7A98, hs_game_save_cancel, {
    const uint32_t thread = ctx.r4.u32;
    Store32(TlsSlot(ctx, tls::kGameSave), 0);
    return Answer(ctx, base, thread, 0);
})

// Saves at the next good moment, however long that takes.
// In scripts: "game_save_no_timeout".
H3_REPLACE_INT(822D7AB8, hs_game_save_no_timeout, {
    const uint32_t thread = ctx.r4.u32;
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameSave))) < 2)
    {
        Store32(TlsSlot(ctx, tls::kGameSave), 2);
        Store32(TlsSlot(ctx, tls::kGameSave) + 4, 0);
        Store32(TlsSlot(ctx, tls::kGameSave) + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store32(TlsSlot(ctx, tls::kGameSave) + 12, 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Saves at once.
// In scripts: "game_save_immediate".
H3_REPLACE_INT(822D7B00, hs_game_save_immediate, {
    const uint32_t thread = ctx.r4.u32;
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameSave))) < 3)
    {
        Store32(TlsSlot(ctx, tls::kGameSave), 3);
        Store32(TlsSlot(ctx, tls::kGameSave) + 4, 0);
        Store32(TlsSlot(ctx, tls::kGameSave) + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store32(TlsSlot(ctx, tls::kGameSave) + 12, 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Does a save wait for a good moment?
// In scripts: "game_saving".
//   The script gets: yes or no
H3_REPLACE_INT(822D7B48, hs_game_saving, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load8(kMainWishSkip);
    const uint32_t yes = value != 0 || Load32(TlsSlot(ctx, tls::kGameSave)) != 0 ? 1u : 0u;
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Loads a sound that will be needed soon.
// In scripts: "sound_impulse_predict".
//   The script gives: {a sound}
H3_REPLACE_INT(822D7C18, hs_sound_impulse_predict, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, sound_predict_load, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Plays a sound on an object, by its number in the sound's list.
// In scripts: "sound_impulse_trigger".
//   The script gives: {a sound, +4 an object, +8 a fraction, +12 a number}
H3_REPLACE_INT(822D7C88, hs_sound_impulse_trigger, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, sound_impulse_trigger, Load32(arguments), Load32(arguments + 4), 0u, Load32(arguments + 12));
    return Answer(ctx, base, thread, 0);
})

// Plays a sound on an object, this loud.
// In scripts: "sound_impulse_start".
//   The script gives: {a sound, +4 an object, +8 a fraction}
H3_REPLACE_INT(822D7D00, hs_sound_impulse_start, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, scripted_sound_play, Load32(arguments), Load32(arguments + 4), 0u, 0u, 0u, kNone, 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays a sound on an object, for a cinematic.
// In scripts: "sound_impulse_start_cinematic".
//   The script gives: {a sound, +4 an object, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822D7D88, hs_sound_impulse_start_cinematic, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments + 4);
    const double unused = Real(arguments + 12);
    const uint32_t sound = Load32(arguments);
    const double scale = Real(arguments + 8);
    // The original works out how loud it shall be in decibels twice and uses neither of them
    ctx.f1.f64 = Real(arguments + 16);
    Call(ctx, base, gain_to_decibels);
    ctx.f1.f64 = unused;
    Call(ctx, base, gain_to_decibels);
    // So the sound begins with the script's first number only
    ctx.f1.f64 = scale;
    Call(ctx, base, scripted_sound_play, sound, object, 0u, 0u, 0u, kNone, 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays a sound on an object, with an effect.
// In scripts: "sound_impulse_start_effect".
//   The script gives: {a sound, +4 an object, +8 a fraction, +12 a name}
H3_REPLACE_INT(822D7E30, hs_sound_impulse_start_effect, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, scripted_sound_play, Load32(arguments), Load32(arguments + 4), 0u, 0u, 0u, Load32(arguments + 12), 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays a sound on an object, with a subtitle.
// In scripts: "sound_impulse_start_with_subtitle".
//   The script gives: {a sound, +4 an object, +8 a fraction, +12 a name, +16 a name}
H3_REPLACE_INT(822D7EB8, hs_sound_impulse_start_with_subtitle, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The sound says how long it is (in the frame), and the subtitle stays for that time
    const uint32_t name = Load32(arguments + 16);
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, scripted_sound_play, Load32(arguments), Load32(arguments + 4), 0u, 0u, 0u, Load32(arguments + 12), frame.Address(0));
    ctx.f1.f64 = Real(frame.Address(0));
    Call(ctx, base, cinematic_subtitle, name);
    return Answer(ctx, base, thread, 0);
})

// How many ticks does a sound still play?
// In scripts: "sound_impulse_time".
//   The script gives: {a sound}
//   The script gets: a number
H3_REPLACE_INT(822D7F58, hs_sound_impulse_time, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, sound_impulse_time, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// How many ticks does a sound still play?
// In scripts: "sound_impulse_time".
//   The script gives: {a sound, +4 a number}
//   The script gets: a number
H3_REPLACE_INT(822D7FC8, hs_sound_impulse_time_2, {
    constexpr uint32_t kScriptTicksPerSecond = 0x8202AF7C;  // 30.0
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t ticks = Call(ctx, base, sound_impulse_time_2, Load32(arguments), Load32(arguments + 4));
    // Scripts count 30 ticks in a second, however many the game makes (+8 is the length of one). The half makes it the nearest whole number
    const double scriptTicks = Real(kScriptTicksPerSecond), seconds = Single(ToReal(ticks) * Real(TlsSlot(ctx, kGameTime) + 8));
    return Answer(ctx, base, thread, ToWhole(Single(seconds * scriptTicks + Real(kHalf))));
})

// How many ticks is a sound long in the player's language?
// In scripts: "sound_impulse_language_time".
//   The script gives: {a sound}
//   The script gets: a number
H3_REPLACE_INT(822D8080, hs_sound_impulse_language_time, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, sound_impulse_language_time, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// Plays a sound from a direction.
// In scripts: "sound_impulse_start_3d".
//   The script gives: {a sound, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822D8160, hs_sound_impulse_start_3d, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, sound_impulse_start_3d, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Marks a sound as one of the end, which goes on when the others stop.
// In scripts: "sound_impulse_mark_as_outro".
//   The script gives: {a sound}
H3_REPLACE_INT(822D81D8, hs_sound_impulse_mark_as_outro, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, sound_impulse_mark_as_outro, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Loads a sound that plays for long, such as music, that will be needed soon.
// In scripts: "sound_looping_predict".
//   The script gives: {a long sound}
H3_REPLACE_INT(822D8248, hs_sound_looping_predict, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t sound = Load32(arguments);
    if (sound != kNone)
    {
        const uint32_t definition = TagData(sound);
        // Its parts: +40 how many, +44 where they are, 144 bytes each, and the sound of a part is at +48
        for (uint32_t part = 0; int32_t(part) < int32_t(Load32(definition + 40)); ++part)
            Call(ctx, base, sound_predict_load, Load32(part * 144 + Load32(definition + 44) + 48));
    }
    return Answer(ctx, base, thread, 0);
})

// Lets a sound that plays for long, such as music, end.
// In scripts: "sound_looping_stop".
//   The script gives: {a long sound}
H3_REPLACE_INT(822D8378, hs_sound_looping_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, sound_looping_stop, Load32(arguments), 0u);
    return Answer(ctx, base, thread, 0);
})

// Ends a sound that plays for long, such as music, at once.
// In scripts: "sound_looping_stop_immediately".
//   The script gives: {a long sound}
H3_REPLACE_INT(822D83E8, hs_sound_looping_stop_immediately, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, sound_looping_stop, Load32(arguments), 2u);
    return Answer(ctx, base, thread, 0);
})

// Sets how loud a long sound such as music is.
// In scripts: "sound_looping_set_scale".
//   The script gives: {a long sound, +4 a fraction}
H3_REPLACE_INT(822D8458, hs_sound_looping_set_scale, {
    constexpr uint32_t kSoundBytes = 28;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t sound = Load32(arguments);
    const double scale = Real(arguments + 4);
    // Is it playing now? Otherwise there is nothing to do
    const uint32_t playing = sound != kNone ? Call(ctx, base, looping_sound_find_newest, sound) : kNone;
    if (playing != kNone)
        StoreFloat(TlsElement(ctx, tls::kLoopingSounds, playing, kSoundBytes) + 8, ClampToUnit(scale));
    return Answer(ctx, base, thread, 0);
})

// Lets a long sound, such as music, play its other version, or not.
// In scripts: "sound_looping_set_alternate".
//   The script gives: {a long sound, +4 yes or no}
H3_REPLACE_INT(822D8520, hs_sound_looping_set_alternate, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t sound = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    if (sound != kNone)
    {
        // Is it playing now? Otherwise there is nothing to do
        const uint32_t playing = Call(ctx, base, looping_sound_find_newest, sound);
        if (playing != kNone)
        {
            // The bit 16 says "the other version"
            if (flag != 0)
            {
                const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, playing, 28);
                Store16(entry + 4, uint32_t(Load16(entry + 4)) | 16);
                return Answer(ctx, base, thread, 0);
            }
            const uint32_t entry2 = TlsElement(ctx, tls::kLoopingSounds, playing, 28);
            Store16(entry2 + 4, uint32_t(Load16(entry2 + 4)) & 0xFFEF);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Sets how loud all sounds of a kind are, over this many ticks.
// In scripts: "sound_class_set_gain".
//   The script gives: {a text, +4 a fraction, +8 a number}
H3_REPLACE_INT(822D85F0, hs_sound_class_set_gain, {
    constexpr uint32_t kSecondsPerScriptTick = 0x8202AED4;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t ticks = Load16(arguments + 8);
    const uint32_t text = Load32(arguments);
    ctx.f1.f64 = Real(arguments + 4);
    // The script gives a strength from 0 to 1; the sound system wants decibels
    const uint32_t decibels = Call(ctx, base, gain_to_decibels);
    // The scripts' 30 ticks per second become seconds
    ctx.f1.f64 = Single(Single(double(int16_t(ticks))) * Real(kSecondsPerScriptTick));
    Call(ctx, base, sound_classes_set_gain, text, decibels, 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Sets how loud all sounds of a kind are, in decibels, over this many ticks.
// In scripts: "sound_class_set_gain_db".
//   The script gives: {a text, +4 a fraction, +8 a number}
H3_REPLACE_INT(822D8688, hs_sound_class_set_gain_db, {
    constexpr uint32_t kSecondsPerScriptTick = 0x8202AED4;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t ticks = Load16(arguments + 8);
    const double decibels = Real(arguments + 4);
    const uint32_t text = Load32(arguments);
    // The scripts' 30 ticks per second become seconds
    ctx.f1.f64 = Single(Single(double(int16_t(ticks))) * Real(kSecondsPerScriptTick));
    Call(ctx, base, sound_classes_set_gain, text, RealAsWord(decibels), 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Sounds of a kind make others quieter, or not.
// In scripts: "sound_class_enable_ducker".
//   The script gives: {a text, +4 yes or no}
H3_REPLACE_INT(822D8728, hs_sound_class_enable_ducker, {
    constexpr uint32_t kKindNames = 0x82745F58, kKinds = 54, kKindBytes = 68, kLeavesOthersLoud = 1;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t text = Load32(arguments), flag = Load8(arguments + 4);
    // The list of all kinds of sounds. The text can be a part of a name, so that it may fit several
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        const uint32_t name = Load32(kKindNames + kind * 4);
        if (Load8(name) == 0 || Call(ctx, base, csstrstr, name, text) == 0)
            continue;
        // A bit at +60 says "doesn't make others quieter", so it is set when the script says no
        const uint32_t bits = TlsSlot(ctx, tls::kSoundClasses) + kind * kKindBytes + 60;
        Store16(bits, flag == 0 ? Load16(bits) | kLeavesOthersLoud : Load16(bits) & ~kLeavesOthersLoud);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets everything sound through an effect, this strongly.
// In scripts: "sound_set_global_effect".
//   The script gives: {a name, +4 a fraction}
H3_REPLACE_INT(822D8800, hs_sound_set_global_effect, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    const double strength = Real(arguments + 4);
    // Which effect has this name?
    const uint32_t effect = Call(ctx, base, sound_effect_find, name);
    if (effect != kNone)
    {
        // An earlier effect ends first
        if (Load8(TlsSlot(ctx, tls::kSoundPlayerEffects) + 20) != 0)
        {
            const uint32_t oldSound = Load32(TlsSlot(ctx, tls::kSoundPlayerEffects) + 24);
            if (oldSound != kNone)
                Call(ctx, base, sound_group_end, oldSound);
        }
        // Notes {+20 (byte) there is one, +24 the sound that does it, +28 how long already, +32 its name, +36 how strong}
        Store8(TlsSlot(ctx, tls::kSoundPlayerEffects) + 20, 1);
        ctx.f1.f64 = strength;
        const uint32_t newSound = Call(ctx, base, sound_global_effect_set, effect);
        StoreFloat(TlsSlot(ctx, tls::kSoundPlayerEffects) + 36, strength);
        Store32(TlsSlot(ctx, tls::kSoundPlayerEffects) + 24, newSound);
        Store32(TlsSlot(ctx, tls::kSoundPlayerEffects) + 32, name);
        StoreFloat(TlsSlot(ctx, tls::kSoundPlayerEffects) + 28, Real(kZero));
    }
    return Answer(ctx, base, thread, 0);
})

// Sets how strongly a sound effect works on everything.
// In scripts: "sound_set_global_effect_scale".
//   The script gives: {a name, +4 a fraction}
H3_REPLACE_INT(822D88D0, hs_sound_set_global_effect_scale, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    if (Load8(TlsSlot(ctx, tls::kSoundPlayerEffects) + 20) != 0 && Load32(TlsSlot(ctx, tls::kSoundPlayerEffects) + 32) == Load32(arguments))
        StoreFloat(TlsSlot(ctx, tls::kSoundPlayerEffects) + 36, Real(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Somebody falls down like a doll.
// In scripts: "biped_ragdoll".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822D8AF0, hs_biped_ragdoll, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        // Only characters with a body can (kind 1 of the objects)
        const uint32_t body = Call(ctx, base, object_try_and_get_and_verify_type, unit, 1u);
        if (body != 0)
        {
            // Bit 128 and the byte at +522 say that the physics moves the body from now on
            Store32(body + 276, Load32(body + 276) | 128);
            Store8(body + 522, 1);
            // .. and a body that rests has to wake up for that
            Call(ctx, base, object_wake, unit);
            Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Sets back how things float on water.
// In scripts: "water_float_reset".
//   The script gives: {an object}
H3_REPLACE_INT(822D8BA0, hs_water_float_reset, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        // +180 counts; it isn't made larger than 1, and what is below stays. What it counts isn't known
        const uint32_t count = SignedShort(data + 180);
        const uint32_t atMostOne = int32_t(count) >= 1 ? 1 : count;
        Store16(data + 180, atMostOne);
    }
    return Answer(ctx, base, thread, 0);
})

// Shows the text of the training, or hides it.
// In scripts: "hud_show_training_text".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D8C48, hs_hud_show_training_text, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kPlayerTraining) + 2132, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Chooses the text of the training.
// In scripts: "hud_set_training_text".
//   The script gives: {a name}
H3_REPLACE_INT(822D8CC0, hs_hud_set_training_text, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store32(TlsSlot(ctx, tls::kPlayerTraining) + 2128, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the hint about the flashlight.
// In scripts: "player_training_activate_flashlight".
H3_REPLACE_INT(822D8DB0, hs_player_training_activate_flashlight, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Looks for the first of the four controllers that has a player
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 4;
    uint32_t user = 0;
    while (user < 4 && Load32(mapping + user * 4) == kNone)
        ++user;
    if (user == 4)
        user = kNone;
    // Sets the bit "show this hint" for each player on this console: 532 bytes each, the bits at +476
    for (; user != kNone; user = Call(ctx, base, user_next_active_get, user))
    {
        const uint32_t training = TlsSlot(ctx, tls::kPlayerTraining) + user * 532;
        Store8(training + 476, Load8(training + 476) | 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Shows the hint about crouching.
// In scripts: "player_training_activate_crouch".
H3_REPLACE_INT(822D8E48, hs_player_training_activate_crouch, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, player_training_activate, 1u);
    return Answer(ctx, base, thread, 0);
})

// Shows the hint about sneaking up on enemies.
// In scripts: "player_training_activate_stealth".
H3_REPLACE_INT(822D8E80, hs_player_training_activate_stealth, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, player_training_activate, 2u);
    return Answer(ctx, base, thread, 0);
})

// Shows the hint about jumping.
// In scripts: "player_training_activate_jump".
H3_REPLACE_INT(822D8EB8, hs_player_training_activate_jump, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, player_training_activate, 4u);
    return Answer(ctx, base, thread, 0);
})

// Shows an arrow at a marked place, for a team.
// In scripts: "hud_breadcrumbs_activate_team_nav_point_flag".
//   The script gives: {a team, +4 a marked place, +8 a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822D8EF0, hs_hud_breadcrumbs_activate_team_nav_point_flag, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    // Not all of its values are there yet
    if (arguments == 0)
        return 0;
    constexpr uint32_t kMostArrows = 8;
    const uint32_t team = SignedShort(arguments), flagPlace = Load16(arguments + 4);
    const double height = Real(arguments + 8);
    if (team != kNone && flagPlace != 0xFFFF)
    {
        // The displays of four players, 0x2880 bytes each: +8012 the places of the arrows, +8028 how high above them, +8060 how many
        for (uint32_t user = 0; user < 4; ++user)
        {
            const uint32_t display = TlsSlot(ctx, tls::kChudUserData) + user * 0x2880, count = Load32(display + 8060);
            if (int32_t(count) >= int32_t(kMostArrows))
                continue;
            Store16(display + 8012 + count * 2, flagPlace);
            StoreFloat(display + 8028 + count * 4, height);
            Store32(display + 8060, count + 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Hides the arrow at a marked place, for a team.
// In scripts: "hud_breadcrumbs_deactivate_team_nav_point_flag".
//   The script gives: {a team, +4 a marked place}
// (name unconfirmed)
H3_REPLACE_INT(822D8FD8, hs_hud_breadcrumbs_deactivate_team_nav_point_flag, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, hud_nav_points_remove_flag, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Shows the picture of the level's camera on the screen, or hides it.
// In scripts: "chud_texture_cam".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9048, hs_chud_texture_cam, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, chud_texture_cam, uint32_t(Load8(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Starts one of Cortana's appearances.
// In scripts: "play_cortana_effect".
//   The script gives: {a name}
H3_REPLACE_INT(822D90B8, hs_play_cortana_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments), scenario = Load32(kScenario);
    if (scenario != 0)
    {
        // The level's list of them: +1940 how many, +1944 where they are, 16 bytes each, the tag at +12
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 1940)); ++i)
        {
            // The first word of the tag is its name
            const uint32_t effectTag = Load32(Load32(scenario + 1944) + i * 16 + 12);
            if (effectTag != kNone && Load32(TagData(effectTag)) == name)
                Call(ctx, base, play_cortana_effect, effectTag);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Shows all displays on the screen, or hides them.
// In scripts: "chud_show".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9180, hs_chud_show, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 324, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the weapon's display, or hides it.
// In scripts: "chud_show_weapon_stats".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D91F8, hs_chud_show_weapon_stats, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 325, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the crosshair, or hides it.
// In scripts: "chud_show_crosshair".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9270, hs_chud_show_crosshair, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 326, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the shield's display, or hides it.
// In scripts: "chud_show_shield".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D92E8, hs_chud_show_shield, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 327, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the grenades' display, or hides it.
// In scripts: "chud_show_grenades".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9360, hs_chud_show_grenades, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 328, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the messages on the screen, or hides them.
// In scripts: "chud_show_messages".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D93D8, hs_chud_show_messages, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 329, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the motion sensor, or hides it.
// In scripts: "chud_show_motion_sensor".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9450, hs_chud_show_motion_sensor, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 330, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the display of the spike grenades, or hides it.
// In scripts: "chud_show_spike_grenades".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D94C8, hs_chud_show_spike_grenades, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 331, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows the display of the fire grenades, or hides it.
// In scripts: "chud_show_fire_grenades".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9540, hs_chud_show_fire_grenades, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kChudGlobalData) + 332, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets the players' displays become more or less visible, to this strength over some seconds.
// In scripts: "chud_cinematic_fade".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822D95B8, hs_chud_cinematic_fade, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double strength = Real(arguments), seconds = Real(arguments + 4);
    // The displays of all four users; the part that fades begins at +568
    constexpr uint32_t kUsers = 4, kDisplayBytes = 10368, kFade = 568;
    const uint32_t displays = TlsSlot(ctx, tls::kChudUserData);
    for (uint32_t user = 0; user < kUsers; user++)
    {
        ctx.f1.f64 = strength;
        ctx.f2.f64 = seconds;
        Call(ctx, base, range_set_from_duration, displays + user * kDisplayBytes + kFade);
    }
    return Answer(ctx, base, thread, 0);
})

// Sets how far the script's shaking moves the view.
// In scripts: "player_effect_set_max_translation".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822D9650, hs_player_effect_set_max_translation, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // How far at most along x, y and z; from +8 on
    const double z = Real(arguments + 8);
    const double y = Real(arguments + 4);
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 8, Real(arguments));
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 12, y);
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 16, z);
    return Answer(ctx, base, thread, 0);
})

// Sets how far the script's shaking turns the view.
// In scripts: "player_effect_set_max_rotation".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822D96E0, hs_player_effect_set_max_rotation, {
    constexpr uint32_t kRadiansPerDegree = 0x82024FD4;  // 0.017453292
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double second = Real(arguments + 4);
    const double third = Real(arguments + 8);
    // The scripts give degrees, the game works with radians. One angle for each direction
    const double radiansPerDegree = Real(kRadiansPerDegree);
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 20, Single(Real(arguments) * radiansPerDegree));
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 24, Single(second * radiansPerDegree));
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 28, Single(third * radiansPerDegree));
    return Answer(ctx, base, thread, 0);
})

// Sets how strongly the script's shaking lets the controller shake.
// In scripts: "player_effect_set_max_rumble".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822D9780, hs_player_effect_set_max_rumble, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double fraction = Real(arguments + 4);
    StoreFloat(TlsSlot(ctx, tls::kRumble) + 544, Real(arguments));
    StoreFloat(TlsSlot(ctx, tls::kRumble) + 548, fraction);
    return Answer(ctx, base, thread, 0);
})

// Begins an effect on the players' screens, such as shaking, this strongly and over some seconds.
// In scripts: "player_effect_start".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822D9800, hs_player_effect_start, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double seconds = Real(arguments + 4);
    StoreFloat(TlsSlot(ctx, tls::kPlayerEffects) + 32, Real(arguments));
    // Seconds into ticks (the clock has the ticks per second at +4), rounded
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    const double ticksPerSecondWide = double(int32_t(ticksPerSecond));
    const double rate = Single(ticksPerSecondWide);
    const double exactTicks = rate * seconds;
    const double roundedTicks = Single(exactTicks + half);
    const uint32_t ticks = uint32_t(ppc::Fctiwz(roundedTicks));
    // {+32 how strong, +36 how many ticks it takes, +38 how many are left, +40 bits: 1 it goes on, 2 it ends}
    Store16(TlsSlot(ctx, tls::kPlayerEffects) + 36, ticks);
    Store16(TlsSlot(ctx, tls::kPlayerEffects) + 38, ticks);
    Store32(TlsSlot(ctx, tls::kPlayerEffects) + 40, (Load32(TlsSlot(ctx, tls::kPlayerEffects) + 40) & 0xFFFFFFFC) | 1);
    return Answer(ctx, base, thread, 0);
})

// Ends the effect on the players' screens over some seconds.
// In scripts: "player_effect_stop".
//   The script gives: {a fraction}
H3_REPLACE_INT(822D98D8, hs_player_effect_stop, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double seconds = Real(arguments);
    // Seconds into ticks, rounded
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    const double ticksPerSecondWide = double(int32_t(ticksPerSecond));
    const double rate = Single(ticksPerSecondWide);
    const double exactTicks = rate * seconds;
    const double roundedTicks = Single(exactTicks + half);
    const uint32_t ticks = uint32_t(ppc::Fctiwz(roundedTicks));
    // The same notes as when it began; bit 2 says that it gets weaker now
    Store16(TlsSlot(ctx, tls::kPlayerEffects) + 36, ticks);
    Store16(TlsSlot(ctx, tls::kPlayerEffects) + 38, ticks);
    Store32(TlsSlot(ctx, tls::kPlayerEffects) + 40, Load32(TlsSlot(ctx, tls::kPlayerEffects) + 40) | 2);
    return Answer(ctx, base, thread, 0);
})

// Turns the blur of fast movement on or off.
// In scripts: "motion_blur".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822D99A0, hs_motion_blur, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Turns the weather on or off.
// In scripts: "render_weather".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822D9A18, hs_render_weather, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kRasterizerGameStates), Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Turns the drifting fog on or off.
// In scripts: "render_patchy_fog".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822D9A90, hs_render_patchy_fog, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 3, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822D9B08, hs_command_1007, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 2, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Looking up and down is the wrong way round for a controller, or not.
// In scripts: "controller_set_look_invert".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9B80, hs_controller_set_look_invert, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kControllers = 4, kSettingsBytes = 2512;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // {.., +4 the player of each controller, or NONE, .., +52 the user of each player, or NONE, ..}
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals), isInverted = Load8(arguments);
    for (uint32_t controller = 0; controller < kControllers; ++controller)
    {
        const uint32_t player = Load32(mapping + 4 + controller * 4);
        if (player == kNone)
            continue;
        // It is done only for the first one who plays: in this user's settings
        if (const uint32_t user = Load32(mapping + 52 + (player & 0xFFFF) * 4); user != kNone)
            Call(ctx, base, user_settings_set_look_inversion, kUserSettingsKept + user * kSettingsBytes, isInverted, 1u);
        break;
    }
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a number}
//   The script gets: a number
// (name unconfirmed)
H3_REPLACE_INT(822D9D18, hs_command_1020, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, kNone);
})

// Shows the console's open requests, for the developers.
// In scripts: "xoverlapped_debug_render".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9D80, hs_xoverlapped_debug_render, {
    constexpr uint32_t kPlace = 0x827E86CA;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(kPlace, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Turns the texts for those who can't hear on or off.
// In scripts: "cc_enable".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D9DF8, hs_cc_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    // Off: takes the text that is there now away too
    if (flag == 0)
    {
        Store32(kCaptionFont, 9);
        Store32(kCaptionPlace, 0);
        Call(ctx, base, memory_fill, kCaptionLines, 0u, 60u);
        Store32(kCaptions, Load32(kCaptions) & ~1u);
        return Answer(ctx, base, thread, 0);
    }
    // Bit 0 says that such texts are shown
    Store32(kCaptions, Load32(kCaptions) | 1);
    return Answer(ctx, base, thread, 0);
})

// Turns the controllers' shaking off, or on again.
// In scripts: "input_suppress_rumble".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DA1D8, hs_input_suppress_rumble, {
    constexpr uint32_t kPlace = 0x827D1DA2;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(kPlace, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known. Plays the film with the names of those who made the game ("credits").
// (name unconfirmed)
H3_REPLACE_INT(822DA330, hs_command_1156, {
    constexpr uint32_t kCredits = 0x8204E01C, kFileName = 0x8204E048;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    Store8(frame.Address(0), 0);
    // The file's name: d:\\bink\\credits_60.bik
    Call(ctx, base, text_print_256, frame.Address(0), kFileName, kCredits, 60u);
    const uint32_t isThere = Call(ctx, base, predict_bink_movie_from_tag, frame.Address(0), kNone, 9246u);
    // Only if the file is there; the player can't skip it
    if (True(isThere))
    {
        Call(ctx, base, film_begin_loading);
        Store32(kMovieIsWanted, 1);
        Call(ctx, base, movie_begin, 9246u);
    }
    Store8(kMovieCantBeSkipped, 1);
    return Answer(ctx, base, thread, 0);
})

// How far is the film that plays? In the scripts' own ticks, of which there are 30 in a second. 0 without a film.
// In scripts: "bink_time".
//   The script gets: a number
H3_REPLACE_INT(822DA3D0, hs_bink_time, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kTicksPerMillisecond = 0x82042914;  // 0.03
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t film = Load32(kMovie);
    if (film == 0)
        return Answer(ctx, base, thread, 0u);
    // {.., +8 how many pictures, +12 which one is shown now, .., +20 and +24 pictures per second as a fraction}. How many milliseconds does the whole
    // film take, and which part of them is left?
    const uint32_t pictures = Load32(film + 8), pictureNow = Load32(film + 12);
    const uint32_t wholeTime = DivideUnsigned(Load32(film + 24) * pictures * 1000, Load32(film + 20));
    const uint32_t timeLeft = DivideUnsigned(wholeTime * (pictures - pictureNow), std::max(pictures, 1u));
    // Turn them into ticks, and round
    const double time = Single(double(int32_t(timeLeft)));
    const int32_t ticks = int32_t(ppc::Fctiwz(Single(time * Real(kTicksPerMillisecond) + Real(kHalf))));
    return Answer(ctx, base, thread, uint32_t(std::max(ticks, 0)));
})

// Lets one of the level's named numbers go from one value to another, over some seconds.
// In scripts: "interpolator_start".
//   The script gives: {a name, +4 a fraction, +8 a fraction}
//   The script gets: a number
H3_REPLACE_INT(822DA540, hs_interpolator_start, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    const uint32_t result = Call(ctx, base, interpolator_begin_change, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// Lets one of the level's named numbers go to a value over some seconds, beginning and ending softly.
// In scripts: "interpolator_start_smooth".
//   The script gives: {a name, +4 a fraction, +8 a fraction}
//   The script gets: a number
H3_REPLACE_INT(822DA5B8, hs_interpolator_start_smooth, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    const uint32_t number = Call(ctx, base, interpolator_begin_change, name);
    // It began like any other; bit 2 at +28 makes the way soft at both ends
    if (number != kNone)
    {
        const uint32_t state = Call(ctx, base, interpolator_find, name, 0u);
        Store8(state + 28, uint32_t(Load8(state + 28)) | 2);
    }
    return Answer(ctx, base, thread, number);
})

// Stops one of the level's named numbers where it is.
// In scripts: "interpolator_stop".
//   The script gives: {a name}
//   The script gets: a number
H3_REPLACE_INT(822DA660, hs_interpolator_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    Store32(frame.Address(0), kNone);
    const uint32_t result = Call(ctx, base, interpolator_find, name, frame.Address(0));
    if (result != 0)
        Store8(result + 28, uint32_t(Load8(result + 28)) & ~1u);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Lets one of the level's named numbers go its way once more.
// In scripts: "interpolator_restart".
//   The script gives: {a name}
//   The script gets: a number
H3_REPLACE_INT(822DA6F0, hs_interpolator_restart, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    Store32(frame.Address(0), kNone);
    const uint32_t state = Call(ctx, base, interpolator_find, name, frame.Address(0));
    // Its state {+4 from, +8 to, +12 last time it was looked at, +16 when it began, +20 when it ends, +28 bits: 1 it goes, 2 softly}
    if (state != 0)
    {
        const uint32_t bits = Load8(state + 28);
        // Only if it stands still: puts begin and end off by the time that has gone by meanwhile
        if ((bits & 1) == 0)
        {
            Call(ctx, base, game_time_get_seconds);
            const double now = ctx.f1.f64;
            const double lastTime = Real(state + 12);
            const double began = Real(state + 16);
            const double ends = Real(state + 20);
            StoreFloat(state + 12, now);
            Store8(state + 28, (bits & 0xFE) | 1);
            const double pause = Single(now - lastTime);
            StoreFloat(state + 16, Single(began + pause));
            StoreFloat(state + 20, Single(ends + pause));
        }
    }
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Is one of the level's named numbers on its way?
// In scripts: "interpolator_is_active".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822DA7B8, hs_interpolator_is_active, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    const uint32_t chosen = result != 0 ? uint32_t(Load8(result + 28)) & 1 : 0;
    return Answer(ctx, base, thread, FlagAsWord(chosen));
})

// Has one of the level's named numbers reached its end?
// In scripts: "interpolator_is_finished".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822DA848, hs_interpolator_is_finished, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // {.., +12 its time now, .., +20 the time of its end, ..}
    const uint32_t number = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    const bool isFinished = number != 0 && !(Real(number + 12) < Real(number + 20));
    return Answer(ctx, base, thread, FlagAsWord(isFinished));
})

// Sets one of the level's named numbers.
// In scripts: "interpolator_set_current_value".
//   The script gives: {a name, +4 a fraction}
//   The script gets: a number
H3_REPLACE_INT(822DA8F0, hs_interpolator_set_current_value, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    const double newNumber = Real(arguments + 4);
    // Looks for the number by its name. Which one it is comes back in the frame, and that is the answer for the script
    Store32(frame.Address(0), kNone);
    const uint32_t state = Call(ctx, base, interpolator_find, name, frame.Address(0));
    // The first word is the number itself; the bit 1 says that it is in use
    if (state != 0)
    {
        const uint32_t oldBits = Load8(state + 28);
        StoreFloat(state, newNumber);
        Store8(state + 28, oldBits | 1);
    }
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Gives one of the level's named numbers as it is now.
// In scripts: "interpolator_get_current_value".
//   The script gives: {a name, +4 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DA988, hs_interpolator_get_current_value, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, interpolator_get_current_value, Load32(arguments), uint32_t(Load8(arguments + 4)));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// Where did one of the level's named numbers begin?
// In scripts: "interpolator_get_start_value".
//   The script gives: {a name, +4 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DAA00, hs_interpolator_get_start_value, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments), wantsShare = Load8(arguments + 4), place = frame.Address(0);
    Store32(place, kNone);
    // {.., +4 where it began, +8 where it will end, ..}
    const uint32_t number = Call(ctx, base, interpolator_find, name, place);
    if (number == 0)
        return AnswerNamedNumber(ctx, base, thread, place, Real(kZero), false);
    return AnswerNamedNumber(ctx, base, thread, place, Real(number + 4), wantsShare != 0);
})

// Where will one of the level's named numbers end?
// In scripts: "interpolator_get_final_value".
//   The script gives: {a name, +4 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DAAB0, hs_interpolator_get_final_value, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments), wantsShare = Load8(arguments + 4), place = frame.Address(0);
    Store32(place, kNone);
    // {.., +4 where it began, +8 where it will end, ..}
    const uint32_t number = Call(ctx, base, interpolator_find, name, place);
    if (number == 0)
        return AnswerNamedNumber(ctx, base, thread, place, Real(kZero), false);
    return AnswerNamedNumber(ctx, base, thread, place, Real(number + 8), wantsShare != 0);
})

// How far on its curve is one of the level's named numbers, 0 to 1?
// In scripts: "interpolator_get_current_phase".
//   The script gives: {a name}
//   The script gets: a fraction
H3_REPLACE_INT(822DAB60, hs_interpolator_get_current_phase, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    double amount = Real(kZero);
    if (result != 0)
        amount = Real(result + 24);
    return Answer(ctx, base, thread, RealAsWord(amount));
})

// How much of its time has one of the level's named numbers used, 0 to 1?
// In scripts: "interpolator_get_current_time_fraction".
//   The script gives: {a name}
//   The script gets: a fraction
H3_REPLACE_INT(822DABE8, hs_interpolator_get_current_time_fraction, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t state = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    const double zero = Real(kZero);
    double share = zero;
    if (state != 0)
    {
        const double ends = Real(state + 20);
        const double began = Real(state + 16);
        // Only if it takes any time at all; before the beginning it is 0
        if (ends > began)
        {
            const double now = Real(state + 12);
            if (!(Single(Single(now - began) / Single(ends - began)) < zero))
            {
                const double beganAgain = Real(state + 16);
                share = Single(Single(now - beganAgain) / Single(ends - beganAgain));
            }
            // With a soft beginning and end the share of the way isn't the share of the time
            if ((uint32_t(Load8(state + 28)) & 2) != 0)
            {
                ctx.f1.f64 = share;
                Call(ctx, base, curve_cosine);
                share = ctx.f1.f64;
            }
        }
    }
    return Answer(ctx, base, thread, RealAsWord(share));
})

// When has one of the level's named numbers begun?
// In scripts: "interpolator_get_start_time".
//   The script gives: {a name}
//   The script gets: a fraction
H3_REPLACE_INT(822DACB8, hs_interpolator_get_start_time, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    double amount = Real(kZero);
    if (result != 0)
        amount = Real(result + 16);
    return Answer(ctx, base, thread, RealAsWord(amount));
})

// When will one of the level's named numbers reach its end?
// In scripts: "interpolator_get_final_time".
//   The script gives: {a name}
//   The script gets: a fraction
H3_REPLACE_INT(822DAD40, hs_interpolator_get_final_time, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, interpolator_find, Load32(arguments), 0u);
    double amount = Real(kZero);
    if (result != 0)
        amount = Real(result + 20);
    return Answer(ctx, base, thread, RealAsWord(amount));
})

// What would one of the level's named numbers be at this time?
// In scripts: "interpolator_evaluate_at".
//   The script gives: {a name, +4 a fraction, +8 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DADC8, hs_interpolator_evaluate_at, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments), wantsShare = Load8(arguments + 8), place = frame.Address(0);
    const double time = Real(arguments + 4);
    Store32(place, kNone);
    const uint32_t number = Call(ctx, base, interpolator_find, name, place);
    if (number == 0)
        return AnswerNamedNumber(ctx, base, thread, place, Real(kZero), false);
    // The original gives the time itself back, not the value at that time
    return AnswerNamedNumber(ctx, base, thread, place, time, wantsShare != 0);
})

// Which value has one of the level's named numbers after this part of its time?
// In scripts: "interpolator_evaluate_at_time_fraction".
//   The script gives: {a name, +4 a fraction, +8 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DAE80, hs_interpolator_evaluate_at_time_fraction, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, interpolator_evaluate_at_time_fraction, Load32(arguments), 0u, uint32_t(Load8(arguments + 8)));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// Which value has one of the level's named numbers at this time?
// In scripts: "interpolator_evaluate_at_time".
//   The script gives: {a name, +4 a fraction, +8 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DAEF8, hs_interpolator_evaluate_at_time, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, interpolator_evaluate_at_time, Load32(arguments), 0u, uint32_t(Load8(arguments + 8)));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// Which value will one of the level's named numbers have in this many seconds?
// In scripts: "interpolator_evaluate_at_time_delta".
//   The script gives: {a name, +4 a fraction, +8 yes or no}
//   The script gets: a fraction
H3_REPLACE_INT(822DAF70, hs_interpolator_evaluate_at_time_delta, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, interpolator_evaluate_at_time_delta, Load32(arguments), 0u, uint32_t(Load8(arguments + 8)));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// Stops all of the level's named numbers.
// In scripts: "interpolator_stop_all".
H3_REPLACE_INT(822DAFE8, hs_interpolator_stop_all, {
    constexpr uint32_t kGoes = 1;
    const uint32_t thread = ctx.r4.u32, interpolators = TlsSlot(ctx, tls::kInterpolators), scenario = Load32(kScenario);
    if (interpolators != 0 && scenario != 0)
    {
        // The level says how many there are (+1664); from +4 on the state of each has 32 bytes, its bits at +28
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 1664)); ++i)
        {
            const uint32_t state = interpolators + 4 + i * 32;
            Store8(state + 28, Load8(state + 28) & ~kGoes);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Lets all of the level's named numbers go their way once more.
// In scripts: "interpolator_restart_all".
H3_REPLACE_INT(822DB050, hs_interpolator_restart_all, {
    constexpr uint32_t kNumberBytes = 32, kIsMoving = 1;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t scenario = Load32(kScenario);
    if (TlsSlot(ctx, tls::kInterpolators) != 0 && scenario != 0)
    {
        Call(ctx, base, game_time_get_seconds);
        const double now = ctx.f1.f64;
        // All of the level's numbers: {.., +16 when it was looked at, +20 when it began, +24 when it ends, .., +32 (byte) bits}
        const uint32_t numbers = TlsSlot(ctx, tls::kInterpolators);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 1664)); ++i)
        {
            const uint32_t number = numbers + i * kNumberBytes, bits = Load8(number + 32);
            if ((bits & kIsMoving) != 0)
                continue;
            // It stands still: puts begin and end off by the time that has gone by meanwhile
            const double pause = Single(now - Real(number + 16));
            StoreFloat(number + 16, now);
            Store8(number + 32, bits | kIsMoving);
            StoreFloat(number + 20, Single(pause + Real(number + 20)));
            StoreFloat(number + 24, Single(pause + Real(number + 24)));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Lets the first of the level's named numbers go to the other end within two seconds: to 1 if it is below a half, otherwise to 0.
// In scripts: "interpolator_flip".
H3_REPLACE_INT(822DB108, hs_interpolator_flip, {
    constexpr uint32_t kTwoSeconds = 0x820242D8;  // 2.0
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kInterpolators) != 0 && Load32(kScenario) != 0)
    {
        const uint32_t name = Load32(TlsSlot(ctx, tls::kInterpolators));
        if (name != 0)
        {
            Call(ctx, base, interpolator_get_current_value, name, 0u);
            const double now = ctx.f1.f64;
            // Which end is farther away?
            if (now < Real(kHalf))
            {
                ctx.f1.f64 = Real(kOne);
                ctx.f2.f64 = Real(kTwoSeconds);
                Call(ctx, base, interpolator_begin_change, name);
                return Answer(ctx, base, thread, 0);
            }
            ctx.f1.f64 = Real(kZero);
            ctx.f2.f64 = Real(kTwoSeconds);
            Call(ctx, base, interpolator_begin_change, name);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Chooses in what kind of room everything sounds.
// In scripts: "set_global_sound_environment".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a fraction, +16 a number, +20 a fraction}
H3_REPLACE_INT(822DB318, hs_set_global_sound_environment, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Six numbers beside each other from +312 on, in the script's order; what each of them means isn't known. The fifth is a whole number
    constexpr uint32_t kEnvironment = 312;
    const uint32_t sound = TlsSlot(ctx, tls::kGameSound);
    for (const uint32_t at : {0u, 4u, 8u, 12u, 20u})
        StoreFloat(sound + kEnvironment + at, Real(arguments + at));
    Store32(sound + kEnvironment + 16, Load32(arguments + 16));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
// (name unconfirmed)
H3_REPLACE_INT(822DB408, hs_command_1252, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kCinematics) + 46, 1);
    return Answer(ctx, base, thread, 0);
})

// Lets the game wait one picture long for what it has to load.
// In scripts: "cache_block_for_one_frame".
H3_REPLACE_INT(822DB4A0, hs_cache_block_for_one_frame, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kObservers) + 3878, 1);
    return Answer(ctx, base, thread, 0);
})

// After loading a save, the sounds of the surroundings stay as they are for a moment.
// In scripts: "sound_suppress_ambience_update_on_revert".
H3_REPLACE_INT(822DB4C0, hs_sound_suppress_ambience_update_on_revert, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kGameSound) + 337, 1);
    return Answer(ctx, base, thread, 0);
})

// Lets the picture's brightness fit what is seen, or not.
// In scripts: "render_autoexposure_enable".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DB4E0, hs_render_autoexposure_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t value = Load32(TlsSlot(ctx, tls::kScriptedExposure));
    if (Load8(arguments) == 0)
    {
        Store32(TlsSlot(ctx, tls::kScriptedExposure), value | 8);
        return Answer(ctx, base, thread, 0);
    }
    Store32(TlsSlot(ctx, tls::kScriptedExposure), value & 0xFFFFFFF7);
    return Answer(ctx, base, thread, 0);
})

// Sets how bright the whole picture is.
// In scripts: "render_exposure_full".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822DB570, hs_render_exposure_full, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Four values that the change uses, and as the last one how many seconds it takes
    ctx.f1.f64 = Real(arguments);
    ctx.f2.f64 = Real(arguments + 4);
    ctx.f3.f64 = Real(arguments + 8);
    ctx.f4.f64 = Real(arguments + 12);
    ctx.f5.f64 = Real(arguments + 16);
    Call(ctx, base, scripted_exposure_start);
    return Answer(ctx, base, thread, 0);
})

// Lets the picture come from this brightness to its usual one, over some seconds.
// In scripts: "render_exposure" and "render_exposure_fade_in".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822DB5F0, hs_render_exposure_fade_in_etc, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double seconds = Real(arguments + 4);
    const double brightness = Real(arguments);
    const double scriptsPart = Real(TlsSlot(ctx, tls::kScriptedExposure) + 12);
    // If the script has no part in the brightness now (0), begins with the new brightness, otherwise with the one that it has
    if (scriptsPart == Real(kZero))
    {
        ctx.f1.f64 = brightness;
        ctx.f2.f64 = brightness;
        ctx.f3.f64 = scriptsPart;
        ctx.f4.f64 = Real(kOne);
        ctx.f5.f64 = seconds;
        Call(ctx, base, scripted_exposure_start);
        return Answer(ctx, base, thread, 0);
    }
    // {brightness from, to, the script's part from, to, how many seconds}
    ctx.f1.f64 = Real(TlsSlot(ctx, tls::kScriptedExposure) + 16);
    ctx.f2.f64 = brightness;
    ctx.f3.f64 = scriptsPart;
    ctx.f4.f64 = Real(kOne);
    ctx.f5.f64 = seconds;
    Call(ctx, base, scripted_exposure_start);
    return Answer(ctx, base, thread, 0);
})

// Lets the picture go back to its usual brightness, over some seconds.
// In scripts: "render_exposure_fade_out".
//   The script gives: {a fraction}
H3_REPLACE_INT(822DB698, hs_render_exposure_fade_out, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double brightness = Real(TlsSlot(ctx, tls::kScriptedExposure) + 16);
    // The brightness stays; the script's part in it goes down to 0
    ctx.f1.f64 = brightness;
    ctx.f2.f64 = brightness;
    ctx.f3.f64 = Real(TlsSlot(ctx, tls::kScriptedExposure) + 12);
    ctx.f4.f64 = Real(kZero);
    ctx.f5.f64 = Real(arguments);
    Call(ctx, base, scripted_exposure_start);
    return Answer(ctx, base, thread, 0);
})

// Lets the picture's brightness fit what is seen at once, instead of slowly.
// In scripts: "render_autoexposure_instant".
//   The script gives: {a number}
H3_REPLACE_INT(822DB728, hs_render_autoexposure_instant, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store32(TlsSlot(ctx, tls::kScriptedExposure) + 44, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Makes the level around darker.
// In scripts: "render_exposure_set_environment_darken".
//   The script gives: {a fraction}
H3_REPLACE_INT(822DB7A0, hs_render_exposure_set_environment_darken, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, scripted_exposure_set);
    return Answer(ctx, base, thread, 0);
})

// Turns the blur of things that aren't in focus on or off.
// In scripts: "render_depth_of_field_enable".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DB810, hs_render_depth_of_field_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kDepthOfField), Load8(arguments));
    Store8(TlsSlot(ctx, tls::kDepthOfField) + 1, 0);
    return Answer(ctx, base, thread, 0);
})

// Lets the blur of things that aren't in focus go from one strength to another, over some seconds.
// In scripts: "render_dof_blur_animate".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822DBA20, hs_render_dof_blur_animate, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double strength = Real(arguments);
    const double length = Real(arguments + 4);
    // {+20 from: how strong it is now (+48), +24 to, +28 first tick, +32 last tick}
    StoreFloat(TlsSlot(ctx, tls::kDepthOfField) + 20, Real(TlsSlot(ctx, tls::kDepthOfField) + 48));
    StoreFloat(TlsSlot(ctx, tls::kDepthOfField) + 24, strength);
    Store32(TlsSlot(ctx, tls::kDepthOfField) + 28, Load32(TlsSlot(ctx, kGameTime) + 12));
    // How long it takes, rounded up to whole ticks
    ctx.f1.f64 = length;
    Call(ctx, base, game_ceil);
    const double wholeTicks = ctx.f1.f64;
    const uint32_t firstTick = Load32(TlsSlot(ctx, tls::kDepthOfField) + 28);
    Store32(TlsSlot(ctx, tls::kDepthOfField) + 32, firstTick + uint32_t(ppc::Fctiwz(Single(wholeTicks))));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
// (name unconfirmed)
H3_REPLACE_INT(822DBAE8, hs_command_1281, {
    const uint32_t thread = ctx.r4.u32;
    Store8(kLightmapShadowsAreOff, 1);
    return Answer(ctx, base, thread, 0);
})

// Gives a list of a team's players.
// In scripts: "mp_players_by_team".
//   The script gives: {a multiplayer team}
//   The script gets: a list of objects
H3_REPLACE_INT(822DBB68, hs_mp_players_by_team, {
    constexpr uint32_t kLastTeam = 7;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // There are the teams 0 to 7. NONE is a very big number here, so it is no team, either
    const uint32_t team = SignedShort(arguments);
    if (team > kLastTeam)
        return Answer(ctx, base, thread, kNone);
    // The answer is a new list; NONE when there is no room for one more
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list != kNone)
    {
        // All players: +40 is the player's body (kNone while dead), +312 the team
        for (uint32_t player = Call(ctx, base, data_next_handle, TlsSlot(ctx, kPlayers), kNone); player != kNone;)
        {
            const uint32_t data = TlsElement(ctx, kPlayers, player, 880), body = Load32(data + 40);
            if (body != kNone && Load32(data + 312) == team)
                Call(ctx, base, object_list_link_new, list, body);
            player = Call(ctx, base, data_next_handle, TlsSlot(ctx, kPlayers), player);
        }
    }
    return Answer(ctx, base, thread, list);
})

// How many players of a team are in the game?
// In scripts: "mp_active_player_count_by_team".
//   The script gives: {a multiplayer team}
//   The script gets: a number
H3_REPLACE_INT(822DBC50, hs_mp_active_player_count_by_team, {
    constexpr uint32_t kLastTeam = 7;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // There are the teams 0 to 7. NONE is a very big number here, so it is no team, either
    const uint32_t team = SignedShort(arguments);
    if (team > kLastTeam)
        return Answer(ctx, base, thread, 0);
    uint32_t count = 0;
    for (uint32_t player = Call(ctx, base, data_next_handle, TlsSlot(ctx, kPlayers), kNone); player != kNone; player = NextPlayer(ctx, base, player))
    {
        // Those count who have a body or who may still come back (+710)
        const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
        if (Load32(data + 312) == team && (Load32(data + 40) != kNone || Short(data + 710) > 0))
            ++count;
    }
    return Answer(ctx, base, thread, count);
})

// Ends a multiplayer game in the same way on all consoles.
// In scripts: "deterministic_end_game".
H3_REPLACE_INT(822DBD58, hs_deterministic_end_game, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t yes = TlsSlot(ctx, kGame) != 0 && Load8(TlsSlot(ctx, kGame) + 63520) != 0 && Load8(TlsSlot(ctx, kGame)) == 0
        && Load8(TlsSlot(ctx, kGame) + 1) != 0 ? 1u : 0u;
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (True(yes) && Load32(TlsSlot(ctx, kGame) + 16) == 2 && !(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
        Call(ctx, base, simulation_queue_add_game_event, game_events::kGameIsWon);
    return Answer(ctx, base, thread, 0);
})

// A team has won the game.
// In scripts: "mp_game_won".
//   The script gives: {a multiplayer team}
H3_REPLACE_INT(822DBE18, hs_mp_game_won, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = Load16(arguments);
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
    {
        const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
        if (True(hasTeams) && int16_t(team) >= 0 && int16_t(team) < 8)
            Call(ctx, base, round_end, Signed16(team), 1u, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets a team's players come back at once.
// In scripts: "mp_respawn_override_timers".
//   The script gives: {a multiplayer team}
H3_REPLACE_INT(822DBEE0, hs_mp_respawn_override_timers, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, mp_respawn_override_timers, uint32_t(Load16(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Makes one of the AI's teams and a multiplayer team friends.
// In scripts: "mp_ai_allegiance".
//   The script gives: {a team, +4 a multiplayer team}
H3_REPLACE_INT(822DBF50, hs_mp_ai_allegiance, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = SignedShort(arguments);
    const uint32_t team2 = Load16(arguments + 4);
    if (int32_t(team) >= 0 && int32_t(team) < 16 && int16_t(team2) >= 0 && int16_t(team2) < 8)
    {
        if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
            Call(ctx, base, ai_make_allegiance, uint32_t(Load16(arguments)), team2);
    }
    return Answer(ctx, base, thread, 0);
})

// Makes two multiplayer teams friends.
// In scripts: "mp_allegiance".
//   The script gives: {a multiplayer team, +4 a multiplayer team}
H3_REPLACE_INT(822DC018, hs_mp_allegiance, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = SignedShort(arguments);
    const uint32_t team2 = Load16(arguments + 4);
    if (int32_t(team) >= 0 && int32_t(team) < 8 && int16_t(team2) >= 0 && int16_t(team2) < 8)
    {
        if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
            Call(ctx, base, ai_make_allegiance, uint32_t(Load16(arguments)), team2);
    }
    return Answer(ctx, base, thread, 0);
})

// Has the round begun?
// In scripts: "mp_round_started".
//   The script gets: yes or no
H3_REPLACE_INT(822DC0E0, hs_mp_round_started, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, engine_round_counts);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Gives a player a medal.
// In scripts: "give_medal".
//   The script gives: {a number}
H3_REPLACE_INT(822DC118, hs_give_medal, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t medal = SignedShort(arguments);
    // Only in a multiplayer game (+16 of the game: 2) of one of the ten kinds, and only the 58 medals that there are
    if (EngineOfMatch(ctx) != 0
        && Load32(TlsSlot(ctx, kGame) + 16) == 2
        && medal <= 57)
    {
        const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 4);
        // It is always the first player on this console who gets it
        if (player != kNone)
        {
            const uint32_t playerId = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 8);
            Store32(frame.Address(0), 0);
            Call(ctx, base, give_medal, medal, uint32_t(uint16_t(player)), player, playerId, frame.Address(0));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Begins the scripts of a multiplayer game anew.
// In scripts: "mp_scripts_reset".
H3_REPLACE_INT(822DC210, hs_mp_scripts_reset, {
    constexpr uint32_t kKeepsRunning = 2;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Not if this game only follows what another console does
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        // Ends all threads of scripts, except those of kind 2
        const uint32_t cursor = frame.Address(0);
        Call(ctx, base, hs_thread_cursor_reset, cursor);
        for (uint32_t script = Call(ctx, base, hs_thread_array_cursor_next, cursor); script != kNone; script = Call(ctx, base,
            hs_thread_array_cursor_next, cursor))
        {
            if (Load8(ThreadData(ctx, script) + 28) != kKeepsRunning)
                Call(ctx, base, script_datum_delete_clearing_references, script);
        }
        Call(ctx, base, hs_runtime_start_scripts);
        Call(ctx, base, hs_scripts_forget_threads);
    }
    return Answer(ctx, base, thread, 0);
})

// Makes the characters of a squad in a multiplayer game.
// In scripts: "mp_ai_place".
//   The script gives: {characters}
H3_REPLACE_INT(822DC2C8, hs_mp_ai_place, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    if (characters != kNone)
        Call(ctx, base, script_place_characters, characters, 1u);
    return Answer(ctx, base, thread, 0);
})

// Makes the characters of a squad in a multiplayer game.
// In scripts: "mp_ai_place".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822DC340, hs_mp_ai_place_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    if (characters != kNone)
        Call(ctx, base, ai_place_squad, characters, uint32_t(Load16(arguments + 4)), 1u);
    return Answer(ctx, base, thread, 0);
})

// Kills characters in a multiplayer game.
// In scripts: "mp_ai_kill".
//   The script gives: {characters}
H3_REPLACE_INT(822DC3C0, hs_mp_ai_kill, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_kill, Load32(arguments), 0u);
    return Answer(ctx, base, thread, 0);
})

// Kills characters in a multiplayer game without a sound.
// In scripts: "mp_ai_kill_silent".
//   The script gives: {characters}
H3_REPLACE_INT(822DC438, hs_mp_ai_kill_silent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_kill, Load32(arguments), 1u);
    return Answer(ctx, base, thread, 0);
})

// Makes a placed object in a multiplayer game.
// In scripts: "mp_object_create".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822DC4B0, hs_mp_object_create, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = Load16(arguments);
    if (placed != 0xFFFF)
        Call(ctx, base, named_object_make, placed, 0u, 1u);
    return Answer(ctx, base, thread, 0);
})

// Makes one more of a placed object in a multiplayer game.
// In scripts: "mp_object_create_clone".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822DC530, hs_mp_object_create_clone, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = Load16(arguments);
    if (placed != 0xFFFF)
        Call(ctx, base, named_object_make, placed, 1u, 1u);
    return Answer(ctx, base, thread, 0);
})

// Makes a placed object in a multiplayer game new.
// In scripts: "mp_object_create_anew".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822DC5B0, hs_mp_object_create_anew, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = Load16(arguments);
    const uint32_t name = SignedShort(arguments);
    if (name != kNone)
    {
        // Is there one from before (each of the level's 2048 names has one object)? If no player holds it, it goes away first
        if (int32_t(name) >= 0 && int32_t(name) < 2048)
        {
            const uint32_t oldObject = Load32((name << 2) + TlsSlot(ctx, tls::kNamedObjects));
            if (oldObject != kNone)
            {
                const uint32_t isHeld = Call(ctx, base, object_involves_player, oldObject);
                if (!True(isHeld))
                    Call(ctx, base, object_delete, oldObject);
            }
        }
        // Makes it as the level says
        Call(ctx, base, named_object_make, placed, 0u, 0u);
    }
    return Answer(ctx, base, thread, 0);
})

// Does this object belong to a team, such as its flag?
// In scripts: "mp_object_belongs_to_team" and "mp_weapon_belongs_to_team".
//   The script gives: {an object, +4 a multiplayer team}
H3_REPLACE_INT(822DC708, hs_mp_object_belongs_to_team_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, mp_object_set_team, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Chooses how something that moves by itself in a multiplayer level does that.
// In scripts: "mover_set_program".
//   The script gives: {an object, +4 a number}
//   The script gets: yes or no
H3_REPLACE_INT(822DC8B8, hs_mover_set_program, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kHaveStates = 1 << 0 | 1 << 1 | 1 << 11 | 1 << 12;  // kinds of objects: characters, vehicles, boxes and giants
    constexpr int32_t kPrograms = 16;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const int32_t program = Short(arguments + 4);
    // {.., +358 where its state is, ..}
    uint32_t isDone = 0;
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & kHaveStates) != 0)
        if (const uint32_t data = Data(ctx, object); program >= 0 && program < kPrograms)
            isDone = Call(ctx, base, unit_state_change, data + SignedShort(data + 358), object, program);
    return Answer(ctx, base, thread, FlagAsWord(isDone));
})

// How many players play together?
// In scripts: "game_coop_player_count".
//   The script gets: a number
H3_REPLACE_INT(822DCC28, hs_game_coop_player_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t chosen = 0;
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
        chosen = Call(ctx, base, players_count_active);
    return Answer(ctx, base, thread, chosen);
})

// Lets a trigger volume take away things that lie around in it, down to this many.
// In scripts: "add_recycling_volume".
//   The script gives: {a trigger volume, +4 a number, +8 a number}
H3_REPLACE_INT(822DCC80, hs_add_recycling_volume, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, add_recycling_volume, SignedShort(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// How many ticks has the game run?
// In scripts: "game_tick_get".
//   The script gets: a number
H3_REPLACE_INT(822DCD00, hs_game_tick_get, {
    const uint32_t thread = ctx.r4.u32;
    return Answer(ctx, base, thread, Load32(TlsSlot(ctx, kGameTime) + 12));
})

// A command of the level scripts whose name isn't known.
//   The script gets: yes or no
// (name unconfirmed)
H3_REPLACE_INT(822DCD18, hs_command_1350, {
    constexpr uint32_t kPlace = 0x828C4430;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load32(kPlace);
    return Answer(ctx, base, thread, FlagAsWord(((value - 1) != 0 ? 1u : 0u)));
})

// Chooses how fast a stored film plays next.
// In scripts: "saved_film_set_pending_playback_game_speed".
//   The script gives: {a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822DCD68, hs_saved_film_set_pending_playback_game_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, film_request_speed);
    return Answer(ctx, base, thread, 0);
})

// Loads the things of one of the level's extra parts.
// In scripts: "designer_zone_activate".
//   The script gives: {an extra part of the level}
H3_REPLACE_INT(822DCDD8, hs_designer_zone_activate, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, designer_zone_activate, SignedShort(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets go of an extra part of the level.
// In scripts: "designer_zone_deactivate".
//   The script gives: {an extra part of the level}
H3_REPLACE_INT(822DCE48, hs_designer_zone_deactivate, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t zone = SignedShort(arguments);
    const uint32_t setNumber = Load32(kZoneSet);
    // The parts that belong to the loaded set of parts anyway can't be let go: 36 bytes for each set, the bits at +16
    const uint32_t partsOfSet = setNumber != kNone ? Load32(Load32(Load32(kScenario) + 88) + setNumber * 36 + 16) : 0;
    const uint32_t bit = ShiftBit(zone);
    // Notes it as "to be removed", and it isn't "to be added" any more
    if ((bit & partsOfSet) == 0 && (bit & Load32(kActiveZonesExtra)) != 0)
    {
        const uint32_t oldRemove = Load32(kMainZonesToRemove);
        Store32(kMainZonesToRemove, bit | oldRemove);
        const uint32_t oldAdd = Load32(kMainZonesToAdd);
        const uint32_t newAdd = oldAdd & ~bit;
        Store32(kMainZonesToAdd, newAdd);
        // If there is anything left to do, the main loop shall do it
        const uint32_t nothingToDo = (bit | oldRemove) != 0 || newAdd != 0 || Load32(kMainCinematicsToRemove) != 0
            || Load32(kMainCinematicsToAdd) != 0
            ? 0u : 1u;
        Store8(kMainWishZones, (nothingToDo == 0 ? 1u : 0u));
    }
    return Answer(ctx, base, thread, 0);
})

// Is a tag's data in memory?
// In scripts: "tag_is_active".
//   The script gives: {a tag}
//   The script gets: yes or no
H3_REPLACE_INT(822DCFE8, hs_tag_is_active, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t isActive = Call(ctx, base, tag_resource_is_loaded, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(isActive));
})

// Turns down what costs much time, by a named list of settings.
// In scripts: "set_performance_throttle".
//   The script gives: {a text, +4 a number, +8 a fraction}
H3_REPLACE_INT(822DD148, hs_set_performance_throttle, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, set_performance_throttle, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// How far is what costs much time turned down?
// In scripts: "get_performance_throttle".
//   The script gives: {a text, +4 a number}
//   The script gets: a fraction
H3_REPLACE_INT(822DD1C0, hs_get_performance_throttle, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, get_performance_throttle, Load32(arguments), Load32(arguments + 4));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// A command of the level scripts whose name isn't known.
//   The script gives: {a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822DD238, hs_command_1405, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, sound_set_filter_level);
    return Answer(ctx, base, thread, 0);
})

// Chooses into how many tiles the picture is cut, for the developers.
// In scripts: "tiling_current".
//   The script gets: a number
H3_REPLACE_INT(822DD440, hs_tiling_current, {
    const uint32_t thread = ctx.r4.u32;
    return Answer(ctx, base, thread, Load32(kPieceLayout));
})

// Begins to load another set of the level's parts, for a change later on.
// In scripts: "prepare_to_switch_to_zone_set".
//   The script gives: {a set of level parts}
H3_REPLACE_INT(822DD630, hs_prepare_to_switch_to_zone_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, main_request_zone_set_change, SignedShort(arguments));
    return Answer(ctx, base, thread, 0);
})

// The players' controls get weaker until they do nothing, over some seconds.
// In scripts: "player_control_fade_out_all_input".
//   The script gives: {a fraction}
H3_REPLACE_INT(822DD780, hs_player_control_fade_out_all_input, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(arguments);
    Call(ctx, base, player_control_set_blend);
    return Answer(ctx, base, thread, 0);
})

// The players' controls come back, over some seconds.
// In scripts: "player_control_fade_in_all_input".
//   The script gives: {a fraction}
H3_REPLACE_INT(822DD7F8, hs_player_control_fade_in_all_input, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(arguments);
    Call(ctx, base, player_control_set_blend);
    return Answer(ctx, base, thread, 0);
})

// Lets a player's view turn to a point and stay near it.
// In scripts: "player_control_lock_gaze".
//   The script gives: {a character or vehicle, +4 a point, +8 a fraction}
H3_REPLACE_INT(822DD870, hs_player_control_lock_gaze, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const double angle = Real(arguments + 8);
    const uint32_t point = Load32(arguments + 4);
    if (unit != kNone)
    {
        // +380 is the player whose body this is, and the players' list says at which console and controller
        const uint32_t player = Load32(Data(ctx, unit) + 380);
        if (player != kNone)
        {
            const uint32_t user = Load32(((uint32_t(uint16_t(player)) + 29) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals));
            if (user != kNone)
            {
                ctx.f1.f64 = angle;
                Call(ctx, base, player_control_lock_gaze, user, point);
            }
            return Answer(ctx, base, thread, 0);
        }
        // Without a player the original takes a word from the stack that nobody has written: a bug of the game itself
        const uint32_t leftover = Load32(frame.Address(0));
        if (leftover != kNone)
        {
            ctx.f1.f64 = angle;
            Call(ctx, base, player_control_lock_gaze, leftover, point);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Makes the players' controls this strong, over some seconds.
// In scripts: "player_control_scale_all_input".
//   The script gives: {a fraction, +4 a fraction}
H3_REPLACE_INT(822DDA28, hs_player_control_scale_all_input, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    ctx.f2.f64 = Real(arguments + 4);
    Call(ctx, base, player_control_set_blend);
    return Answer(ctx, base, thread, 0);
})

// Turns the way of recording films for finding faults on or off, for the developers.
// In scripts: "saved_film_set_repro_mode".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DDC80, hs_saved_film_set_repro_mode, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, saved_film_set_repro_mode, uint32_t(Load8(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Shows the mark over the Arbiter, or hides it.
// In scripts: "chud_show_arbiter_ai_navpoint".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DDCF0, hs_chud_show_arbiter_ai_navpoint, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t isShown = Load8(arguments);
    // The displays of all four players, 0x2880 bytes each
    for (uint32_t user = 0; user < 4; ++user)
        Store8(TlsSlot(ctx, tls::kChudUserData) + user * 0x2880 + 8064, isShown);
    return Answer(ctx, base, thread, 0);
})

// Uses the simplest font for all texts, or the usual ones again.
// In scripts: "font_set_emergency".
H3_REPLACE_INT(822DDE18, hs_font_set_emergency, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, font_set_emergency);
    return Answer(ctx, base, thread, 0);
})

// Does a player read this terminal?
// In scripts: "terminal_is_being_read".
//   The script gets: yes or no
H3_REPLACE_INT(822DDFE0, hs_terminal_is_being_read, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216);
    return Answer(ctx, base, thread, FlagAsWord(value));
})

// Has a player opened this terminal?
// In scripts: "terminal_was_accessed".
//   The script gives: {an object}
//   The script gets: yes or no
H3_REPLACE_INT(822DE028, hs_terminal_was_accessed, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, FlagAsWord(HasTerminalBit(ctx, Load32(arguments), kTerminalsOpened)));
})

// Has a player read all of this terminal?
// In scripts: "terminal_was_completed".
//   The script gives: {an object}
//   The script gets: yes or no
H3_REPLACE_INT(822DE128, hs_terminal_was_completed, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, FlagAsWord(HasTerminalBit(ctx, Load32(arguments), kTerminalsRead)));
})

// What some commands do that have no use in the finished game: nothing. The answer is 0.
// In scripts: "budget_resource_get_animation_graph" and "budget_resource_get_looping_sound".
//   The script gives: {a value}
//   The script gets: a set of animations
H3_REPLACE_INT(822DE760, hs_budget_resource_get_animation_graph_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t value = Load32(arguments);
    const uint32_t yes = value == kNone
        || (ShiftBit(value & 0x1F) & (Load32((((uint32_t(int32_t(uint32_t(uint16_t(value))) >> 5)) + 0xA8A5) << 2) + Load32(kDataLoader)))) == 0
        ? 0u : 1u;
    const uint32_t chosen = True(yes) ? value : kNone;
    return Answer(ctx, base, thread, chosen);
})

// Gives the achievements for the end of the level.
// In scripts: "game_award_level_complete_achievements".
H3_REPLACE_INT(822DE2C8, hs_game_award_level_complete_achievements, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, game_award_level_complete_achievements);
    return Answer(ctx, base, thread, 0);
})

// May players who play together come back now, or not?
// In scripts: "game_safe_to_respawn".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DE300, hs_game_safe_to_respawn, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 120, (uint32_t(Load8(arguments)) == 0 ? 1u : 0u));
    return Answer(ctx, base, thread, 0);
})

// A command of the level scripts whose name isn't known.
// (name unconfirmed)
H3_REPLACE_INT(822DE3B8, hs_command_1453, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, film_scene_forget);
    Call(ctx, base, hud_show_again_for_all);
    return Answer(ctx, base, thread, 0);
})

// Turns the blur of fast movement in cinematics on or off.
// In scripts: "render_cinematic_motion_blur".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DE468, hs_render_cinematic_motion_blur, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 4, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})
