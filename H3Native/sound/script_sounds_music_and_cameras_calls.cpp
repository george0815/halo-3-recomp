// Functions for sounds and music that the scripts of a level start, and for the cameras of the players.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8212AC48, user_find_watching_screen);
H3_GAME_FUNCTION(821A35D0, sound_fade_out);
H3_GAME_FUNCTION(821CEB10, saved_thing_set_name);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821CF8F0, map_variant_initialize_for_scenario);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821FC848, object_play_sound);
H3_GAME_FUNCTION(821FCB08, sound_start_tracked);
H3_GAME_FUNCTION(821FCBD8, sound_source_find_output_user);
H3_GAME_FUNCTION(821FCD08, sound_play_at_side);
H3_GAME_FUNCTION(821FD0C8, sound_play_everywhere);
H3_GAME_FUNCTION(821FD940, scripted_sound_begin);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(821FDF68, sound_impulse_time_2);
H3_GAME_FUNCTION(821FE2A8, sound_looping_make_with_effect);
H3_GAME_FUNCTION(821FE310, looping_sound_start);
H3_GAME_FUNCTION(821FE398, sound_looping_make_music);
H3_GAME_FUNCTION(82200528, looping_sound_find_newest);
H3_GAME_FUNCTION(822005D0, sound_looping_note_as_newest);
H3_GAME_FUNCTION(82200690, sound_looping_stop_entry);
H3_GAME_FUNCTION(82200768, sound_looping_stop);
H3_GAME_FUNCTION(82200850, looping_sound_has_music);
H3_GAME_FUNCTION(82200A28, sound_print_debug_line);
H3_GAME_FUNCTION(82200B48, sound_environment_take_state);
H3_GAME_FUNCTION(82200C20, scripted_sounds_take_state);
H3_GAME_FUNCTION(822012B8, cameras_begin_level);
H3_GAME_FUNCTION(82201440, player_get_team_screen);
H3_GAME_FUNCTION(822014C0, state_widget_create);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82202530, directors_take_state);
H3_GAME_FUNCTION(82202608, director_mark_take_state);
H3_GAME_FUNCTION(82202C80, shared_entries_clear);
H3_GAME_FUNCTION(82205948, observers_take_state);
H3_GAME_FUNCTION(82205A20, observer_second_take_state);
PPC_EXTERN_FUNC(sub_82205DA0);
H3_GAME_FUNCTION(8223DCF8, sound_choose_variant);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(8223E0F0, sound_permutation_reference_valid);
H3_GAME_FUNCTION(82274110, clean_up_lists_make_empty);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(822879A8, sound_effect_find);
H3_GAME_FUNCTION(8228DE08, loudspeaker_initialize_for_new_map);
H3_GAME_FUNCTION(82293278, scripted_camera_take_state);
H3_GAME_FUNCTION(82298158, camera_settings_initialize_for_new_map);
H3_GAME_FUNCTION(8229ACB8, points_share_everything);
H3_GAME_FUNCTION(8229E060, teleporters_initialize);
H3_GAME_FUNCTION(823AC8E8, player_ask_host_for_respawn);
H3_GAME_FUNCTION(823AF800, network_send_player_request);
H3_GAME_FUNCTION(8248B098, widget_start_animation);
H3_GAME_FUNCTION(8248C258, widget_set_alternative_look);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kLoopingSounds = 4;  // the table of sounds that go on until they are stopped, 28 bytes each
}

// Plays a sound at an object, or, when a user holds the object, in the middle of that user's own sound.
//   In:  r3 the object
//        r4 the sound
//        r5 effect: more about how it is to sound
//        f1 loudness: how loud
//   Out: r3 = the place where it plays, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FCCA0, object_play_sound_for_users, {
    const double loudness = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32, effect = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), kNone);
    // 1 when nobody holds it (or this sound can't be heard so): then it comes from its place in the world
    const uint32_t isForUser = Call(ctx, base, sound_source_find_output_user, object, sound, frame.Address(0));
    if (True(isForUser))
    {
        ctx.f1.f64 = loudness;
        return Call(ctx, base, sound_start_at_place, sound, effect);
    }
    ctx.f1.f64 = loudness;
    // Otherwise from the side of that user where the object is
    return Call(ctx, base, sound_play_at_side, Load32(frame.Address(0)), object, sound, 0u, effect);
})

// Plays a sound at a named place on an object. For the user whose object it is, a sound in their own head comes from the middle.
//   In:  r3 the object
//        r4 the sound
//        r5 markerName: the name of the place, 157 = "head"
//        r6 place: where it is, 44 bytes
//        f1 loudness: how loud
//   Out: r3 = the place where it plays, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FCFF8, object_play_sound_from_marker, {
    const double loudness = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32, markerName = ctx.r5.u32, place = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), kNone);
    // 1 when nobody holds it (or this sound can't be heard so): then it comes from its place in the world
    const uint32_t isForUser = Call(ctx, base, sound_source_find_output_user, object, sound, frame.Address(0));
    if (True(isForUser))
    {
        ctx.f1.f64 = loudness;
        return Call(ctx, base, sound_start_at_place, sound, place);
    }
    ctx.f1.f64 = loudness;
    // Otherwise from the side of that user where the object is
    return Call(ctx, base, sound_play_at_side, Load32(frame.Address(0)), object, sound, ((markerName - 157) == 0 ? 1u : 0u), place);
})

// Plays a sound that is heard everywhere equally loud, for example in a menu.
//   In:  r3 request: {the name of a filter for sounds or 0, +4 the sound, +8 how loud, +12 which recording or 0}
//   Out: r3 = the place where it plays, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FD0C8, sound_play_everywhere, {
    const uint32_t request = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Write down how to play it (see sound_begin): {bits, +4 how loud, .., +76 filter, +80 object, .., +92 which recording}
    const uint32_t filterName = Load32(request);
    StoreFloat(frame.Address(4), Real(request + 8));
    Store32(frame.Address(96), 0);
    Store8(frame.Address(2), 0);
    Store16(frame.Address(0), 0);
    Store8(frame.Address(3), 0);
    Store32(frame.Address(8), 0);
    // No object: so it has no place in the world
    Store32(frame.Address(80), kNone);
    const uint32_t filter = Call(ctx, base, sound_effect_find, filterName);
    const uint32_t recording = Load32(request + 12);
    Store32(frame.Address(76), filter);
    const uint32_t sound = Load32(request + 4);
    Store32(frame.Address(88), 0);
    Store32(frame.Address(84), 0);
    Store32(frame.Address(92), recording);
    return Call(ctx, base, sound_begin, sound, frame.Address(0));
})

// Plays a sound for a script, as often as wanted.
//   In:  r3 the sound
//        r4 object: where it plays, or kNone for everywhere
//        r6 times: how often
//        f1 loudness: how loud
//   Out: r3 = the last place where it plays, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FD138, sound_impulse_trigger, {
    const double loudness = ctx.f1.f64;
    const uint32_t sound = ctx.r3.u32, object = ctx.r4.u32, times = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    uint32_t answer = 0;
    if (sound == kNone)
        return sound;
    // Each sound belongs to a class (speech, music, weapons ..), which has settings of its own
    const uint32_t soundClass = Call(ctx, base, sound_class_get, Signed8(Load8(TagData(sound) + 2)));
    const uint32_t classFlags = Load16(soundClass + 10);
    if (times == 0)
        return soundClass;
    // What to play: {the name of a filter or kNone, +4 the sound, +8 how loud, +12 which recording}
    StoreFloat(frame.Address(24), loudness);
    Store32(frame.Address(20), sound);
    Store32(frame.Address(16), kNone);
    for (uint32_t timesLeft = times; timesLeft != 0; timesLeft = timesLeft - 1)
    {
        Store32(frame.Address(28), 0);
        // "Deterministic": the game itself chooses the recording here, so that it is the same one on every console
        if (((classFlags >> 5) & 1) != 0)
        {
            Call(ctx, base, sound_choose_variant, sound, frame.Address(0), 0u);
            const uint32_t isValid = Call(ctx, base, sound_permutation_reference_valid, sound, frame.Address(0));
            if (True(isValid))
                Store32(frame.Address(28), frame.Address(0));
        }
        answer = 0;
        if (object == kNone)
            answer = Call(ctx, base, sound_play_everywhere, frame.Address(16));
        else
        {
            // Name 0 is the middle of the object: {which bone, .., +8 the direction, .., +44 the place}
            Call(ctx, base, object_markers_get, object, 0u, frame.Address(32), 1u, 0u);
            answer = Call(ctx, base, object_play_sound, frame.Address(16), object,
                uint32_t(Load16(frame.Address(32))), frame.Address(76), frame.Address(40));
        }
    }
    return answer;
})

// Notes that a sound of a script is the end of a piece, so that it isn't cut off.
//   In:  r3 the sound
// (name unconfirmed)
H3_REPLACE_INT(821FD398, sound_impulse_mark_as_outro, {
    const uint32_t sound = ctx.r3.u32;
    // 32 entries: {the sound, +4 since when, +8 its handle while it plays, +12 which recording, +14 it is needed}, 16 bytes
    uint32_t entryAt = TlsSlot(ctx, tls::kScriptedSounds);
    uint32_t entry = 0;
    uint32_t entries = TlsSlot(ctx, tls::kScriptedSounds);
    while (true)
    {
        if (Load32(entryAt) != sound)
        {
            const uint32_t next = entry + 1;
            if (int32_t(next) >= 32)
                break;
            entryAt = entryAt + 16;
            entry = next;
            continue;
        }
        // Found. Does its place still belong to it? Then set the mark there
        const uint32_t entryOffset = entry << 4;
        const uint32_t found = entryOffset + entries;
        if (entry != kNone && Load8(found + 14) == 0)
        {
            const uint32_t source = Load32(found + 8);
            if (source != kNone)
            {
                const uint32_t sources = Load32(kPlayedSounds);
                if (int32_t(uint32_t(uint16_t(source))) < int32_t(Load32(sources + 56)))
                {
                    const uint32_t salt = SignedShort(Load32(sources + 36) * uint32_t(uint16_t(source))
                        + Load32(sources + 68));
                    // An entry begins with a mark that changes each time it is used again. Is it still the one of the handle?
                    if (salt != 0 && salt == uint32_t(int32_t(source) >> 16))
                    {
                        const uint32_t sourceList = Load32(sources + 68);
                        const uint32_t sourceOffset = uint32_t(uint16_t(source)) * 192;
                        const uint32_t sourceAt = sourceOffset + sourceList;
                        if (Load8(sourceAt + 2) == 0)
                        {
                            // Bit 10: the end of a piece
                            Store16(sourceAt + 4, uint32_t(Load16(sourceAt + 4)) | 1024);
                            return ctx.r3.u32;
                        }
                    }
                }
            }
        }
        return ctx.r3.u32;
    }
    return ctx.r3.u32;
})

// Plays a sound for a script at a place, and notes it in the list of 32 sounds.
//   In:  r3 the sound
//        r4 place: where: 44 bytes
//        r9 secondsOut: gets how many seconds it is long, or 0
//   Out: r3 = the place where it plays, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FD770, sound_impulse_start_at_place, {
    constexpr uint32_t kPlaceFunctions = 0x82035FEC, kLineText = 0x8203DBE4;
    const uint32_t sound = ctx.r3.u32, place = ctx.r4.u32, secondsOut = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    if (secondsOut != 0)
        StoreFloat(secondsOut, Real(kZero));
    if (sound == kNone)
        return sound;
    // Get an entry in the list
    const uint32_t entry = Call(ctx, base, scripted_sound_begin, sound);
    if (entry == kNone)
        return entry;
    // Tell the script how long the chosen recording is
    if (secondsOut != 0)
    {
        const uint32_t entryOffset = entry << 4;
        const uint32_t entryAt = TlsSlot(ctx, tls::kScriptedSounds) + entryOffset;
        Call(ctx, base, sound_permutation_get_duration, sound, entryAt + 12);
        const double seconds = ctx.f1.f64;
        StoreFloat(secondsOut, seconds);
    }
    // How a sound is played: its tag names one of these settings (68 bytes: .., +52 what the tag decides itself)
    const uint32_t settingsList = Load32(Load32(kSoundTags) + 16);
    const uint32_t settingsNumber = SignedShort(TagData(sound) + 12);
    uint32_t isEverywhere = 1;
    const uint32_t settingsOffset = settingsNumber * 68;
    const uint32_t settings = settingsOffset + settingsList;
    const uint32_t overridesAt = settings + 52;
    if ((Load32(settings + 52) & 7) == 0 || overridesAt == 0 || (Load32(settings + 52) & 1) == 0)
        isEverywhere = 0;
    const double one = Real(kOne);
    // A line for the game's makers. In this version nobody sees it
    Call(ctx, base, sound_print_debug_line, kLineText, sound);
    // "Override azimuth": the tag gives a fixed direction, seen from the listener. Then the place doesn't matter
    if (True(isEverywhere))
    {
        Store8(frame.Address(113), 1);
        const uint32_t noFilter = Call(ctx, base, sound_effect_find, 0u);
        ctx.f1.f64 = one;
        const uint32_t offsetInList = entry << 4;
        const uint32_t entryForPiece = TlsSlot(ctx, tls::kScriptedSounds) + offsetInList;
        const uint32_t source = Call(ctx, base, sound_start_tracked, kNone, sound, 2u, frame.Address(112), kPlaceFunctions, 0u, noFilter,
            entryForPiece + 12);
        Store32(TlsSlot(ctx, tls::kScriptedSounds) + offsetInList + 8, source);
        return source;
    }
    // Otherwise write down how to play it (see sound_begin), with the place in the world at +12
    Store32(frame.Address(96), 0);
    Store8(frame.Address(2), 0);
    Store16(frame.Address(0), 1024);
    Call(ctx, base, memory_copy, frame.Address(12), place, 44u);
    StoreFloat(frame.Address(4), one);
    Store32(frame.Address(8), 0);
    // 17: it comes from a place
    Store8(frame.Address(3), 17);
    Store32(frame.Address(80), kNone);
    const uint32_t noFilterToo = Call(ctx, base, sound_effect_find, 0u);
    Store32(frame.Address(76), noFilterToo);
    Store32(frame.Address(88), 0);
    Store32(frame.Address(84), kPlaceFunctions);
    const uint32_t offsetInListToo = entry << 4;
    const uint32_t entryForPieceToo = TlsSlot(ctx, tls::kScriptedSounds) + offsetInListToo;
    Store32(frame.Address(92), entryForPieceToo + 12);
    const uint32_t sourceAtPlace = Call(ctx, base, sound_begin, sound, frame.Address(0));
    Store32(TlsSlot(ctx, tls::kScriptedSounds) + offsetInListToo + 8, sourceAtPlace);
    return sourceAtPlace;
})

// Tells how many ticks a sound of a script still plays.
//   In:  r3 the sound
//   Out: r3 = the number of ticks, 0 if it doesn't play
// (name unconfirmed)
H3_REPLACE_INT(821FDD60, sound_impulse_time, {
    constexpr uint32_t kFramesPerSecond = 0x8202AF7C, kFramesPerThousandth = 0x82042914;
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (sound == kNone)
        return 0;
    // The tag has the length in thousandths of a second. Make 30 frames a second of it, rounded
    const double perSecond = Real(kFramesPerThousandth);
    const uint32_t soundTag = TagData(sound);
    const uint32_t length = Load32(soundTag + 20);
    const double half = Real(kHalf);
    const uint32_t framesLeft = Call(ctx, base, sound_impulse_time_2, sound,
        ToWhole(Single(ToReal(length) * perSecond + half)));
    const double perFrame = Real(kFramesPerSecond);
    const double tickLength = Real(TlsSlot(ctx, kGameTime) + 8);
    // The answer comes in steps of the game, scripts count in frames
    return ToWhole(Single((Single(ToReal(framesLeft) * tickLength)) * perFrame + half));
})

// Tells how much longer a sound of a script plays, if it is a certain time long.
//   In:  r3 the sound
//        r4 length: how long it is
//   Out: r3 = the number of ticks, 0 if it doesn't play
// (name unconfirmed)
H3_REPLACE_INT(821FDF68, sound_impulse_time_2, {
    constexpr uint32_t kSecondsPerFrame = 0x8202AED4;  // 0.033333335
    const uint32_t sound = ctx.r3.u32, length = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (sound == kNone)
        return 0;
    uint32_t entryAt = TlsSlot(ctx, tls::kScriptedSounds);
    uint32_t entry = 0;
    uint32_t answer = 0;
    uint32_t wanted = sound;
    uint32_t entries = TlsSlot(ctx, tls::kScriptedSounds);
    uint32_t threadData = Load32(ctx.r13.u32);
    // Look for the sound in the list of 32
    while (true)
    {
        if (Load32(entryAt) != wanted)
        {
            const uint32_t next = entry + 1;
            if (int32_t(next) >= 32)
                break;
            entryAt = entryAt + 16;
            entry = next;
            continue;
        }
        // {the sound, +4 since when, +8 its handle while it plays, ..}, 16 bytes each
        if (entry != kNone)
        {
            // When did it begin, and how long is it in ticks?
            const uint32_t time = Load32(threadData + 188);
            const uint32_t begin = Load32((entry << 4) + entries + 4);
            const uint32_t ticksPerSecond = SignedShort(time + 4);
            const uint32_t now = Load32(time + 12);
            const double toSeconds = Real(kSecondsPerFrame);
            const double half = Real(kHalf);
            const double lengthNumber = ToReal(length);
            const double seconds = Single(lengthNumber * toSeconds);
            const double rate = ToReal(ticksPerSecond);
            const double ticksExact = seconds * rate;
            const double ticksRounded = Single(ticksExact + half);
            const uint32_t ticks = ToWhole(ticksRounded);
            const uint32_t end = ticks + begin;
            // What is left of it?
            const uint32_t left = end - now;
            if (int32_t(left) <= 0)
                return 0;
            answer = left;
        }
        return answer;
    }
    return answer;
})

// Stops a sound that a script has started.
//   In:  r3 the sound
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FE038, sound_impulse_stop, {
    constexpr uint32_t kLineText = 0x8203DBFC;
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if (sound == kNone)
        return sound;
    // A line for the game's makers. In this version nobody sees it
    const uint32_t done = Call(ctx, base, sound_print_debug_line, kLineText, sound);
    // Look for it in the list of 32: {the sound, +4 since when, +8 its handle while it plays, ..}, 16 bytes each
    uint32_t entryAt = TlsSlot(ctx, tls::kScriptedSounds);
    for (uint32_t entry = 0; entry < 32; ++entry)
    {
        if (Load32(entryAt) == sound)
        {
            const uint32_t entryOffset = entry << 4;
            const uint32_t found = entryOffset + TlsSlot(ctx, tls::kScriptedSounds);
            // It gets quiet over a third of a second. The entry is free again
            const uint32_t stopped = Call(ctx, base, sound_fade_out, Load32(found + 8));
            Store32(found + 8, kNone);
            Store32(found + 4, kNone);
            Store32(found, kNone);
            return stopped;
        }
        entryAt = entryAt + 16;
    }
    return done;
})

// Starts a sound that goes on until it is stopped, for example music. Other music stops if the new one wants that.
//   In:  r3 the sound
//        r4 object: where it plays, or kNone
//        r6 effect: a change of the sound
//        f1 loudness: how loud
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FE0F0, sound_looping_start, {
    constexpr uint32_t kLineText = 0x8203DC10;
    const double loudness = ctx.f1.f64;
    const uint32_t sound = ctx.r3.u32, object = ctx.r4.u32, effect = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t answer = sound;
    if (sound != kNone)
    {
        const uint32_t soundTag = TagData(sound);
        Call(ctx, base, sound_print_debug_line, kLineText, sound);
        // If the same sound plays already, that one comes to its end
        Call(ctx, base, sound_looping_stop, sound, 0u);
        // "Stops music" in its tag: all other music comes to its end
        if ((Load32(soundTag) & 4) != 0)
        {
            const uint32_t first = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kLoopingSounds), kNone);
            if (first != kNone)
            {
                uint32_t other = first;
                do
                {
                    const uint32_t otherEntry = TlsElement(ctx, tls::kLoopingSounds, other, 28);
                    const uint32_t kind = Load8(otherEntry + 3);
                    // Only sounds that belong to no object (0), or that end after a time (4)
                    if (Signed8(kind) == 0 || Signed8(kind) == 4)
                    {
                        const uint32_t hasMusic = Call(ctx, base, looping_sound_has_music, Load32(otherEntry + 12));
                        if (True(hasMusic))
                            Call(ctx, base, sound_looping_stop_entry, otherEntry);
                    }
                    const uint32_t next = Call(ctx, base, data_next_index, TlsSlot(ctx, tls::kLoopingSounds), uint32_t(uint16_t(other + 1)));
                    other = next != kNone ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, tls::kLoopingSounds) + 36) * next + Load32(TlsSlot(ctx,
                        kLoopingSounds) + 68))), 16) | next : kNone;
                } while (other != kNone);
            }
        }
        const uint32_t isMusic = Call(ctx, base, looping_sound_has_music, sound);
        uint32_t started = 0;
        // Music has no place; other sounds have one
        if (True(isMusic))
        {
            ctx.f1.f64 = loudness;
            started = Call(ctx, base, sound_looping_make_music, sound);
        }
        else
        {
            ctx.f1.f64 = loudness;
            started = Call(ctx, base, sound_looping_make_with_effect, sound, object, 0u, effect);
        }
        answer = started;
        if (started != kNone)
        {
            const uint32_t done = Call(ctx, base, sound_looping_note_as_newest, sound, started);
            if (!True(isMusic))
                return done;
            // Music that began in a cinematic gets a mark (bit 7), so that it can be told apart later
            const uint32_t isInScene = TlsSlot(ctx, tls::kCinematics) != 0 ? uint32_t(Load8(TlsSlot(ctx, tls::kCinematics) + 5)) : 0;
            if (True(isInScene))
            {
                const uint32_t startedEntry = TlsElement(ctx, tls::kLoopingSounds, started, 28);
                Store16(startedEntry + 4, uint32_t(Load16(startedEntry + 4)) | 128);
            }
            return done;
        }
    }
    return answer;
})

// Makes an entry for a sound that goes on, with a filter.
//   In:  r3 the sound
//        r4 object: where it plays, or kNone
//        r6 filterName: the name of a filter for sounds, or 0
//   Out: r3 = the entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FE2A8, sound_looping_make_with_effect, {
    const uint32_t sound = ctx.r3.u32, object = ctx.r4.u32, filterName = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // The sound begins to play in the next tick, when the entries are looked at
    const uint32_t entry = Call(ctx, base, looping_sound_start, sound, object);
    if (entry != kNone)
    {
        const uint32_t filter = Call(ctx, base, sound_effect_find, filterName);
        Store32(TlsElement(ctx, tls::kLoopingSounds, entry, 28) + 16, filter);
    }
    return entry;
})

// Makes an entry for music that is heard everywhere.
//   In:  r3 sound: the music
//        f1 loudness: how loud
//   Out: r3 = the entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821FE398, sound_looping_make_music, {
    const double loudness = ctx.f1.f64;
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t index = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLoopingSounds));
    if (index == kNone)
        return index;
    const uint32_t soundTag = TagData(sound);
    const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, index, 28);
    // {.., +2 state (3: it doesn't play yet), +3 to whom it belongs (4: to nobody, it can end by itself), +4 bits, +8 how loud, ..}
    Store8(entry + 3, 4);
    Store8(entry + 2, 3);
    Store16(entry + 4, 0);
    Store16(entry + 4, 512);
    StoreFloat(entry + 8, loudness);
    Store32(entry + 12, sound);
    Store32(entry + 16, kNone);
    Store16(entry + 6, kNone);
    // Bit 0: it is on, without asking a function of an object
    Store16(entry + 4, uint32_t(Load16(entry + 4)) | 1);
    // The number of this entry: the upper half tells old ones from new ones, the lower half counts from 0 to 1020
    const uint32_t saltNow = Load16(kLoopingSoundSalt);
    const uint32_t salt = saltNow == 0xFFFF ? 0xFFFF8000 : saltNow;
    const uint32_t order = SignedShort(kLoopingSoundOrder);
    Store16(kLoopingSoundSalt, Signed16(salt) + 1);
    Store16(kLoopingSoundOrder, int16_t(order + 1) % 1021);
    Store32(entry + 24, (Signed16(salt) << 16) | order);
    const double seconds = Real(soundTag + 4);
    // It ends by itself after some seconds
    if (seconds > Real(kZero))
    {
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
        const double half = Real(kHalf);
        Store32(entry + 20, (ToWhole(Single(ToReal(ticksPerSecond) * seconds + half))) + now);
        return index;
    }
    Store32(entry + 20, kNone);
    return index;
})

// Tells whether two descriptions of a sound's place are the same, byte by byte.
//   In:  r3 placeA: the one, 40 bytes
//        r4 placeB: the other
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82200190, sound_places_are_same, {
    const uint32_t placeA = ctx.r3.u32, placeB = ctx.r4.u32;
    const uint32_t difference = CompareBytes(placeA, placeB, 40);
    return (difference == 0 ? 1u : 0u);
})

// Notes which entry is the present one for a sound that goes on; the one before loses the mark.
//   In:  r3 the sound
//        r4 index: the new entry
//   Out: r3 = the old entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822005D0, sound_looping_note_as_newest, {
    const uint32_t sound = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The one before isn't the newest any more: bit 5 goes
    const uint32_t old = Call(ctx, base, looping_sound_find_newest, sound);
    if (old != kNone)
    {
        const uint32_t oldEntry = TlsElement(ctx, tls::kLoopingSounds, old, 28);
        if (Load32(oldEntry + 12) == sound)
            Store16(oldEntry + 4, uint32_t(Load16(oldEntry + 4)) & 0xFFDF);
    }
    if (index == kNone)
        return old;
    // Set bit 5 (the newest) and bit 6 for the new one, if the entry is really of this sound
    const uint32_t newEntry = TlsElement(ctx, tls::kLoopingSounds, index, 28);
    if (Load32(newEntry + 12) != sound)
        return old;
    const uint32_t flags = Load16(newEntry + 4);
    Store16(newEntry + 4, flags | 32);
    Store16(newEntry + 4, uint32_t(uint16_t(flags | 32)) | 64);
    return old;
})

// Lets a sound that goes on come to its end.
//   In:  r3 entryAt: its entry
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82200690, sound_looping_stop_entry, {
    constexpr uint32_t kLineText = 0x8203DC24;
    const uint32_t entryAt = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t sound = Load32(entryAt + 12);
    if (sound == kNone)
        return sound;
    // Bit 1 for the newest one: it isn't wanted any more
    const uint32_t index = Call(ctx, base, looping_sound_find_newest, sound);
    const uint32_t done = Call(ctx, base, sound_print_debug_line, kLineText, Load32(entryAt + 12));
    uint32_t answer = done;
    if (index != kNone)
    {
        const uint32_t present = TlsElement(ctx, tls::kLoopingSounds, index, 28);
        Store16(present + 4, uint32_t(Load16(present + 4)) | 2);
        // And none is the newest now
        const uint32_t soundToo = Load32(entryAt + 12);
        const uint32_t indexToo = Call(ctx, base, looping_sound_find_newest, soundToo);
        if (indexToo != kNone)
        {
            const uint32_t presentToo = TlsElement(ctx, tls::kLoopingSounds, indexToo, 28);
            if (Load32(presentToo + 12) == soundToo)
                Store16(presentToo + 4, uint32_t(Load16(presentToo + 4)) & 0xFFDF);
        }
        answer = indexToo;
    }
    // This one gets bit 2: it fades out as the settings of the game say
    const uint32_t flags = Load16(entryAt + 4);
    Store16(entryAt + 4, flags & 0xFFDF);
    Store16(entryAt + 4, (flags & 0xFFDF) | 4);
    return answer;
})

// Stops a sound that goes on.
//   In:  r3 the sound
//        r4 how: 2 to stop at once
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82200768, sound_looping_stop, {
    constexpr uint32_t kLineText = 0x8203DC24;
    const uint32_t sound = ctx.r3.u32, how = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (sound == kNone)
        return sound;
    // The newest one of this sound counts
    const uint32_t index = Call(ctx, base, looping_sound_find_newest, sound);
    const uint32_t done = Call(ctx, base, sound_print_debug_line, kLineText, sound);
    if (index == kNone)
        return done;
    const uint32_t present = TlsElement(ctx, tls::kLoopingSounds, index, 28);
    // It isn't the newest any more (bit 5), and isn't wanted any more (bit 1)
    Store16(present + 4, uint32_t(Load16(present + 4)) & 0xFFDF);
    const uint32_t presentToo = TlsElement(ctx, tls::kLoopingSounds, index, 28);
    Store16(presentToo + 4, uint32_t(Load16(presentToo + 4)) | 2);
    const uint32_t indexToo = Call(ctx, base, looping_sound_find_newest, sound);
    if (indexToo != kNone)
    {
        const uint32_t stillPresent = TlsElement(ctx, tls::kLoopingSounds, indexToo, 28);
        if (Load32(stillPresent + 12) == sound)
            Store16(stillPresent + 4, uint32_t(Load16(stillPresent + 4)) & 0xFFDF);
    }
    // Bit 3: it fades out in a hundredth of a second, so at once
    if (how != 2)
        return indexToo;
    Store16(present + 4, uint32_t(Load16(present + 4)) | 8);
    return indexToo;
})

// Takes a piece of the game state for the table of sounds that go on.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82200A88, looping_sounds_take_state, {
    constexpr uint32_t kTableConnectSlot4 = 0x821FBEB0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kLoopingSounds, kTableConnectSlot4);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82200B28, looping_sounds_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kLoopingSounds + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for what the surroundings do to the sound.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82200B48, sound_environment_take_state, {
    constexpr uint32_t kGameStateSetGameSoundGlobals = 0x821FBEC8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kGameSound, kGameStateSetGameSoundGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82200BE8, sound_environment_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, sound_environment_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82200C00, sound_environment_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kGameSound + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for the sounds that scripts have started.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82200C20, scripted_sounds_take_state, {
    constexpr uint32_t kGameStateSetGameSoundScriptedImpulses = 0x821FBED8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kScriptedSounds, kGameStateSetGameSoundScriptedImpulses);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82200CC0, scripted_sounds_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, scripted_sounds_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82200CD8, scripted_sounds_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kScriptedSounds + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes three pieces of the game state for the cameras of the players.
//   Out: r3 = where the third one is
H3_REPLACE_INT(82200D88, director_initialize, {
    constexpr uint32_t kDirectorsName = 0x8203DC50, kScriptingName = 0x8203DC64, kScriptedCameraName = 0x82040DB8, kDirectorsPart = 0x82761430,
        kScriptingPart = 0x8276143C, kScriptedCameraPart = 0x82793984;
    GuestFrame frame(ctx, base, 16);
    // The four directors: one for each user, 352 bytes, and 64 bytes for all
    const uint32_t directors = Call(ctx, base, directors_take_state, kDirectorsPart, kDirectorsName, 0u, 1472u);
    Store32(Load32(ctx.r13.u32) + tls::kDirectors, directors);
    // One byte: 1 while a script directs the cameras. Then the camera of the scripts
    const uint32_t mark = Call(ctx, base, director_mark_take_state, kScriptingPart, kScriptingName, 0u, 1u);
    Store32(Load32(ctx.r13.u32) + tls::kDirectorScripting, mark);
    Store8(mark, 0);
    const uint32_t third = Call(ctx, base, scripted_camera_take_state, kScriptedCameraPart, kScriptedCameraName, 0u, 184u);
    Store32(Load32(ctx.r13.u32) + tls::kScriptedCamera, third);
    return third;
})

// Sets the cameras of all four users to the beginning.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822011F0, director_initialize_for_new_map, {
    constexpr uint32_t kGameDirector = 0x82001440, kIsFirstLevel = 0x827C6004;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Only once: the settings of the cameras
    if (Load8(kIsFirstLevel) != 0)
    {
        Call(ctx, base, camera_settings_initialize_for_new_map);
        Store8(kIsFirstLevel, 0);
    }
    const double zero = Real(kZero);
    // No script directs the cameras
    Store8(TlsSlot(ctx, tls::kDirectorScripting), 0);
    uint32_t user = 0;
    uint32_t entryAt = 0;
    uint32_t directorAt = 0;
    do
    {
        // 352 bytes for each user, and behind them 12 bytes for each
        const uint32_t director = directorAt + TlsSlot(ctx, tls::kDirectors);
        if (director != 0)
        {
            Call(ctx, base, state_widget_create, director, user);
            // The functions of the director that is used in the game. Its first camera is the one that looks through the eyes (3)
            Store32(director, kGameDirector);
            ctx.f1.f64 = zero;
            Call(ctx, base, director_set_camera, director, 3u, 0u, 0u);
        }
        Store32(entryAt + TlsSlot(ctx, tls::kDirectors) + 1408, 0);
        user = user + 1;
        entryAt = entryAt + 12;
        directorAt = directorAt + 352;
    } while (int32_t(directorAt) < 1408);
    return Call(ctx, base, cameras_begin_level);
})

// Takes a player away from a camera that watches them.
//   In:  r3 director: the camera's state
//        r4 the player
//   Out: r3 = what the camera's function leaves
// (name unconfirmed)
H3_REPLACE_INT(82201558, director_forget_player, {
    const uint32_t director = ctx.r3.u32, player = ctx.r4.u32;
    if (Load32(director + 324) == player)
        Store32(director + 324, kNone);
    return CallMethod(ctx, base, director + 4, 44);
})

// Gives the figure that a user's camera watches: the one chosen in a film, otherwise the figure of the user's own player.
//   In:  r3 user: which user, or kNone
//   Out: r3 = the figure, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82201618, user_get_unit_to_watch, {
    const uint32_t user = ctx.r3.u32;
    const uint32_t answer = user != kNone ? Load32(((user + 50) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals)) : kNone;
    // +200 on: whom each user watches, +184 on: the player of each user
    if (answer != kNone)
        return answer;
    if (user == kNone)
        return answer;
    const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((user + 46) << 2));
    if (player == kNone)
        return answer;
    return Load32(TlsElement(ctx, kPlayers, player, 880) + 44);
})

// A dead player wants to come back next to the player whom they watch: asks for it (only in multiplayer games with other consoles).
//   In:  r3 player: the dead player
//        r4 watched: the player to come back at, or kNone
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82201B88, player_request_respawn_at, {
    const uint32_t player = ctx.r3.u32, watched = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return player;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // Who decides in this game? 4: another console, 5: this one, for all others too
    const uint32_t simulation = Load8(TlsSlot(ctx, kGame) + 20);
    if (!((Signed8(simulation) - 4) <= 1))
        return isPlayback;
    if (Signed8(simulation) == 4)
        return Call(ctx, base, player_ask_host_for_respawn, player, watched);
    // This console decides: put the wish where those of all players go
    Store8(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    const uint32_t index = watched == kNone ? kNone : uint32_t(uint16_t(watched));
    Store32(frame.Address(4), index);
    return Call(ctx, base, network_send_player_request, 1u, player, frame.Address(0));
})

// Lets the screen appear on which a user chooses whom the camera watches. Not in films.
//   In:  r3 director: what decides where the user looks from {.., +320 which controller}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82202280, director_show_watching_screen, {
    const uint32_t director = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t user = Call(ctx, base, signed_in_user_find, Load32(director + 320));
    if (user == kNone)
        return user;
    const uint32_t screen = Call(ctx, base, user_find_watching_screen, Load32(kControllerUsers + (user << 2)));
    // It isn't open
    if (screen == 0)
        return 0;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // Animation 30: it appears
    Call(ctx, base, widget_set_alternative_look, screen, 1u);
    return Call(ctx, base, widget_start_animation, screen, 30u, kNone, 1u);
})

// Looks for the player that a camera shall watch next: goes through all players who have a figure, forward or back.
//   In:  r3 the user's own player
//        r4 whom the camera watches now, or -1
//        r5 a player who is always allowed, or -1
//        r6 1 the next one, -1 the one before, 0 the same
//        r7 1 for only players of the same team
//        r8 1 for only players who are alive
//        r9 1 to begin again at the other end
//        r10 where to put the player's figure, or 0
//   Out: r3 = the player, or -1
// (name unconfirmed)
H3_REPLACE_INT(82202308, director_find_next_player, {
    constexpr uint32_t kFigure = 40, kDeadFigure = 44, kIsHidden = 1 << 4;
    const uint32_t self = ctx.r3.u32, present = ctx.r4.u32, allowed = ctx.r5.u32, figureAt = ctx.r10.u32;
    const int32_t step = ctx.r6.s32;
    const bool onlyTeam = True(ctx.r7.u32), onlyAlive = True(ctx.r8.u32), isRound = True(ctx.r9.u32);
    GuestFrame frame(ctx, base, 272);
    // The team of the one who is watched now counts, otherwise the user's own
    const uint32_t teamPlayer = present != kNone ? present : self;
    const uint32_t team = onlyTeam && teamPlayer != kNone ? Call(ctx, base, player_get_team_screen, teamPlayer) : kNone;
    const auto MayBeWatched = [&](uint32_t player, uint32_t entry, uint32_t figure) {
        if (figure == kNone)
            return false;
        // A character who is hidden can't be seen
        if (Load8(ObjectEntry(ctx, figure) + 3) == 0 && (Load16(Data(ctx, figure) + 1096) & kIsHidden) != 0)
            return false;
        if (player == allowed)
            return true;
        if (player == self || (onlyAlive && Load32(entry + kFigure) == kNone))
            return false;
        return !onlyTeam || Call(ctx, base, player_get_team_screen, player) == team;
    };

    // Make two lists of all players that may be watched and of their figures. `wanted` is the place of the one that we look for
    // the search: {the player, +4 the table, +8 the handle}
    const uint32_t search = frame.Address(0), players = frame.Address(16), figures = frame.Address(80);
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    int32_t count = 0, wanted = -1;
    while (True(Call(ctx, base, players_iterator_next_active, search)))
    {
        const uint32_t entry = Load32(search), player = Load32(search + 8);
        const uint32_t figure = Load32(entry + kFigure) != kNone ? Load32(entry + kFigure) : Load32(entry + kDeadFigure);
        const bool isGood = MayBeWatched(player, entry, figure);
        // Seen from the present one: the one before them, the one after them, or themselves
        if (player == present)
            wanted = step < 0 ? count - 1 : step > 0 && isGood ? count + 1 : count;
        if (isGood)
        {
            Store32(players + uint32_t(count) * 4, player);
            Store32(figures + uint32_t(count) * 4, figure);
            ++count;
        }
    }
    // The present one isn't among them, or is the first and we go back: begin at the end or at the beginning
    if (wanted == -1)
        wanted = step <= 0 ? count - 1 : 0;
    if (isRound)
        wanted = wanted < 0 ? count - 1 : wanted >= count ? 0 : wanted;
    const bool isFound = wanted >= 0 && wanted < count;
    if (figureAt != 0)
        Store32(figureAt, isFound ? Load32(figures + uint32_t(wanted) * 4) : kNone);
    return isFound ? Load32(players + uint32_t(wanted) * 4) : kNone;
})

// Takes a piece of the game state for the cameras.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82202530, directors_take_state, {
    constexpr uint32_t kGameStateSetDirectorGlobals = 0x82200D68;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kDirectors, kGameStateSetDirectorGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822025D0, directors_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, directors_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822025E8, directors_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kDirectors + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a byte of the game state for a mark of the cameras.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82202608, director_mark_take_state, {
    constexpr uint32_t kGameStateSetTls604 = 0x82200D78;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kDirectorScripting, kGameStateSetTls604);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822026A8, director_mark_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, director_mark_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822026C0, director_mark_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kDirectorScripting + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Sets the second number of a description.
//   In:  r3 object: the description
//        r4 value: the number
// (name unconfirmed)
H3_REPLACE_INT(822026E0, object_set_second_field, {
    const uint32_t object = ctx.r3.u32, value = ctx.r4.u32;
    Store32(object + 4, value);
    return ctx.r3.u32;
})

// Takes two pieces of the game state for where the cameras are.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82202CF8, observer_initialize, {
    constexpr uint32_t kObserversName = 0x8203DD10, kGameStateName = 0x8203DD24, kObserversPart = 0x82761460, kGameStatePart = 0x8276146C;
    GuestFrame frame(ctx, base, 16);
    const uint32_t observers = Call(ctx, base, observers_take_state, kObserversPart, kObserversName, 0u, 3880u);
    Store32(Load32(ctx.r13.u32) + tls::kObservers, observers);
    const uint32_t second = Call(ctx, base, observer_second_take_state, kGameStatePart, kGameStateName, 0u, 12u);
    Store32(Load32(ctx.r13.u32) + tls::kObserverGameState, second);
    return Call(ctx, base, shared_entries_clear);
})

// When another part of the level is used, finds out anew in which room each camera is.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82202ED0, observer_initialize_for_new_structure_bsp, {
    // A camera's data: {.., +272 where it is, +284 in which room}
    constexpr uint32_t kUserCount = 4, kPlayerOfUser = 184, kCameraSize = 968, kPlace = 272, kRoom = 284, kLevelHasChanged = 3877;
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t cameras = TlsSlot(ctx, tls::kObservers), playerOfUser = TlsSlot(ctx, tls::kPlayerMappingGlobals) + kPlayerOfUser;
    for (uint32_t user = 0; user < kUserCount; ++user)
        if (const uint32_t camera = cameras + user * kCameraSize; Load32(playerOfUser + user * 4) != kNone)
            result = Call(ctx, base, cluster_reference_from_point, camera + kRoom, camera + kPlace);
    // Not in a cinematic, and not at the very beginning: tell the cameras that the level has changed
    const uint32_t scene = TlsSlot(ctx, tls::kCinematics);
    const bool isInScene = scene != 0 && Load8(scene + 5) != 0;
    if (!isInScene && int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) > 0)
        Store8(cameras + kLevelHasChanged, 1);
    return result;
})

// Takes a piece of the game state for where the cameras are.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82205948, observers_take_state, {
    constexpr uint32_t kGameStateSetObserverGlobals = 0x82202A30;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kObservers, kGameStateSetObserverGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822059E8, observers_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, observers_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82205A00, observers_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kObservers + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a second, small piece of the game state for the cameras.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82205A20, observer_second_take_state, {
    constexpr uint32_t kGameStateSetObserverGamestateGlobals = 0x82202A40;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kObserverGameState, kGameStateSetObserverGamestateGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82205AC0, observer_second_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, observer_second_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82205AD8, observer_second_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kObserverGameState + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Calls the function behind it and nothing else.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82205D94, forward_to_82205da0, {
    return Call(ctx, base, sub_82205DA0);
})

// Always answers yes.
//   Out: r3 = 1
H3_REPLACE_INT(82205DAC, return_one_82205dac, {
    return 1;
})

// Prepares the state of a multiplayer game for a new level: the rules, the teams, the places where players begin, and the changed map. In
// the campaign the state is only cleared.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82205FC8, game_engine_initialize_for_new_map, {
    constexpr uint32_t kStateSize = 0x157F0, kLocalStateSize = 196, kSimulationKind = 20;
    // In the game's options
    constexpr uint32_t kMode = 16, kMultiplayer = 2, kRules = 568, kChangedMap = 1184, kChangedMapHead = 1192, kChangedMapText = 1224;
    constexpr uint32_t kChangedMapNumber = 1436, kChangedMapLevel = 1440;
    // In the rules: whether there are teams, how long a round is and how many lives a team has together
    constexpr uint32_t kGeneralBits = 260, kHasTeams = 1, kMinutes = 261, kTeamLives = 266;
    // In the state of the multiplayer game
    constexpr uint32_t kTeamsPlay = 8, kDecidesHere = 4;  // bits of its first word
    constexpr uint32_t kKind = 81228, kMap = 120, kMapText = 160, kTextSize = 128, kMapNumber = 372, kWatchers = 0xF9A8, kTeleporters = 0x13DD4;
    constexpr uint32_t kPrepareLevel = 20;  // a function of each kind of game
    GuestFrame frame(ctx, base, 96);
    const uint32_t state = TlsSlot(ctx, tls::kGameEngineGlobals), localState = TlsSlot(ctx, tls::kLocalGameEngineGlobals), game = TlsSlot(ctx, kGame);
    Call(ctx, base, memory_fill, state, 0u, kStateSize);
    Call(ctx, base, memory_fill, localState, 0u, kLocalStateSize);
    Store32(state + kKind, 0);
    if (Load32(game + kMode) == kMultiplayer)
    {
        // What kind of game it is; nobody has done or won anything yet
        const uint32_t rules = game + kRules;
        Store32(state + kKind, Load32(rules));
        Store32(state + 44, kNone);
        Store32(state + 48, kNone);
        Store16(state + 63908, 42);
        FillWords(state + 52, kNone, 16);
        for (uint32_t i = 0; i < 9; ++i)
            Store16(state + 16 + i * 2, kNone);
        // The lives of each of the eight teams
        for (uint32_t team = 0; team < 8; ++team)
            Store8(state + 34 + team, Load8(rules + kTeamLives));
        const bool hasTeams = (Load8(rules + kGeneralBits) & kHasTeams) != 0;
        Store32(state, hasTeams ? Load32(state) | kTeamsPlay : Load32(state) & ~kTeamsPlay);
        if (Load8(game + kSimulationKind) != simulation::kClient)
            Store32(state, Load32(state) | kDecidesHere);
        // Clear the points of the players and of the teams
        if (const uint32_t points = Call(ctx, base, game_engine_get_state); points != 0)
        {
            Call(ctx, base, memory_fill, points, 0u, 832u);
            Call(ctx, base, memory_fill, points + 832, 0u, 192u);
            Store8(points + 1024, 0);
            Store32(points + 1028, 0);
            Store8(points + 1032, 0);
        }
        // Is there such a kind of game, and are there settings for multiplayer games at all? Otherwise it can't be played
        if (const int32_t kind = int32_t(Load32(state + kKind)); kind >= 1 && kind <= 10 && Load32(kGameEngines + uint32_t(kind) * 4) != 0)
        {
            const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 416);
            if (settings == kNone || Load32(TagData(settings) + 12) == 0)
                Store32(state + kKind, 0);
            else
            {
                Call(ctx, base, loudspeaker_initialize_for_new_map);
                Call(ctx, base, clean_up_lists_make_empty, state + 0x10538);
                // This kind of game prepares the level for itself. If the level doesn't have what it needs, it can't be played
                if (!True(CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kPrepareLevel)))
                    Store32(state + kKind, 0);
                if (True(Call(ctx, base, engine_has_teams)))
                {
                    Store16(state + 8, 0xFFFF);
                    Store16(state + 10, 0xFFFF);
                }
                // How many seconds a round lasts
                Store16(state + 63884, uint32_t(Load8(rules + kMinutes)) * 60);
            }
        }
        if (const uint32_t points = Call(ctx, base, game_engine_get_state); points != 0)
            Call(ctx, base, points_share_everything, points);
        // Four places of 12 bytes
        for (uint32_t i = 0; i < 4; ++i)
            Store32(localState + 20 + i * 12, kNone);
    }
    // The level as its makers left it, or as somebody has changed it in Forge: that one brings its name and its description
    Call(ctx, base, map_variant_initialize_for_scenario, state + kMap);
    if (Load32(game + kChangedMapLevel) != kNone && True(Call(ctx, base, map_variant_is_valid, game + kChangedMap)))
    {
        Call(ctx, base, saved_thing_set_name, state + kMap, game + kChangedMapHead);
        Call(ctx, base, memory_fill, state + kMapText, 0u, kTextSize);
        Call(ctx, base, csstrncpy, state + kMapText, game + kChangedMapText, kTextSize);
        Store8(state + kMapText + kTextSize - 1, 0);
        Store8(state + 417, 0);
        // Where another console decides, the things on the map have its numbers
        if (const uint32_t number = Load16(game + kChangedMapNumber); Load8(game + kSimulationKind) == simulation::kClient && number != 0)
            Store16(state + kMapNumber, number);
    }
    for (uint32_t i = 0; i < 64; ++i)
        Store32(state + kWatchers + i * 20, kNone);
    Call(ctx, base, memory_fill, state + kTeleporters, 0u, 3600u);
    const uint32_t result = Call(ctx, base, teleporters_initialize, state + kTeleporters);
    Store32(state + 88040, 0);
    Store32(state + 88044, 0);
    return result;
})
