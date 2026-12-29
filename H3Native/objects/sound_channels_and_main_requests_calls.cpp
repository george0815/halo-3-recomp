// The sound channels that play now: where the ears are, how loud each sound is, and what it plays next; and what the main loop does
// when somebody asked it for something, or while it waits.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82084820, players_input_update);
H3_GAME_FUNCTION(820848A8, game_end_requests_handle);
H3_GAME_FUNCTION(82084AF0, game_is_interrupted);
H3_GAME_FUNCTION(82084C68, game_playback_is_active);
H3_GAME_FUNCTION(82084D28, loading_update);
H3_GAME_FUNCTION(82088570, memory_step_begin);
H3_GAME_FUNCTION(82088880, async_tasks_update);
H3_GAME_FUNCTION(8208EFE8, network_read_messages_now);
H3_GAME_FUNCTION(8208F2B8, network_services_update);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9390, sound_get_gain);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9790, decibels_clamp);
H3_GAME_FUNCTION(820F9B38, sound_channel_settings_get);
H3_GAME_FUNCTION(820FA7E8, sound_channel_start);
H3_GAME_FUNCTION(820FA928, cached_tag_resource_request);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(82101518, used_list_begin_round);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82122E40, network_update);
H3_GAME_FUNCTION(82129E48, sound_doppler_pitch);
H3_GAME_FUNCTION(82137F40, sound_classes_update);
H3_GAME_FUNCTION(82139768, sound_listener_set_from_camera);
H3_GAME_FUNCTION(8213AE18, sound_voice_queue_permutation);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213B830, sound_get_closest_place_to_listener);
H3_GAME_FUNCTION(8213BAB0, sound_class_get_reverb);
H3_GAME_FUNCTION(8213BB10, sound_calculate_3d);
H3_GAME_FUNCTION(8213E2D8, sound_channel_apply);
H3_GAME_FUNCTION(8213E350, decoded_sounds_feed_all);
H3_GAME_FUNCTION(8213EFB0, sound_engine_work);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821469E0, textures_set_sharpness);
H3_GAME_FUNCTION(8216CD20, distortion_target_begin);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821924C0, pictures_wait_for_screen);
H3_GAME_FUNCTION(82192880, picture_finish);
H3_GAME_FUNCTION(82199178, zone_set_request);
H3_GAME_FUNCTION(8219B310, game_save_now);
H3_GAME_FUNCTION(8219B518, game_load_saved);
H3_GAME_FUNCTION(8219B970, game_save_to_file);
H3_GAME_FUNCTION(8219C388, big_buffer_get);
H3_GAME_FUNCTION(8219C5D0, stored_game_load);
H3_GAME_FUNCTION(8219D018, quaternion_transform_vector);
H3_GAME_FUNCTION(821A2C18, sound_step_if_late);
H3_GAME_FUNCTION(821A39E8, world_sound_fade_update);
H3_GAME_FUNCTION(821A47F0, playing_sound_is_wanted);
H3_GAME_FUNCTION(821A5B28, sound_channels_advance_all);
H3_GAME_FUNCTION(821A5FC0, sounds_update_voices);
H3_GAME_FUNCTION(821A6348, sound_channel_choose_voice);
H3_GAME_FUNCTION(821A65F8, response_curve_value);
H3_GAME_FUNCTION(821A73A8, entry_flag_3_set);
H3_GAME_FUNCTION(821A83E8, sound_start_waiting_ones);
H3_GAME_FUNCTION(821A9A68, loading_film_or_bar_draw);
H3_GAME_FUNCTION(821AA040, main_do_save);
H3_GAME_FUNCTION(821AA0F0, game_go_back_to_saved);
H3_GAME_FUNCTION(821AA1D0, main_do_zone_set_load);
H3_GAME_FUNCTION(821AA240, main_do_change_of_pieces);
H3_GAME_FUNCTION(821AFB50, work_step_get_memory);
H3_GAME_FUNCTION(821AFC20, work_step_give_back_memory);
H3_GAME_FUNCTION(821B3828, map_file_update_wanted);
H3_GAME_FUNCTION(821B3D08, data_store_set_zones);
H3_GAME_FUNCTION(821B3E10, network_parts_unpack);
H3_GAME_FUNCTION(821B3F00, data_store_list_header_parts);
H3_GAME_FUNCTION(821B3FD8, stream_make_new);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821E1FE0, film_note_cameras);
H3_GAME_FUNCTION(821E20F0, cameras_restore);
H3_GAME_FUNCTION(821E2780, film_load_state);
H3_GAME_FUNCTION(821E2A68, saved_film_is_at_end);
H3_GAME_FUNCTION(821E2B20, film_update_jumps);
H3_GAME_FUNCTION(821E4320, main_begin_menu);
H3_GAME_FUNCTION(821FAD80, sound_messages_receive);
H3_GAME_FUNCTION(822026E8, camera_wish_from_object);
H3_GAME_FUNCTION(8220D230, whole_screen_draw);
H3_GAME_FUNCTION(8220F220, movie_end);
H3_GAME_FUNCTION(82217EE8, points_for_going_back);
H3_GAME_FUNCTION(82218020, campaign_points_refresh);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(8221DA90, resource_loader_cancel_all);
H3_GAME_FUNCTION(82288C88, sound_layer_set);
H3_GAME_FUNCTION(822AC2F8, cache_keep_needed);
H3_GAME_FUNCTION(822ACDF8, block_store_resize);
H3_GAME_FUNCTION(822ADB48, resource_cache_update);
H3_GAME_FUNCTION(824508D0, loading_picture_begin);
H3_GAME_FUNCTION(82450F48, loading_ring_update);
H3_GAME_FUNCTION(82451168, loading_ring_draw_next);
H3_GAME_FUNCTION(8247A948, hint_show_to_all);
H3_GAME_FUNCTION(8247AA30, hint_show_checkpoint);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8259F5C0, SetEvent);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // The sound system's tables; here stand their addresses:
    //   channels, 36 bytes each {the sound that plays, or -1, .., +9 (byte) ends, +10 hidden, +11 was hidden, +12 its voice, +14 its
    //   special place, .., +28 which piece plays, .., +32 the next piece}
    constexpr uint32_t kChannelSize = 36;
    //   sounds, 192 bytes each {.., +4 bits, +12 the tag, +24 bits, +27 its upper half: how the place is stored, +28 how loud, .., +36 the
    //   place, +64 how it moves, +76 who hears it, .., +164 pitch range, +165 which variant, +166 which piece, +169 which listener}
    constexpr uint32_t kSoundSize = 192;
    //   everything else {.., +152 is the system ready (3 bytes), +156 wants a step, +157 is in a step, .., +164 when the last step was,
    //   +172 four listeners, 80 bytes each, .., +556 two kinds of echo, .., +656 how many channels}
    constexpr uint32_t kListenerSize = 80;
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4, kNotTurned = 0x8203AAA8;


    // Is a game running? (the third byte is far behind the first two)
    bool GameRuns(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    uint32_t Channel(uint32_t which) { return Load32(kSoundChannels) + uint32_t(int16_t(which)) * kChannelSize; }
    uint32_t SoundOf(uint32_t channel) { return Element(Load32(kPlayedSounds), Load32(channel), kSoundSize); }
    int32_t ChannelCount() { return Short(Load32(kSoundSystem) + 656); }
    double AsReal(uint32_t bits) { return double(std::bit_cast<float>(bits)); }

    // Does somebody on this console hear a sound that is only for one group?
    bool IsHeard(uint32_t sound)
    {
        const uint32_t group = uint32_t(Byte(sound + 76));
        return group <= 15 && (ShiftBit(group) & Load32(kActiveParts)) != 0;
    }
}

// The sound system's step for times when the game can't do it: if the last one is too long ago, does everything that keeps the sounds
// going.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A2C18, sound_step_if_late, {
    constexpr uint32_t kLongest = 0x820336F0, kAlways = 0x828A1EF2;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    const uint32_t system = Load32(kSoundSystem), passed = now - Load32(system + 164);
    if (!GameRuns(ctx))
        return now;
    // How long is too long depends on how fast the game runs
    const double longest = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(kLongest));
    if (!(ToReal(passed) > longest) && Load8(kAlways) == 0)
        return now;
    const bool isInStep = Load8(system + 157) != 0;
    Store8(system + 156, 1);
    if (isInStep)
    {
        Store8(system + 156, 0);
        return now;
    }
    Store8(system + 157, 1);
    if (Load8(system + 152) != 0 && Load8(system + 153) != 0 && Load8(system + 154) != 0)
    {
        // Wait until the thread that makes the sounds has finished
        if (const uint32_t finished = Load32(kLocks + 2208); finished != 0)
            Call(ctx, base, wait_for_object, finished, kNone, 0u);
        Call(ctx, base, loading_update, Load32(kResourceStore + 8));
        Call(ctx, base, sound_messages_receive);
        Call(ctx, base, sound_classes_update);
        Call(ctx, base, world_sound_fade_update);
        // Sounds that can't go on are ended
        for (int32_t i = 0; i < ChannelCount(); ++i)
        {
            const uint32_t channel = Channel(uint32_t(i));
            if (Load32(channel) == kNone || Load8(channel + 9) != 0)
                continue;
            if (!True(Call(ctx, base, playing_sound_is_wanted, Load32(channel))))
                Call(ctx, base, sound_stop, Load32(channel), 3u);
        }
        Call(ctx, base, sound_channels_advance_all);
        Call(ctx, base, sounds_update_voices);
        Call(ctx, base, sound_messages_receive);
        Call(ctx, base, decoded_sounds_feed_all);
        Call(ctx, base, sound_engine_work);
        // The other thread may go on
        Call(ctx, base, SetEvent, Load32(kLocks + 2196));
    }
    Call(ctx, base, used_list_begin_round, Load32(kSoundPieces + 8));
    const uint32_t systemNow = Load32(kSoundSystem);
    Store8(systemNow + 157, 0);
    Store8(systemNow + 156, 0);
    return ctx.r3.u32;
})

// Finds out where the ears of each of the four players are: at the camera, or, for somebody who sits in a vehicle, between the camera and
// the head.
//   In:  r3 (byte) 1: also tell the sound engine about it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A41C0, listeners_update, {
    constexpr uint32_t kCameraSize = 968, kListeners = 4;
    constexpr uint32_t kFromObject = 0x828A1EF1;  // 1: the ears are always in the object itself
    constexpr uint32_t kNoEcho = 0x82035D40, kSeatSize = 228;
    const bool tell = True(ctx.r3.u32);
    if (!GameRuns(ctx))
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 624);
    const bool areSeveral = Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) > 1;
    // {in which room, +8 the place, +24 up, +40 forward, +56 how it moves, +80 a direction, +96 a point}
    const uint32_t room = frame.Address(0), place = frame.Address(8), up = frame.Address(24), forward = frame.Address(40);
    const uint32_t speed = frame.Address(56), turn = frame.Address(80), point = frame.Address(96), ground = frame.Address(112);
    for (uint32_t i = 0; i < kListeners; ++i)
    {
        const uint32_t listener = Load32(kSoundSystem) + i * kListenerSize + 172;
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals);
        if (Load32(kActiveParts) == 0 || Load32(players + 184 + i * 4) == kNone)
        {
            // Nobody plays there
            Store32(listener + 4, kNone);
            continue;
        }
        // {place, +12 room, +16 how it moves, .., +40 forward, +52 up}
        const uint32_t camera = TlsSlot(ctx, tls::kObservers) + i * kCameraSize + 272;
        const uint32_t object = Load32(players + 200 + i * 4);
        const bool fromObject = Load8(kFromObject) != 0;
        const uint32_t mode = fromObject ? 0 : Load32(TlsSlot(ctx, tls::kDirectors) + i * 12 + 1412);
        const auto UseCamera = [&] {
            Copy(place, camera, 12);
            Store32(room, Load32(camera + 12));
            Copy(forward + 0, camera + 40, 12);
            Copy(up + 0, camera + 52, 12);
        };
        if (object == kNone || (!fromObject && (ShiftBit(mode) & 3) == 0))
        {
            // The camera is somewhere for itself
            UseCamera();
            Copy(speed, camera + 16, 12);
        }
        else if (fromObject)
        {
            const uint32_t eyes = frame.Address(176);  // {.., +4 place, .., +44 forward, +56 up}
            Call(ctx, base, camera_wish_from_object, object, Data(ctx, object) + 424, eyes);
            Copy(forward, eyes + 44, 12);
            Copy(up, eyes + 56, 12);
            Copy(place, eyes + 4, 12);
            Call(ctx, base, object_get_velocities, object, speed, 0u);
            Call(ctx, base, cluster_reference_from_point, room, place);
        }
        else
        {
            const uint32_t data = Data(ctx, object), vehicle = Load32(data + 16);
            const int32_t seatIndex = Short(data + 582);
            if (vehicle != kNone && seatIndex != -1 && int16_t(mode) != 0)
            {
                // In a vehicle, seen from outside: how much the head counts is a setting of the seat
                const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
                const uint32_t seat = seats + uint32_t(seatIndex) * kSeatSize;
                Call(ctx, base, object_get_head_position, object, point);
                const double share = Real(seat + 68);
                for (uint32_t axis = 0; axis < 12; axis += 4)
                {
                    const double from = Real(camera + axis);
                    StoreFloat(place + axis, Single(Single(Real(point + axis) - from) * share + from));
                }
                Call(ctx, base, quaternion_from_vectors, turn, camera + 40, data + 448);
                ctx.f1.f64 = Real(seat + 68);  // (takes the place of r5)
                Call(ctx, base, quaternion_interpolate, kNotTurned, turn, ctx.r5.u32, turn);
                Call(ctx, base, quaternion_normalize, turn);
                Call(ctx, base, quaternion_transform_vector, turn, camera + 40, forward);
                Call(ctx, base, quaternion_transform_vector, turn, camera + 52, up);
                Call(ctx, base, cluster_reference_from_point, room, place);
                if (Load8(room) == 0xFF)
                    Store32(room, Load32(camera + 12));  // outside of all rooms
            }
            else
                UseCamera();
            Call(ctx, base, object_get_velocities, object, speed, 0u);
        }

        // What is under the ears? Only asked when one player plays here
        Store8(listener + 10, 1);
        uint32_t material = 0xFFFF;
        bool isUnder = false;
        if (!areSeveral)
        {
            Store16(ground + 60, 0xFFFF);
            ctx.f1.f64 = Real(kZero);  // (takes the place of r5)
            isUnder = True(Call(ctx, base, water_find_at, 1u, place, ctx.r5.u32, ground));
            material = Load16(ground + 60);
        }
        Store8(listener + 11, isUnder ? 1 : 0);
        Store16(listener + 8, material);
        // The matrix that gives a place as the listener hears it
        const uint32_t matrix = Call(ctx, base, matrix4x3_from_forward_and_up, listener + 12, forward, up);
        Copy(matrix + 40, place, 12);
        Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, speed, listener + 64);
        Store32(listener + 4, Load32(room));
    }
    if (!tell)
        return ctx.r3.u32;

    // The sound engine gets an ear in the middle, and the two kinds of echo {strength, +4 the tag or -1, +8 four numbers}
    const uint32_t ears = frame.Address(112), echoes = frame.Address(416);
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t from = Load32(kSoundSystem) + 556 + i * 28, to = echoes + i * 24, tag = Load32(from + 4);
        Store32(to, tag == kNone ? kNoEcho : TagData(tag));
        Copy(to + 4, from + 8, 16);
        StoreFloat(to + 20, Real(from));
        if (areSeveral)
            StoreFloat(to + 20, Single(Real(from) * Real(kHalf)));
    }
    Copy(ears, kZeroVector, 12);
    Copy(ears + 12, kForward, 12);
    Copy(ears + 24, kUp, 12);
    Copy(ears + 36, kZeroVector, 12);
    Store32(ears + 48, 2);
    Store32(ears + 52, echoes);
    return Call(ctx, base, sound_listener_set_from_camera, ears);
})

// Gives a channel how loud, how high and from where its sound is heard now, and gets the next piece of the sound ready.
//   In:  r3 which channel; r4 how much louder, a number with a fraction, as its bits; r5 how it is heard {.., +20 how fast it comes closer,
//        ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A55C0, sound_channel_play, {
    constexpr uint32_t kStarted = 0x200, kEnds = 0x40, kIsLoading = 8;
    const uint32_t which = ctx.r3.u32, louder = ctx.r4.u32, heard = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1344);
    const uint32_t channel = Channel(which), sound = SoundOf(channel), definition = TagData(Load32(sound + 12));
    const uint32_t bitsAt = sound + 4;
    // What the voice gets {.., +8 how high, +12 how loud, .., +92 which loop, .., +120 more about it}
    const uint32_t settings = frame.Address(16);
    for (uint32_t i = 0; i < 1204; i += 4)
        Store32(settings + i, 0);
    if ((Load8(sound + 24) & 1) != 0)
        Store8(settings + 1184, 1);

    // How high: somewhere between the lowest and the highest of its class. (The original adds these numbers in this order)
    const double loud = Single(Real(sound + 32) + Single(Real(sound + 156) + AsReal(louder)));
    const double strength = Real(sound + 28);
    const uint32_t heights = Load32(Load32(kSoundTags) + 28) + uint32_t(Short(definition + 14)) * 20;
    const double lowest = Single(double(Short(heights + 8))), highest = Single(double(Short(heights + 10)));
    double height = Single(Single(Single(highest - lowest) * strength + Real(sound + 152)) + lowest);
    ctx.f1.f64 = strength;
    const uint32_t loudness = Call(ctx, base, sound_get_gain, definition, std::bit_cast<uint32_t>(float(loud)));
    Call(ctx, base, sound_channel_settings_get, which, sound, heard, settings);

    // A sound has ranges of height, each with some variants, and each variant some pieces {.., +8 the first, +12 how many, +14 how loud}
    const uint32_t parts = Load32(kSoundTags);
    const uint32_t range = Load32(parts + 64) + uint32_t(Short(definition + 6) + Byte(sound + 164)) * 12;
    const uint32_t usualHeight = Load32(parts + 52) + uint32_t(Short(range + 2)) * 14;
    const int32_t firstVariant = int32_t(Load32(range + 8) << 12) >> 12;
    const uint32_t variant = Load32(parts + 76) + uint32_t(firstVariant + Byte(sound + 165)) * 16;
    const uint32_t loop = Load32(sound + 172);
    const auto LoopEntry = [&](uint32_t handle) { return Element(Load32(kSoundImpulses), handle, 28); };
    Store32(settings + 100, 0);
    Store32(settings + 92, loop);
    height = Single(height - Single(double(Short(usualHeight))));
    StoreFloat(settings + 8, height);
    if ((Load16(sound + 6) & 2) != 0)
    {
        // What moves towards the listener sounds higher
        const uint32_t soundClass = Call(ctx, base, sound_class_get, Byte(definition + 2));
        double distance = Real(kZero);
        if (loop == kNone)
        {
            Call(ctx, base, sound_doppler_pitch, Byte(sound + 169), sound + 36);
            distance = ctx.f1.f64;
        }
        else if (const uint32_t entry = LoopEntry(loop); Load32(entry + 4) != kNone)
            distance = Real(entry + uint32_t(Byte(sound + 169) + 3) * 4);
        StoreFloat(settings + 8, Single(Single(Real(soundClass + 128) * Real(heard + 20)) * distance + height));
    }

    // The loudness, with what this piece adds
    const auto SetLoudness = [&](uint32_t piece) {
        const double sum = Single(Single(double(Byte(piece + 14))) + AsReal(loudness));
        Store32(settings + 12, Call(ctx, base, decibels_clamp, std::bit_cast<uint32_t>(float(sum))));
    };
    if ((Load16(bitsAt) & kStarted) == 0)
    {
        // It starts now
        SetLoudness(variant);
        Call(ctx, base, sound_channel_apply, which, settings);
        Call(ctx, base, sound_voice_queue_permutation, which, variant, uint32_t(Load16(sound + 166)));
        if (const uint32_t loopNow = Load32(sound + 172); loopNow != kNone)
        {
            // One of those that the loop still has to start. Their number is above two other bits
            const uint32_t entry = LoopEntry(loopNow);
            uint32_t left = kNone;
            if (Load32(entry + 4) != kNone)
            {
                const uint32_t bits = Load8(entry + 3);
                left = bits >> 2;
                Store8(entry + 3, ((left - 1) << 2 | (bits & 3)) & 0xFE);
            }
            Store8(sound + 3, left);
        }
        Store16(bitsAt, Load16(bitsAt) | kStarted);
    }
    else if (const uint32_t piece = Load32(channel + 28); piece != 0)
    {
        SetLoudness(piece);
        Call(ctx, base, sound_layer_set, kSoundKinds, Short(channel + 12), settings, settings + 120);
    }

    if ((Load16(bitsAt) & kEnds) != 0)
        return ctx.r3.u32;
    // The voice has room for one more piece, and it is loaded: put it there
    if ((Load16(bitsAt) & kIsLoading) != 0 && Load32(channel + 32) == 0 && True(Call(ctx, base, cached_tag_resource_request, sound, 0u)))
    {
        Call(ctx, base, sound_voice_queue_permutation, which, variant, uint32_t(Load16(sound + 166)));
        Store16(bitsAt, Load16(bitsAt) & ~kIsLoading);
    }
    const auto NextPiece = [&]() -> int32_t {
        const int32_t piece = Short(sound + 166);
        return variant != 0 && piece < int32_t(Load16(variant + 12)) - 1 ? int16_t(piece + 1) : -1;
    };
    if ((Load16(bitsAt) & kIsLoading) == 0)
    {
        if (const int32_t next = NextPiece(); next != -1)
        {
            // Have the next piece loaded
            Call(ctx, base, sound_channel_start, Load32(channel), Load32(sound + 12), Byte(sound + 164), Byte(sound + 165), next);
            Call(ctx, base, cached_tag_resource_request, sound, 0u);
            Store16(bitsAt, Load16(bitsAt) | kIsLoading);
        }
        else
        {
            // That was the last one
            Store16(bitsAt, Load16(bitsAt) | kEnds);
            Call(ctx, base, entry_flag_3_set, which);
        }
    }
    // Three kinds of sounds, long ones, also have the piece after that loaded
    const int32_t kind = Byte(definition + 2);
    if ((kind == 38 || kind == 48 || kind == 49) && (Load16(bitsAt) & kIsLoading) != 0)
        if (const int32_t next = NextPiece(); next != -1)
        {
            const uint32_t piece = Load32(Load32(kSoundTags) + 152) + (Load32(variant + 8) + uint32_t(next)) * 20;
            Call(ctx, base, sound_data_request, Load32(sound + 12), piece, 1u);
        }
    return ctx.r3.u32;
})

// Makes a list of all places where sounds come from now, to find out which walls are between them and the listeners.
//   In:  r3 the list {how many, +4 256 of 80 bytes: which listener, .., +36 the place, +48 the answer (20 bytes), +68 a setting, +72 the
//        room, +76 what has to be done (4 bytes)}; r4 for each special place: where its answer will be; r5 the same for each voice
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A5B98, sound_places_collect, {
    constexpr uint32_t kMost = 256, kEntrySize = 80;
    const uint32_t list = ctx.r3.u32, placeAnswers = ctx.r4.u32, voiceAnswers = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t areListed = frame.Address(0);  // one bit for each special place
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(areListed + i, 0);
    // The next entry, with an empty answer
    const auto AddEntry = [&](uint32_t sound, uint32_t place) {
        const uint32_t count = Load32(list) + 1, entry = list + 4 + (count - 1) * kEntrySize;
        Store32(list, count);
        Store32(entry, uint32_t(Byte(sound + 169)));
        Copy(entry + 36, place, 12);
        for (uint32_t k = 48; k < 64; k += 4)
            StoreFloat(entry + k, Real(kZero));
        Store16(entry + 64, 0xFFFF);
        Store16(entry + 72, Load16(sound + 76));
        Store16(entry + 74, Load16(sound + 78));
        Store8(entry + 77, 0);
        return entry;
    };
    for (int32_t i = 0; i < ChannelCount() && Load32(list) != kMost; ++i)
    {
        const uint32_t channel = Channel(uint32_t(i));
        ctx.r3.s64 = int16_t(i);  // a leftover
        if (Load32(channel) == kNone || Load8(channel + 9) != 0 || !True(Call(ctx, base, sound_channel_choose_voice, int32_t(int16_t(i)))))
            continue;
        const uint32_t sound = SoundOf(channel), more = Load16(sound + 24);
        const int32_t mode = Byte(sound + 27) >> 4;
        const bool isOff = (Load16(sound + 4) & 4) != 0;
        if (mode == 1 && !isOff && (more & 0x81) == 0)
        {
            // It has a place in the level. Several sounds can have the same one
            const int32_t place = Short(channel + 14);
            if (place == -1)
                continue;
            const uint32_t word = areListed + uint32_t(place >> 5) * 4, bit = ShiftBit(uint32_t(place) & 31);
            if ((Load32(word) & bit) != 0)
                continue;
            const uint32_t definition = TagData(Load32(sound + 12));
            const uint32_t entry = AddEntry(sound, sound + 36);
            Store32(word, Load32(word) | bit);
            Store8(entry + 76, 0);
            Store8(entry + 78, more >> 7 & 1);
            // May the search be a simple one? The sound, its class or its tag says so
            const auto SoundClass = [&] { return Call(ctx, base, sound_class_get, Byte(definition + 2)); };
            const bool isSimple =
                (Load16(sound + 24) & 0x2000) != 0 || (Load16(SoundClass() + 10) & 0x40) != 0 || (Load16(definition) & 0x10) != 0;
            Store8(entry + 79, isSimple ? 1 : 0);
            StoreFloat(entry + 68, Real(SoundClass() + 136));
            Store32(placeAnswers + uint32_t(Short(channel + 14)) * 4, entry + 48);
        }
        else if (mode == 0 && !isOff && (more & 0x1000) != 0 && IsHeard(sound))
        {
            // It is everywhere, but only in one room
            if (Load16(channel + 12) == 0xFFFF)
                continue;
            const uint32_t entry = AddEntry(sound, kZeroVector);
            Store8(entry + 76, 1);
            Store8(entry + 78, 1);
            Store8(entry + 79, 1);
            Store16(entry + 74, 0xFFFF);
            StoreFloat(entry + 68, Real(kOne));
            Store32(voiceAnswers + uint32_t(Short(channel + 12)) * 4, entry + 48);
        }
    }
    return ctx.r3.u32;
})

// Tells the sound engine where a channel's sound comes from, and how much the walls hold back. Sounds without a place only become
// quieter.
//   In:  r3 which channel; r4 the walls {how much they block, .., +8 how far around them it is, ..}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A6698, sound_channel_set_place, {
    constexpr uint32_t kTiny = 0x8203AA78, kShortTime = 0x8202AED4, kUsualEcho = kShortTime - 27644;
    // +216 the places (68 bytes each), .., +13544 ..}
    const uint32_t walls = ctx.r4.u32, channel = Channel(ctx.r3.u32), sound = SoundOf(channel);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    Store8(channel + 11, Load8(channel + 10));
    Store8(channel + 10, 0);
    const uint32_t mode = uint32_t(Byte(sound + 27) >> 4);
    const double zero = Real(kZero), one = Real(kOne);
    const auto Definition = [&] { return TagData(Load32(sound + 12)); };
    // How much of it passes the walls. Under water, or wherever the listener is then, other numbers count
    const auto SetFor = [](uint32_t soundClass, uint32_t listener) { return soundClass + (Load8(listener + 11) != 0 ? 32 : 16); };
    const auto Passes = [&](uint32_t soundClass, double most) {
        ctx.f1.f64 = Real(soundClass + 136);
        ctx.f2.f64 = most;
        Call(ctx, base, response_curve_value, walls);
        return ctx.f1.f64;
    };
    if (mode == 0)
    {
        if ((Load16(sound + 24) & 0x1000) == 0)
            return ctx.r3.u32;
        if (walls == 0)
        {
            if (!IsHeard(sound))
                StoreFloat(sound + 28, zero);
            return ctx.r3.u32;
        }
        const uint32_t soundClass = Call(ctx, base, sound_class_get, Byte(Definition() + 2));
        const uint32_t system = Load32(kSoundSystem), listener = system + uint32_t(Byte(sound + 169)) * kListenerSize + 172;
        const double passes = Passes(soundClass, Single(Real(soundClass + 124) * Real(system + 660)));
        const double least = Real(SetFor(soundClass, listener) + 12);
        const double held = ClampToUnit(Single(Single(one - least) * passes + least));
        StoreFloat(sound + 28, Single(Single(one - held) * Real(sound + 28)));
        return ctx.r3.u32;
    }
    if (mode >= 3 || (Load16(sound + 6) & 2) == 0 || Load16(channel + 14) == 0xFFFF)
        return ctx.r3.u32;

    // {which listener, +4 bits, +8 place, +20 how it moves, +32 forward, +44 up, +56 two strengths, +64 loudness, +68 two times}
    const uint32_t place = frame.Address(48);
    const uint32_t which = uint32_t(Byte(sound + 169)), system = Load32(kSoundSystem), listener = system + which * kListenerSize + 172;
    if (mode == 1)
    {
        // Its place is one in the level: turn it into one as the listener hears it
        const uint32_t from = frame.Address(8), speed = frame.Address(24);
        Call(ctx, base, sound_get_closest_place_to_listener, sound + 24, which, from);
        Call(ctx, base, matrix4x3_inverse_transform_point, listener + 12, from, from);
        Call(ctx, base, matrix4x3_inverse_transform_vector, listener + 12, sound + 64, speed);
        Copy(place + 8, from, 12);
        Copy(place + 20, speed, 12);
    }
    else
    {
        Copy(place + 8, sound + 36, 12);
        Copy(place + 20, sound + 64, 12);
    }
    const int32_t kind = Byte(Definition() + 2);
    const uint32_t soundClass = Call(ctx, base, sound_class_get, kind);
    Store32(place, which);
    Copy(place + 32, kForward, 12);
    Copy(place + 44, kUp, 12);
    const uint32_t isUnder = Load8(listener + 11);
    // The loudness that all sounds have, and that of this kind
    const auto SetLoudness = [&] {
        ctx.f1.f64 = Real(kMainVolume);
        const double all = AsReal(Call(ctx, base, gain_to_decibels));
        const uint32_t ofKind = Call(ctx, base, sound_class_get_reverb, kind, isUnder);
        StoreFloat(place + 64, Single(all + Real(ofKind)));
    };
    if (walls == 0)
    {
        StoreFloat(place + 60, zero);
        StoreFloat(place + 56, zero);
        SetLoudness();
        StoreFloat(place + 72, zero);
        StoreFloat(place + 68, zero);
    }
    else
    {
        const uint32_t numbers = SetFor(soundClass, listener);
        const double most = Single(Real(soundClass + 124) * Real(system + 660)), curve = Real(soundClass + 136);
        // Both ways of being blocked together
        const double open = Single(-(Single(one - Real(walls + 8)) * Single(one - Real(walls)) - one));
        const double blocked = Single(open * Single(one - most) + most);
        double direct = zero;
        if (curve > Real(kTiny) && blocked > Real(kTiny))
        {
            ctx.f1.f64 = ClampToUnit(blocked);
            ctx.f2.f64 = Single(one / curve);
            Call(ctx, base, game_pow);  // to the power of
            direct = Single(ctx.f1.f64);
        }
        const double passes = Passes(soundClass, most);
        const double leastDirect = Real(numbers + 8), least = Real(numbers + 12);
        StoreFloat(place + 60, ClampToUnit(Single(Single(one - leastDirect) * direct + leastDirect)));
        StoreFloat(place + 56, ClampToUnit(Single(Single(one - least) * passes + least)));
        SetLoudness();
        // How much echo: 0 stands for the usual amount
        const uint32_t classNow = Call(ctx, base, sound_class_get, kind);
        const double echo = Real(Load32(kSoundSystem) + 608);
        const auto OrUsual = [&](double value) { return value == zero ? Real(kUsualEcho) : value; };
        StoreFloat(place + 72, Single(echo * OrUsual(Real(classNow + 140))));
        StoreFloat(place + 68, Single(echo * OrUsual(Real(classNow + 144))));
    }
    // Did it start in this step? Then the engine must not glide to the new place
    const bool isNew = Load32(sound + 148) == Load32(Load32(kSoundSystem) + 168);
    Store32(place + 4, (isUnder != 0 ? 1 : 0) | 2 | (isNew ? 4 : 0));
    if ((ShiftBit(which) & Load32(kSoundEngine + 212)) == 0)
        return ctx.r3.u32;
    const uint32_t index = uint32_t(Short(channel + 14)), shape = Load16(Load32(kSoundEngine) + index * 32 + 40) >> 9 & 7;
    ctx.f1.f64 = Real(kShortTime);
    return Call(ctx, base, sound_calculate_3d, kSoundEngine + 216 + index * 68, kSoundEngine + 13544, shape, kSoundEngine + 4 + which * 52,
        place);
})

// Does what the main loop was asked for since the last time: load the saved game, save, change the level, leave the game, ...
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A8A08, main_requests_handle, {
    constexpr uint32_t kSaves = kSavedGames + 0x1F368;  // storing the saved game {(byte) .., +1 (byte) is it busy, ..}
    constexpr uint32_t kHasOldLevel = vars::kFilm + 0x101F0;
    constexpr uint32_t kLoadText = 0x8203B25C, kSaveText = 0x8203B26C, kGroupText = 0x8203B254;
    GuestFrame frame(ctx, base, 656);
    // Was this asked for? One byte for each wish
    const auto Asked = [](uint32_t which) { return Load8(kMainRequests + which) != 0; };
    const auto Clear = [](uint32_t which) { Store8(kMainRequests + which, 0); };
    if (Asked(3))
        Clear(3);
    // The players' input: in every round
    Call(ctx, base, players_input_update);
    Call(ctx, base, game_end_requests_handle);
    if (!True(Call(ctx, base, game_is_interrupted)))
        return ctx.r3.u32;
    // While it does all this, the picture is drawn by somebody else
    const uint32_t drawing = Call(ctx, base, graphics_chip_take);
    const uint32_t note = frame.Address(64);

    // Go back to the saved game. Wish 76 is the same with fixed settings
    if (Asked(76))
    {
        Store8(kMainRequests + 73, 1);
        Store8(kMainRequests + 79, 1);
        Clear(80);
        Clear(76);
    }
    if (Asked(73))
    {
        const uint32_t how = (Asked(79) ? 1 : 0) | (Asked(80) ? 2 : 0);
        Call(ctx, base, points_for_going_back);
        Call(ctx, base, game_load_saved, how);
        Call(ctx, base, campaign_points_refresh);
        Call(ctx, base, argument_list_initialize, note, 0u, kLoadText, 1u, kGroupText);
        Clear(79);
        Clear(80);
        Clear(73);
    }
    if (Asked(71))
        Call(ctx, base, main_do_save);

    if (Asked(88))
        Clear(88);
    // While a film plays: is it at its end?
    if (True(Call(ctx, base, game_playback_is_active)))
    {
        const uint32_t isDone = frame.Address(48), kept = frame.Address(96);
        Call(ctx, base, film_note_cameras, kept);
        if (Load8(kHasOldLevel) != 0)
        {
            Call(ctx, base, film_load_state);
            Store8(kHasOldLevel, 0);
        }
        Store8(isDone, 0);
        if (True(Call(ctx, base, saved_film_is_at_end)))
            Call(ctx, base, film_update_jumps, isDone);
        if (Load8(isDone) == 0)
            Call(ctx, base, cameras_restore, kept);
    }

    // The saved game on the disk
    if (Asked(84))
    {
        Call(ctx, base, stored_game_load, kSaves);
        Clear(84);
    }
    if (Load8(kSaves + 1) != 0)
        Call(ctx, base, big_buffer_get, kSaves);
    if (Asked(85))
        Clear(85);

    // Another part of the level
    if (Asked(77))
    {
        if (!True(Call(ctx, base, zone_set_request, Load32(kMainRequests + 92))))
            Call(ctx, base, main_begin_menu);
        Clear(77);
        Store32(kMainRequests + 92, kNone);
    }
    if (Asked(78))
        Call(ctx, base, main_do_zone_set_load);
    if (Asked(82))
        Call(ctx, base, main_do_change_of_pieces);

    // Save the game
    if (Asked(74))
    {
        Call(ctx, base, hint_show_checkpoint, 0u);
        if (GameRuns(ctx))
        {
            Call(ctx, base, game_save_now);
            Call(ctx, base, argument_list_initialize, note, 0u, kSaveText, 1u, kGroupText);
        }
        Clear(74);
    }
    if (Asked(75))
        Call(ctx, base, game_go_back_to_saved);
    // These two wait until a game runs
    if (Asked(5) && GameRuns(ctx))
    {
        Call(ctx, base, game_save_to_file, kMainRequests + 7);
        Clear(5);
    }
    if (Asked(6) && GameRuns(ctx))
        Clear(6);
    if (Asked(81))
    {
        Clear(81);
        if (GameRuns(ctx))
            Call(ctx, base, hint_show_to_all, 0u);
    }
    if (Asked(86))
        Clear(86);

    // The data of the network game has to be made new
    if (const uint32_t stream = Load32(kResourceStore + 8); stream != 0 && Load8(stream + 607) != 0)
    {
        Call(ctx, base, stream_make_new, stream);
        Call(ctx, base, resource_loader_cancel_all, stream + 0x30000 - 21248);
        Store8(stream + 607, 0);
        Store8(stream + 0x2AD68, 1);
        Call(ctx, base, map_file_update_wanted, stream);
    }
    return Call(ctx, base, graphics_chip_release, drawing);
})

// For long work such as loading: called again and again from inside of it, so that every 32 milliseconds or so the picture, the sound and
// the controllers go on.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A9940, main_idle, {
    constexpr uint32_t kStep = 32, kMainThread = 1;
    constexpr uint32_t kDepth = kMainRequests + 120, kLast = kMainRequests + 124;
    GuestFrame frame(ctx, base, 16);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    // Only the main thread, only once at a time, and not before it was switched on
    if (Load32(kThreadsRun) != 0 && TlsSlot(ctx, tls::kThreadIndex) != kMainThread)
        return now;
    // (kDepth: it is called from inside of itself. kLast: the time of the last call, 0 before it was switched on)
    if (Load32(kDepth) != 0 || Load32(kLast) == 0 || now - Load32(kLast) < kStep)
        return now;
    Store32(kDepth, 1);
    Store32(kLast, now);
    // Sounds and files
    Call(ctx, base, sound_start_waiting_ones);
    Call(ctx, base, async_tasks_update);
    // The network, so that the other consoles don't believe that this one is gone
    if (Load8(kNetworkIsReady + 1) == 0)
    {
        Call(ctx, base, network_read_messages_now);
        Call(ctx, base, network_services_update);
        Call(ctx, base, network_update);
    }
    // The picture, unless somebody else draws
    if (Load32(kChipUser) == 0)
        Call(ctx, base, loading_film_or_bar_draw);
    Call(ctx, base, sound_step_if_late);
    // A film that has come to its end
    if (Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0 && Load32(kMovieRuns + 324) != 0)
        Call(ctx, base, movie_end);
    Store32(kDepth, Load32(kDepth) - 1);
    return ctx.r3.u32;
})

// Draws one picture while the game loads: a film, or the bar that shows how much is left.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A9A68, loading_film_or_bar_draw, {
    constexpr uint32_t kHundred = 0x82022BA4, kFilm = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 36912);
    const bool isFilm = Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0;
    if (!isFilm && Load8(kLoadingProgress + 12) == 0)
        return ctx.r3.u32;
    const uint32_t drawing = Call(ctx, base, graphics_chip_take);
    Call(ctx, base, textures_set_sharpness);
    Call(ctx, base, distortion_target_begin);
    if (isFilm)
    {
        // The original turns a text into one with one byte for each letter here; the text is always empty
        const uint32_t text = frame.Address(0);
        Store8(text, 0);
        Call(ctx, base, whole_screen_draw, kFilm, text);
    }
    else
    {
        if (Load8(kLoadingPicture) == 0)
            Call(ctx, base, loading_picture_begin);  // prepares it
        // Only the thread that the graphics chip belongs to may draw it
        const uint32_t thread = TlsSlot(ctx, tls::kThreadIndex);
        if (Load32(kDeviceThread) == thread && Load32(kLoadingPicture + 8) == thread)
        {
            ctx.f1.f64 = Single(Single(Real(kOne) - Real(kLoadingProgress + 44)) * Real(kHundred));
            Call(ctx, base, loading_ring_update);
        }
        Call(ctx, base, loading_ring_draw_next);  // any thread
    }
    Call(ctx, base, pictures_wait_for_screen, Whole{0});
    Call(ctx, base, picture_finish);
    return Call(ctx, base, graphics_chip_release, drawing);
})

// Empties a place in a small store of buffers, and offers its memory to the others.
//   In:  r3 the store {.., +12 places of 20 bytes: when, +4 (byte) is it used, +5 (byte) is it asked for, +8 its memory, +12 how much, +16
//        the owner}; r4 which place; r5 is passed on
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821AFA48, buffer_place_free, {
    const uint32_t place = ctx.r3.u32 + 12 + ctx.r4.u32 * 20;
    Store32(place + 16, 0);
    Store8(place + 4, 0);
    return Call(ctx, base, work_step_give_back_memory);
})

// Takes a place in that store, and gets memory for it if it has none.
//   In:  r3 the store; r4 which place; r5 2: from the other end of the memory; r6 how much; r7 the owner
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821AFA68, buffer_place_take, {
    const uint32_t store = ctx.r3.u32, which = ctx.r4.u32, how = ctx.r5.u32, size = ctx.r6.u32, owner = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = store + 12 + which * 20;
    if (Load8(place + 4) == 0 || Load32(place + 8) == 0)
    {
        // Ask for it
        if (Load8(place + 5) == 0)
            Store8(place + 5, 1);
        Store32(place + 12, size);
        Store32(place, Load32(store + 8));
    }
    if (Load32(place + 8) == 0)
        how == 2 ? Call(ctx, base, work_step_get_memory, store, which) : Call(ctx, base, memory_step_begin, store, which);
    if (Load32(place + 8) == 0)
        return 0;
    // It isn't free any more: one bit for each place
    const uint32_t word = store + 132 + uint32_t(int32_t(which) >> 5) * 4;
    Store32(word, Load32(word) & ~ShiftBit(which & 31));
    Store32(place + 16, owner);
    Store8(place + 4, 1);
    Store8(place + 5, 0);
    return Load32(place + 8);
})

// Takes some bytes from the end of the network game's memory. If there isn't enough, makes its main part smaller first.
//   In:  r3 the network game's data; r4 how many bytes
//   Out: r3 = where they begin, or 0
// (name unconfirmed)
H3_REPLACE_INT(821B2D40, stream_memory_take, {
    const uint32_t stream = ctx.r3.u32, needed = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // {where it starts, +4 how much is used, +8 where the taken part begins, +12 how large that is}
    const uint32_t memory = stream + 0x30000 - 21316;
    const uint32_t main = stream + 0x30000 - 21268;  // the main part {how large a page is: 2 to the power of this, .., +8 its data, ..}
    const auto Free = [&] { return Load32(memory + 8) - Load32(memory + 4) - Load32(memory); };
    if (const uint32_t free = Free(); free < needed)
    {
        const uint32_t missing = needed - free, less = needed > missing ? missing : needed;
        const uint32_t pageShift = Load32(main), page = ShiftBit(pageShift), data = Load32(main + 8);
        const uint32_t pages = ShiftRight((page + less - 1) & (0 - page), pageShift);
        // What is in use must stay: up to the end of the last block
        uint32_t used = 0;
        if (Load32(data + 72) != kNone)
        {
            const uint32_t last = Load32(Load32(data + 112) + 68) + (Load32(data + 76) & 0xFFFF) * 24;
            used = Load32(last + 8) + Load32(last + 4);
        }
        const uint32_t wanted = Load32(data + 56) - pages;
        Call(ctx, base, block_store_resize, main, (wanted > used ? wanted : used) * page);
        if (Free() < needed)
            return 0;
    }
    const uint32_t begin = Load32(memory + 8) - needed;
    Store32(memory + 8, begin);
    Store32(memory + 12, Load32(memory + 12) + needed);
    return begin;
})

// Makes those parts of the network game's data new that somebody marked as old, and prepares sending all of it again.
//   In:  r3 the network game's data {.., +605 (byte) the lists are old, +606 the names are old, +607 all is old, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B3FD8, stream_make_new, {
    constexpr uint32_t kListsOld = 605, kNamesOld = 606, kAllOld = 607, kListSize = 4096, kStateSize = 2500;
    const uint32_t stream = ctx.r3.u32, far = stream + 0x30000;
    GuestFrame frame(ctx, base, 10752);
    // Is there anything to do?
    const bool isOld = Load8(stream + kListsOld) != 0 || Load8(stream + kNamesOld) != 0 || Load8(stream + kAllOld) != 0;
    // Make the lists new, and copy them to where they are sent from
    if (Load8(stream + kListsOld) != 0)
    {
        const uint32_t states = frame.Address(16), list = frame.Address(2528);
        Call(ctx, base, network_parts_unpack, stream, list, states);
        Call(ctx, base, memory_copy, far - 32108, list, kListSize);
        Call(ctx, base, memory_copy, far - 23916, states, kStateSize);
        Store8(stream + kListsOld, 0);
    }
    // The same for the names
    if (Load8(stream + kNamesOld) != 0)
    {
        const uint32_t names = frame.Address(6624);
        Call(ctx, base, data_store_list_header_parts, stream, names);
        Call(ctx, base, memory_copy, far - 28012, names, kListSize);
        Store8(stream + kNamesOld, 0);
    }
    // (nothing was old, so nothing has to be sent)
    if (!isOld)
        return ctx.r3.u32;
    // {.., +8 the main part, .., +108 what is sent, .., +304 two pieces of memory, .., +768 (bytes) start again, +769 all of it}
    const uint32_t sending = far - 21248, main = sending + 8, isChanged = frame.Address(0);
    Store8(isChanged, 0);
    Call(ctx, base, resource_cache_update, sending + 108, Load32(sending + 304), sending + 208, isChanged);
    if (const uint32_t memory = Load32(sending + 308); memory != 0)
        Call(ctx, base, cache_keep_needed, main, memory);
    // All of it when nothing was sent yet or something has changed; from the beginning in any case
    Store8(sending + 769, Load8(sending + 776) == 0 || Load8(isChanged) != 0 ? 1 : 0);
    Store8(sending + 768, 1);
    Store32(main + 80, kNone);
    Store32(main + 76, kNone);
    Store32(main + 72, Load32(main));
    Store8(main + 84, 0);
    return ctx.r3.u32;
})

// Tells the network game's data that there is no level any more.
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821B6EF0, stream_set_no_level, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t level = frame.Address(0);  // 32 bytes {(byte) 1: this counts, ..}
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(level + i, 0);
    Store8(level, 1);
    return Call(ctx, base, data_store_set_zones, Load32(kResourceStore + 8), kNone, 0u, level);
})
