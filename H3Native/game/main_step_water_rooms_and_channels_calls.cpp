// The step of the whole game that runs once for each picture; work with files that waits in a list, and loading parts of the map ahead;
// which parts of the level are active, and what lies in water; which sounds may play and how loud; pushing the parts of an object, and
// collision shapes that are scaled.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080320, input_update);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820808C8, controllers_update_input);
H3_GAME_FUNCTION(82081500, noted_events_write);
H3_GAME_FUNCTION(820815A8, list_count_entries);
H3_GAME_FUNCTION(82081638, lock_take_and_wait);
H3_GAME_FUNCTION(82081770, mutant_release);
H3_GAME_FUNCTION(82081AC8, level_load_ahead_step);
H3_GAME_FUNCTION(82081DC8, map_cache_files_update);
H3_GAME_FUNCTION(82084D28, loading_update);
H3_GAME_FUNCTION(82084FA8, background_work_finish_and_tell);
H3_GAME_FUNCTION(820850D0, resource_loader_update);
H3_GAME_FUNCTION(82088640, main_loop_wait_for_picture);
H3_GAME_FUNCTION(82088800, game_option_pair_value);
H3_GAME_FUNCTION(82088880, async_tasks_update);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(82088FA0, user_interface_update);
H3_GAME_FUNCTION(8208E388, video_update);
H3_GAME_FUNCTION(8208EB38, round_end_update_sound);
H3_GAME_FUNCTION(8208EFE8, network_read_messages_now);
H3_GAME_FUNCTION(8208F2B8, network_services_update);
H3_GAME_FUNCTION(820900C8, module_find);
H3_GAME_FUNCTION(82090108, module_find_section);
H3_GAME_FUNCTION(82096D90, network_game_update);
H3_GAME_FUNCTION(82098160, simulation_apply_before_game);
H3_GAME_FUNCTION(82098308, simulation_is_active);
H3_GAME_FUNCTION(820983E0, game_time_update);
H3_GAME_FUNCTION(82098900, players_read_actions);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820A3918, game_run_ticks);
H3_GAME_FUNCTION(820A4098, match_read_step);
H3_GAME_FUNCTION(820A6230, film_record_step);
H3_GAME_FUNCTION(820A6830, simulation_update_apply);
H3_GAME_FUNCTION(820B0858, definition_bit_pairs_fill);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D5478, players_get_visible_clusters);
H3_GAME_FUNCTION(820D59D8, cluster_bits_copy_from_level);
H3_GAME_FUNCTION(820D5B10, bit_vector_4096_or);
H3_GAME_FUNCTION(820D5C88, squad_actor_bits_get);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E2EC0, bodies_refresh_filter);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EC098, physics_body_part_add_velocity);
H3_GAME_FUNCTION(820F6988, physics_shapes_prepare);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FA928, cached_tag_resource_request);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82102B88, object_changes_flush);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(8211AAC8, record_end_both);
H3_GAME_FUNCTION(82122E40, network_update);
H3_GAME_FUNCTION(82126B38, game_time_update_effects);
H3_GAME_FUNCTION(8212A3A8, directors_update);
H3_GAME_FUNCTION(8212BCE0, observers_update);
H3_GAME_FUNCTION(8212C708, users_update_pages);
H3_GAME_FUNCTION(8212CC30, players_screen_bytes_update);
H3_GAME_FUNCTION(8212CDF0, chud_update);
H3_GAME_FUNCTION(821372C0, controllers_shake);
H3_GAME_FUNCTION(82137470, sound_update);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213D348, sound_get_volume_for_listener);
H3_GAME_FUNCTION(8213F858, saved_game_write_pending);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(82141EA0, crash_write_report);
H3_GAME_FUNCTION(8219E920, priority_list_insert);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F0C0, sha1_begin);
H3_GAME_FUNCTION(821A2C18, sound_step_if_late);
H3_GAME_FUNCTION(821A4EA8, sound_find_channel);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821A7848, sound_get_fade_part);
H3_GAME_FUNCTION(821A8A08, main_requests_handle);
H3_GAME_FUNCTION(821AF400, map_part_begin_reading);
H3_GAME_FUNCTION(821AFC20, work_step_give_back_memory);
H3_GAME_FUNCTION(821B21E0, sound_playback_load_parts);
H3_GAME_FUNCTION(821B24B0, map_parts_step);
H3_GAME_FUNCTION(821B3368, level_get_open_file);
H3_GAME_FUNCTION(821B3828, map_file_update_wanted);
H3_GAME_FUNCTION(821B44A0, packed_reader_make);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821B9248, scripted_visible_cluster_get);
H3_GAME_FUNCTION(821B9358, level_find_wanted_rooms);
H3_GAME_FUNCTION(821BA838, list_selected_index_get);
H3_GAME_FUNCTION(821C16B8, collision_model_prepare_shapes);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F6820, kind_set_number_if_allowed);
H3_GAME_FUNCTION(821F6888, sound_pitch_range_get_permutation_byte);
H3_GAME_FUNCTION(82211300, file_upload_step);
H3_GAME_FUNCTION(82211AB8, messages_update);
H3_GAME_FUNCTION(82217230, rumble_stop_all);
H3_GAME_FUNCTION(8221B940, packed_file_begin);
H3_GAME_FUNCTION(8221C388, joined_table_get_by_handle);
H3_GAME_FUNCTION(8221DFE0, page_lists_clear);
H3_GAME_FUNCTION(82251458, group_push_body);
H3_GAME_FUNCTION(82252550, group_note_touching);
H3_GAME_FUNCTION(8225DC48, object_find_body_of_node);
H3_GAME_FUNCTION(82262D90, physics_shape_make);
H3_GAME_FUNCTION(82262EB0, triangle_shape_initialize);
H3_GAME_FUNCTION(82292930, director_get_level_part);
H3_GAME_FUNCTION(823A5160, settings_save_changed);
H3_GAME_FUNCTION(823D5618, match_watcher_must_wait);
H3_GAME_FUNCTION(82474F30, first_person_camera_matrix_update);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E4F0, XeCryptShaInit);
H3_GAME_FUNCTION(8259E4F8, XeCryptShaUpdate);  // sha1_update(state, data, bytes)
H3_GAME_FUNCTION(8259E500, XeCryptShaFinal);  // sha1_end(state, digest out)
PPC_EXTERN_FUNC(sub_826206C8);  // hkMoppBvTreeShape__vf6
PPC_EXTERN_FUNC(sub_82620718);  // hkMoppBvTreeShape__vf10
PPC_EXTERN_FUNC(sub_826208A0);  // hkMoppBvTreeShape__vf3
H3_GAME_FUNCTION(8263B708, havok_body_wake);  // wakes a body of the physics
H3_GAME_FUNCTION(8264C0F8, havok_motion_get_mass);  // how heavy a body of the physics is
PPC_EXTERN_FUNC(sub_82677858);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Work with files: {how many there were, +4 the entries, 312 bytes each, .., +7808 the first one that waits}
    constexpr uint32_t kFileWork = 0x827CFF10, kFileWorkBytes = 312, kFirstWork = 7808, kNextWork = 308;
    constexpr uint32_t kFileWorkLock = 1;
    void LeaveFileWork(PPCContext& ctx, uint8_t* base)
    {
        h3::native::cseries::atomics::Add(base, kWorkLockDepth, -1);
        Call(ctx, base, mutant_release, Load32(kWorkLockHandle));
    }

    // A name's fingerprint (SHA-1) while it is made
    constexpr uint32_t kFingerprintBytes = 88;

    // Sounds that play {.., +4 bits, .., +12 what it is (its tag), +16 and +20 whose it is and the functions for it, .., +100 where it is,
    // .., +148 when it may go on, .., +164 and +165 which of its recordings, .., +176 its channel, or 0xFFFF}
    constexpr uint32_t kSoundBytes = 192, kChannelBytes = 36;

    // Which parts of the level are there: one bit for each
    constexpr uint32_t kMostParts = 16, kPartInfoBytes = 108;
    int32_t NextPart(uint32_t parts, int32_t after)
    {
        for (int32_t part = after + 1; part < 32; ++part)
        {
            if ((parts >> part & 1) != 0)
                return part;
        }
        return -1;
    }

    // Lists of bits: which rooms of each part of the level {16 parts, 8 words each}
    constexpr uint32_t kRoomListBytes = 512, kRoomBytesPerPart = 32;

    // Players are looked for by the numbers in their own slot: gives the first one that there is, or -1
    uint32_t FirstPlayer(const PPCContext& ctx)
    {
        constexpr uint32_t kMostPlayers = 4;
        const uint32_t numbers = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        for (uint32_t i = 0; i < kMostPlayers; ++i)
        {
            if (Load32(numbers + i * 4) != kNone)
                return i;
        }
        return kNone;
    }

    // Collision shapes that are scaled: what is asked for is brought to the size of the shape without scale. Two places, 16 bytes each
    void ScalePlaces(uint32_t to, uint32_t from, double scale)
    {
        float scaled[8];
        for (uint32_t i = 0; i < 8; ++i)
            scaled[i] = float(Real(from + i * 4) * scale);
        for (uint32_t i = 0; i < 8; ++i)
            StoreFloat(to + i * 4, scaled[i]);
    }
}

// Puts a piece of work with a file into the list of what waits, and gives it a number by which it is found again.
//   In:  r3 the entry {.., +4 its number}
//   Out: r3 = its number: which entry it is, and above that how many there were before
// (name unconfirmed)
H3_REPLACE_INT(8219EA00, file_work_enqueue, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, lock_take_and_wait, kFileWorkLock);
    Call(ctx, base, priority_list_insert, work);
    const uint32_t index = uint32_t(int32_t(work - (kFileWork + 4)) / int32_t(kFileWorkBytes));
    Store32(work + 4, Load32(kFileWork) << 8 | index);
    Store32(kFileWork, Load32(kFileWork) + 1);
    const uint32_t number = Load32(work + 4);
    LeaveFileWork(ctx, base);
    Call(ctx, base, signal_release, 0u);  // wakes the thread that does the work
    return number;
})

// Takes a piece of work out of the list of what waits.
//   In:  r3 the entry
// (name unconfirmed)
H3_REPLACE_INT(8219EAC8, file_work_remove, {
    const uint32_t work = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, lock_take_and_wait, kFileWorkLock);
    uint32_t before = kFileWork + kFirstWork;  // where the entry's address stands
    while (Load32(before) != work)
        before = Load32(before) + kNextWork;
    Store32(before, Load32(work + kNextWork));
    Store32(work + 4, kNone);
    LeaveFileWork(ctx, base);
    return ctx.r3.u32;
})

// Makes the fingerprint (SHA-1) of some data.
//   In:  r3 the data; r4 how many bytes; r5 1 if the game's own secret comes first; r6 where to put it, 20 bytes
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(8219F058, sha1_make, {
    const uint32_t data = ctx.r3.u32, bytes = ctx.r4.u32, usesSecret = ctx.r5.u32, to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t state = frame.Address(0);
    if (!True(Call(ctx, base, sha1_begin, state, kFingerprintBytes, usesSecret)))
        return 0;
    Call(ctx, base, XeCryptShaUpdate, state, data, bytes);
    Call(ctx, base, XeCryptShaFinal, state, to);
    return 1;
})

// Begins to make a fingerprint (SHA-1). The game's secret is a part of the program itself, and must have the right size.
//   In:  r3 the state; r5 1 if the secret comes first
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(8219F0C0, sha1_begin, {
    constexpr uint32_t kSecretName = 0x82001090, kSecretBytes = 312, kUsedBytes = 34;
    const uint32_t state = ctx.r3.u32, usesSecret = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t secretAt = frame.Address(0), bytesAt = frame.Address(4);
    Store32(secretAt, 0);
    Store32(bytesAt, 0);
    // The secret is a section of the program with a name of its own. If it isn't there or has another size, somebody has changed the program
    const uint32_t program = Call(ctx, base, module_find, 0u);
    if (program == 0 || Call(ctx, base, module_find_section, program, kSecretName, secretAt, bytesAt) == 0)
        return 0;
    const uint32_t secret = Load32(secretAt);
    if (secret == 0 || Load32(bytesAt) != kSecretBytes)
        return 0;
    // Only the first 34 bytes of the secret are used
    Call(ctx, base, XeCryptShaInit, state);
    if (True(usesSecret))
        Call(ctx, base, XeCryptShaUpdate, state, secret, kUsedBytes);
    return 1;
})

// Goes through all sounds that play: gives each one a channel once its recording is loaded, and stops those that can't be heard or loaded.
// (name unconfirmed)
H3_REPLACE_INT(821A4C08, sounds_update_channels, {
    constexpr uint32_t kRecordingBytes = 12;
    constexpr int32_t kLongestWait = 49;
    enum : uint32_t { kNoChannel = 7, kNeverLoads = 14, kFailed = 19 };  // why a sound stops
    GuestFrame frame(ctx, base, 112);
    const uint32_t failedAt = frame.Address(0), reasonAt = frame.Address(4);
    const auto Now = [] { return Load32(Load32(kSoundSystem) + 168); };
    const auto Stop = [&](uint32_t handle, uint32_t why) { Call(ctx, base, sound_stop, handle, why); };
    // The next one {which entry, and a number that changes when the entry is used again}
    const auto NextSound = [&](uint32_t handle) {
        const uint32_t sounds = Load32(kPlayedSounds), next = Call(ctx, base, data_next_index, sounds, (handle + 1) & 0xFFFF);
        return next == kNone ? kNone : uint32_t(Load16(Load32(sounds + 68) + Load32(sounds + 36) * next)) << 16 | next;
    };

    // The recording is loaded: which channel plays it?
    const auto PlayOnChannel = [&](uint32_t handle, uint32_t sound) {
        const uint32_t foundChannel = Call(ctx, base, sound_find_channel, handle, reasonAt);
        if (int16_t(foundChannel) == -1)
        {
            Stop(handle, kNoChannel);
            return;
        }
        const uint32_t channel = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(foundChannel))) * kChannelBytes;
        const uint32_t other = Load32(channel);
        if (other != handle && other != kNone)
        {
            // A less important sound has to stop
            Stop(other, Load32(reasonAt));
            Call(ctx, base, sound_channel_reset, foundChannel);
        }
        if (other != handle)
        {
            Store32(channel, handle);
            Store16(sound + 176, foundChannel);
            Store32(sound + 148, Now());
        }
        // Tell the one whose sound it is
        const uint32_t functions = Load32(sound + 20);
        if ((Load16(sound + 4) >> 5 & 1) == 0 && functions != 0 && Load32(functions + 4) != 0)
            CallIndirect(ctx, base, Load32(functions + 4), Load32(sound + 16), Load32(sound + 12), handle, sound + 100);
    };
    // It has waited for some time and still isn't loaded. Sounds of some classes may come late, the others stop
    const auto StopIfLate = [&](uint32_t handle, uint32_t sound) {
        const uint32_t tag = TagData(Load32(sound + 12));
        const auto Class = [&] { return Call(ctx, base, sound_class_get, uint32_t(Byte(tag + 2))); };
        const int32_t mayWait = (Load16(sound + 4) >> 4 & 1) != 0 ? 1 : Short(Class() + 14);
        if (mayWait != 0)
            return;
        // Take another recording next time
        const uint32_t which = uint32_t(Byte(sound + 164) + Short(tag + 6));
        const uint32_t recordings = Load32(Load32(kSoundTags) + 64) + which * kRecordingBytes;
        if ((Load16(Class() + 10) >> 5 & 1) == 0 && int16_t(Call(ctx, base, sound_pitch_range_get_permutation_byte, recordings, tag)) == -1)
            Call(ctx, base, kind_set_number_if_allowed, recordings, tag, uint32_t(Byte(sound + 165)));
        Stop(handle, kNeverLoads);
    };

    for (uint32_t handle = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone); handle != kNone; handle = NextSound(handle))
    {
        const uint32_t sound = Element(Load32(kPlayedSounds), handle, kSoundBytes);
        if (int32_t(Load32(sound + 148)) > int32_t(Now()))
            continue;  // it begins later
        Store8(failedAt, 0);
        if (True(Call(ctx, base, cached_tag_resource_request, sound, failedAt)))
            PlayOnChannel(handle, sound);
        else if (Load8(failedAt) != 0)
            Stop(handle, kFailed);
        else if (Load16(sound + 176) == 0xFFFF && int32_t(Now() - Load32(sound + 148)) > kLongestWait)
            StopIfLate(handle, sound);
    }
    return ctx.r3.u32;
})

// Works out how a channel plays its sound: how loud the sound itself and its echo are, and from which direction it comes.
//   In:  r3 the channel's number; r4 how loud it is so far, changed; r5 60 bytes for the result {bits, +4 the echo, +8 how loud (in
//        decibels), .., +20 a part of it, +24 how near, .., +32 the direction}
// (name unconfirmed)
H3_REPLACE_INT(821A6C60, sound_channel_make_levels, {
    enum : uint32_t { kIsSilent = 1, kIsBehindWall = 2 };  // bits in a channel, +10; those of the last time are at +11
    constexpr uint32_t kFull = 0x8203AA54, kSilent = 0x8203AA58, kFadeTicks = 0x820336F0, kFadeTicksBack = 0x82000944;
    constexpr uint32_t kDecibelsToPower = 0x820009BC, kSilence = 0xC2800000, kResultBytes = 60;  // -64
    constexpr int32_t kLongestFade = 1000;
    const uint32_t channel = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(ctx.r3.u32))) * kChannelBytes;
    const uint32_t loudness = ctx.r4.u32, result = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t copy = frame.Address(16);
    const uint32_t sound = Element(Load32(kPlayedSounds), Load32(channel), kSoundBytes);
    const auto Bits = [&] { return uint32_t(Load8(channel + 10)); };
    const auto Class = [&] { return Call(ctx, base, sound_class_get, uint32_t(Byte(TagData(Load32(sound + 12)) + 2))); };
    const uint32_t before = Bits();
    Store8(channel + 10, 0);
    Store8(channel + 11, before);

    // Where is it?
    const uint32_t kind = uint32_t(Byte(sound + 27) >> 4);
    if (kind == 1 || kind == 2)
    {
        // In the world
        Call(ctx, base, sound_get_volume_for_listener, uint32_t(Byte(sound + 169)), sound + 24, Load32(sound + 12), result + 24,
            result + 28, result + 32);
        if ((Load16(sound + 6) & 2) != 0)
            Store8(channel + 10, Bits() | kIsBehindWall);
        else
        {
            ctx.f1.f64 = Real(result + 24);
            const float decibels = std::bit_cast<float>(Call(ctx, base, gain_to_decibels));
            StoreFloat(loudness, Real(loudness) + double(decibels));
            Store8(channel + 10, Bits() | kIsSilent);
        }
        if ((Load16(sound + 24) >> 11 & 1) != 0)
            Store8(channel + 10, Bits() | kIsSilent);
    }
    else if (kind == 0)
    {
        // Nowhere: it is only heard
        Store8(channel + 10, Bits() | kIsSilent);
        StoreFloat(result + 24, (Load8(sound + 24) & 1) != 0 ? Real(kZero) : Real(kOne));
        Copy(result + 32, kZeroVector, 12);
    }
    StoreFloat(result + 20, (Bits() & kIsSilent) != 0 ? Real(kZero) : Real(kOne));

    const uint32_t now = Load32(Load32(kSoundSystem) + 168), startAt = channel + 20;
    uint32_t echo = 0;
    if (Load8(channel + 11) == 0)
    {
        // The first time: no fade
        Store32(startAt, 0);
        Store32(result + 8, Load32((Bits() & kIsSilent) != 0 ? kFull : kSilent));
        echo = Load32((Bits() & kIsBehindWall) != 0 ? kFull : kSilent);
    }
    else
    {
        if (Load8(channel + 11) != Bits())
        {
            // Something is different now: a fade begins
            const int32_t left = int32_t(uint32_t(kLongestFade) - Load32(startAt) - now);
            Store32(startAt, now - uint32_t(std::min(std::max(left, 0), kLongestFade)));
        }
        uint32_t rising = 0, falling = kSilence;  // both are fractions
        if (int32_t(Load32(startAt)) > 0)
        {
            const auto Fade = [&](uint32_t ticks) {
                const int32_t passed = int32_t(now - Load32(startAt));
                ctx.f1.f64 = Single(double(passed));
                ctx.f2.f64 = Real(ticks);
                return Call(ctx, base, sound_get_fade_part);
            };
            if (int32_t(now - Load32(startAt)) > kLongestFade)
                Store32(startAt, 0);
            else
            {
                rising = Fade(kFadeTicks);
                falling = Fade(kFadeTicksBack);
            }
        }
        ctx.r3.u64 = falling;  // what the original leaves there; nobody uses it
        const auto Part = [&](uint32_t bit) { return (Bits() & bit) != 0 ? rising : falling; };
        ctx.f1.f64 = Single(double(std::bit_cast<float>(Part(kIsBehindWall))) * Real(kDecibelsToPower));
        Call(ctx, base, game_exp);
        StoreFloat(result + 20, ctx.f1.f64);
        Store8(channel + 11, Bits());
        Store32(result + 8, Part(kIsSilent));
        echo = Part(kIsBehindWall);
    }
    Store32(result + 4, echo);
    Store32(result + 12, 0);
    Store32(result + 16, 0);
    Store32(result, Bits());
    if ((Load16(sound + 24) >> 11 & 1) != 0)
        StoreFloat(result + 8, Real(Class() + 48) + Real(result + 8));

    // The one whose sound it is may change all that
    const uint32_t functions = Load32(sound + 20);
    if ((Load16(sound + 4) >> 5 & 1) == 0 && functions != 0 && Load32(functions + 12) != 0)
    {
        Call(ctx, base, memory_copy, copy, result, kResultBytes);
        if (True(CallIndirect(ctx, base, Load32(functions + 12), Load32(sound + 16), Load32(sound + 12), sound + 100, copy)))
            Call(ctx, base, memory_copy, result, copy, kResultBytes);
    }
    return ctx.r3.u32;
})

// The step of the whole game for one picture: controllers, files, network, then as many ticks of the world as time has passed, players'
// views and sounds. It also notes what kind of step it was, for the thread that draws.
// (name unconfirmed)
H3_REPLACE_INT(821A8ED8, main_loop_step, {
    // What kind of step it was: bits in the step's own state {bits, +4 and +8 how long, with and without breaks, +12 seconds, +16 ticks}
    enum : uint32_t { kHasTicks = 1, kIsStopped = 2, kStands = 4, kIsOther = 8, kIsLoading = 0x20, kIsFrozen = 0x40, kIsFast = 0x80,
                      kIsUnready = 0x100, kIsFilm = 0x400, kIsLong = 0x800 };
    constexpr uint32_t kSlowest = 0x8203AA44, kFastest = 0x8203AA48;
    constexpr uint32_t kSaveFunction = 0x82198870, kSaveBytes = 288;
    constexpr uint32_t kMostListeners = 6;
    constexpr uint32_t kInvitationTicks = 5000;
    constexpr uint32_t kHudBytes = 10368, kMostUsers = 4;
    GuestFrame frame(ctx, base, 5712);
    const uint32_t secondsAt = frame.Address(0), ticksAt = frame.Address(4), timeAt = frame.Address(8), textAt = frame.Address(16);
    const uint32_t saved = frame.Address(32), settings = frame.Address(320);
    const auto StepBits = [&](uint32_t bits) {
        const uint32_t step = TlsSlot(ctx, tls::kGameStateTiming);
        Store32(step, Load32(step) | bits);
    };
    const auto SetBit = [](uint32_t step, uint32_t bit, bool on) { Store32(step, on ? Load32(step) | bit : Load32(step) & ~bit); };
    const auto Run = [&](PPCFunc* function, double time) {
        ctx.f1.f64 = time;
        Call(ctx, base, *function);
    };
    Call(ctx, base, input_update);
    Call(ctx, base, controllers_update_input);
    Call(ctx, base, noted_events_write);
    Call(ctx, base, list_count_entries);

    // Settings that are written into a file by another thread
    if (Load32(kGameWasSaved + 4) != kNone)
    {
        const uint32_t isDone = Load32(kGameWasSaved + 8);
        h3::native::cseries::atomics::Barrier();
        if (isDone != 0)
            Store32(kGameWasSaved + 4, kNone);
    }
    else if (Load8(kGameWasSaved) != 0)
    {
        Call(ctx, base, memory_fill, saved, 0u, kSaveBytes);
        const uint32_t work = Call(ctx, base, file_work_add, 5u, saved, 0u, kSaveFunction, kGameWasSaved + 8, 1u);
        Store32(kGameWasSaved + 4, work);
        if (work != kNone)
            Store8(kGameWasSaved, 0);
    }

    // Files of levels: the next one is loaded ahead. Then whoever has asked to be called in each step
    Call(ctx, base, level_load_ahead_step);
    Call(ctx, base, map_cache_files_update);
    for (uint32_t i = 0; i < kMostListeners; ++i)
    {
        // {.., +12 six times an object with functions and what it is given, +60 one bit for each that is there}
        if ((Load32(kMainStore + 60 + (i >> 5) * 4) >> (i & 31) & 1) == 0)
            continue;
        const uint32_t listener = Load32(kMainStore + 12 + i * 8), what = Load32(kMainStore + 16 + i * 8);
        CallMethod(ctx, base, listener, 4, what);
    }
    // Do what the game was asked for since the last step: load, save, change the level ..
    Call(ctx, base, main_requests_handle);
    Call(ctx, base, map_parts_step, Load32(kResourceStore + 8));

    const double zero = Real(kZero);
    if (Load8(kNeverFreezes) == 0)
    {
        // How long the last picture took
        StoreFloat(secondsAt, zero);
        Store32(ticksAt, 0);
        Call(ctx, base, main_loop_wait_for_picture);
        const double passed = ctx.f1.f64;
        Call(ctx, base, async_tasks_update);
        Store32(timeAt, Call(ctx, base, resource_loader_hold_for_thread));
        const bool isFrozen = Load8(kNeverFreezes) != 0;
        const double time = isFrozen ? zero : passed;
        const uint32_t step = TlsSlot(ctx, tls::kGameStateTiming);
        StoreFloat(step + 4, passed + Real(step + 4));
        StoreFloat(step + 8, time + Real(step + 8));
        SetBit(step, kIsFrozen, isFrozen);
        Run(&user_interface_update, passed);

        // Invitations that nobody answered go away after some seconds
        const uint32_t now = Load32(kMenuTime);
        h3::native::cseries::atomics::Barrier();
        for (uint32_t i = 0; i < 5; ++i)
        {
            const uint32_t invitation = kNetworkHelper + 7980 + i * 12;
            if ((Load16(invitation) & 1) == 0 || now - Load32(invitation + 8) < kInvitationTicks)
                continue;
            for (uint32_t at = 0; at < 12; at += 4)
                Store32(invitation + at, 0);
        }
        Call(ctx, base, video_update);
        if (const uint32_t session = Load32(kNetworkHelper))
            Call(ctx, base, file_upload_step, session);
        // Messages on the screen, the sound at the end of a round, and the network
        Call(ctx, base, messages_update);
        Call(ctx, base, round_end_update_sound);
        Call(ctx, base, network_read_messages_now);
        Call(ctx, base, network_services_update);
        Call(ctx, base, network_game_update);
        if (True(Call(ctx, base, simulation_is_active)))
        {
            // A game runs: how many ticks of it are due? The answer is 0 while it doesn't go on at all, as in a break
            ctx.f1.f64 = time;
            const bool isCounted = True(Call(ctx, base, game_time_update, 0u, secondsAt, ticksAt));
            SetBit(step, kStands, !isCounted);
            const double seconds = Real(secondsAt);
            const uint32_t ticks = Load32(ticksAt);
            StoreFloat(step + 12, seconds + Real(step + 12));
            const uint32_t allTicks = ticks + Load32(step + 16);
            Store32(step + 16, allTicks);
            SetBit(step, kHasTicks, allTicks != 0);
            ctx.f2.f64 = seconds;
            Run(&players_read_actions, time);
            Call(ctx, base, game_run_ticks, ticks, secondsAt);
            Call(ctx, base, network_update);
            Run(&game_time_update_effects, Real(secondsAt));
            // Cameras, menus, and then what each player's display shows
            Run(&directors_update, time);
            Run(&observers_update, time);
            Run(&users_update_pages, time);
            if (Load32(kDisplaySettings) != 0)
            {
                // What each player's display shows
                Call(ctx, base, players_screen_bytes_update, TlsSlot(ctx, tls::kChudGlobalData));
                for (uint32_t player = FirstPlayer(ctx); player != kNone; player = Call(ctx, base, user_next_with_player, player))
                {
                    ctx.f1.f64 = time;
                    Call(ctx, base, chud_update, TlsSlot(ctx, tls::kChudUserData) + player * kHudBytes, player);
                }
            }
            Run(&controllers_shake, time);
            Run(&settings_save_changed, time);
            for (uint32_t user = 0; user < kMostUsers; ++user)
                Call(ctx, base, first_person_camera_matrix_update, user);
        }
        else
        {
            if (Load8(kSimulation) != 0 && True(Call(ctx, base, game_in_progress))
                && True(Call(ctx, base, match_watcher_must_wait, Load32(kSimulation + 24))))
            {
                // The program was started for one certain map
                Store16(settings + 4, 0);
                Store16(textAt, 0);
                Call(ctx, base, match_read_step, 0u, settings, textAt);
                Call(ctx, base, film_record_step, settings);
                Store8(TlsSlot(ctx, tls::kDamageGlobals) + 2060, 1);
                Call(ctx, base, simulation_update_apply, settings);
                Call(ctx, base, object_changes_flush);
                Call(ctx, base, simulation_apply_before_game, settings, textAt);
                Call(ctx, base, record_end_both, settings);
            }
            Call(ctx, base, network_update);
            Call(ctx, base, rumble_stop_all);
            StepBits(kIsLoading);
        }
        // Sounds: always, or only when it is time
        if (Load8(kNeverFreezes) != 0)
            Call(ctx, base, sound_step_if_late);
        else
            Call(ctx, base, sound_update);
        Call(ctx, base, thread_scratch_release, timeAt);
    }
    else
        StepBits(kIsStopped);

    // What the thread that draws has to know
    if (True(Call(ctx, base, game_time_paused)))
        StepBits(kIsOther);
    const uint32_t gameTime = TlsSlot(ctx, kGameTime);
    if (gameTime != 0 && Load8(gameTime) != 0 && !(std::fabs(Single(Real(gameTime + 16) - Real(kOne))) < Real(kAlmostNothing)))
        StepBits(kIsFast);
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0 && True(Call(ctx, base, game_is_playback)) &&
        !True(Call(ctx, base, game_is_playback_not_3)))
        StepBits(kIsFilm);
    const uint32_t step = TlsSlot(ctx, tls::kGameStateTiming);
    const double length = Real(step + 8);
    if (!(length < Real(kSlowest)))
        Store32(step, Load32(step) | kIsLong);
    else if (True(Call(ctx, base, game_in_progress)) && True(Call(ctx, base, game_is_playback)) && length > zero
        && length < Real(kFastest) && (Load32(step) & (kIsUnready | 0x200 | kHasTicks)) == 0) Store32(step,
        0);  // a film's picture between two ticks: nothing is new
    const bool isReady = True(Call(ctx, base, game_option_pair_value));
    SetBit(step, kIsUnready, !isReady);
    Call(ctx, base, saved_game_write_pending);
    Call(ctx, base, crash_write_report);
    return ctx.r3.u32;
})

// Begins to read a part of the map: makes the thing that unpacks it, if it is packed, and gives the work to the thread for files.
//   In:  r3 the work {its number, .., +8 the result, +12 1 when done, +16 r9, .., +28 what unpacks it, +32 and +36 its memory};
//        r4 the store for parts; r5, r6 and r7 the file, the map's list, and the part; r8 how important it is; r9 where to note it
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(821AF400, map_part_begin_reading, {
    constexpr uint32_t kPlainType = 0x8203BBBC, kIsRead = 2, kReadWork = 4;
    const uint32_t work = ctx.r3.u32, store = ctx.r4.u32, file = ctx.r5.u32, list = ctx.r6.u32, part = ctx.r7.u32;
    const uint32_t importance = ctx.r8.u32, noted = ctx.r9.u32;
    GuestFrame frame(ctx, base, 128);
    Store32(work + 16, noted);
    const uint32_t packed = Load32(part + 28);
    Store32(work + 24, packed);
    uint32_t unpacker = 0;
    if (packed == kNone)
    {
        // Not packed
        unpacker = (store + 555) & ~3u;
        if (unpacker != 0)
        {
            Store32(unpacker + 4, 0);
            Store32(unpacker, kPlainType);
            Store32(unpacker + 8, 0);
            Store32(unpacker + 12, 0);
        }
        Store32(store + 568, unpacker);
    }
    else if ((packed & 0x80000000) == 0)
    {
        // By one of the game's own ways
        const uint32_t way = Load32(store + (packed + 1) * 4);
        unpacker = CallMethod(ctx, base, way, 4);
    }
    else
        unpacker = Call(ctx, base, packed_reader_make, store + 524, Load32(store + 520) + (packed << 4));
    // Where the part goes, how large that memory is, and that nothing is done yet
    Store32(work + 28, unpacker);
    const uint32_t memory = Load32(store + 572);
    Store8(store + 580, 1);
    Store32(work + 32, memory);
    const uint32_t memoryBytes = Load32(store + 576);
    Store8(work + 20, 0);
    Store8(work + 4, 0);
    Store32(work + 36, memoryBytes);
    h3::native::cseries::atomics::Barrier();
    h3::native::cseries::atomics::Exchange(base, work + 12, 0);

    // What the thread shall read, and where it says that it is done
    const uint32_t fingerprint = Load8(part + 32) != 0 ? part + 33 : 0;
    const uint32_t from = Load32(file + 20) + Load32(list + 8) + Load32(part + 16);
    const Whole sizes{uint64_t(Load32(part)) << 32 | Load32(part + 24)};
    Store32(frame.Address(28), work + 8);
    Store32(frame.Address(20), importance);
    Store32(frame.Address(12), work + 12);
    Store32(frame.Address(4), work + 20);
    const uint32_t number = Call(ctx, base, packed_file_begin, kReadWork, Load32(file + 8), from, Load32(part + 20), fingerprint,
                                 Whole{Load64(work + 32)}, Load32(work + 28), sizes);
    // It begins: whoever waits sees state 2. If it can't begin, it is over at once
    Store32(work, number);
    if (number != kNone)
    {
        const uint32_t to = Load32(work + 16);
        h3::native::cseries::atomics::Barrier();
        h3::native::cseries::atomics::Exchange(base, to + 24, kIsRead);
    }
    else
        Call(ctx, base, background_work_finish_and_tell, work, store);
    return Load32(work) != kNone ? 1 : 0;
})

// The step of the store for parts of the map: goes on with what is read, closes files that nobody uses, and counts what was asked for.
//   In:  r3 the store
// (name unconfirmed)
H3_REPLACE_INT(821B24B0, map_parts_step, {
    constexpr uint32_t kFileWaits = 0xBE044, kFileTime = 0xBE048, kFileTicks = 5000;  // in a file: 4 bytes, and when one was used
    constexpr uint32_t kSteps = 570764, kMostSteps = 6, kStepBytes = 20;
    const uint32_t store = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load32(store + 40) != kNone)
    {
        Call(ctx, base, loading_update, store);
        Call(ctx, base, resource_loader_update, store + 175360);
        const uint32_t file = Load32(store + 616);
        if (file != 0 && Load32(file + kFileWaits) != 0)
        {
            if (Call(ctx, base, system_milliseconds) - Load32(file + kFileTime) >= kFileTicks)
            {
                Store32(file + kFileTime, Call(ctx, base, system_milliseconds));
                Call(ctx, base, page_lists_clear, file);
            }
        }
        Call(ctx, base, sound_playback_load_parts, store);
        Call(ctx, base, map_file_update_wanted, store);
    }

    // Memory that was lent for a few steps {.., +4 1 if there is any, +8 which step it is, then six times: .., +4 since which step, +8 and
    // +9 bits, .., +12 who uses it}
    const uint32_t lent = store + kSteps;
    if (Load8(lent + 4) != 0)
    {
        for (uint32_t i = 0; i < kMostSteps; ++i)
        {
            const uint32_t piece = lent + 8 + i * kStepBytes;
            if (Load32(piece + 12) == 0 || Load8(piece + 8) != 0)
                continue;
            if (Load8(piece + 9) == 0 || Load32(lent + 8) - Load32(piece + 4) > 2)
                Call(ctx, base, work_step_give_back_memory, lent, i, Load32(piece + 12));
        }
    }
    Store32(lent + 8, Load32(lent + 8) + 1);

    // How much of the map's largest list is used, if more was asked for than was there
    const auto Sum = [](uint32_t at) { return Load32(at) + Load32(at + 4); };
    const uint32_t asked = store + 175316, given = store + 175324, all = store + 175332;
    if (Sum(asked) <= Sum(given) || Load32(all) <= Sum(given))
        return ctx.r3.u32;
    // {how the number is shifted, +4 an object with functions, +8 where the numbers go, .., +16 the number}
    const uint32_t counter = store + 175372, object = Load32(counter + 4);
    CallMethod(ctx, base, object, 12, counter + 12);
    const uint32_t numbers = Load32(counter + 8), used = ShiftRight(Load32(counter + 16), Load32(counter));
    Store32(numbers + 56, used);
    uint32_t entries = kNone;
    if (used != 0 && Load32(numbers + 112) != 0)
    {
        const uint32_t size = Load32(Load32(numbers + 112) + 32);
        entries = (size != 0 ? used / size : 0) << 3;
    }
    Store32(numbers + 64, entries);
    return ctx.r3.u32;
})

// Asks for a part of the map to be read, if nothing is read now and there is something to unpack it with.
//   In:  r3 the store for parts; r4 the part {.., +8 which one, .., +28 how it is packed}; r5 how important it is; r6 where to note it
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(821B2FC8, map_part_ask, {
    constexpr uint32_t kReading = 570708, kIsClosing = 570704, kUnpackers = 570124, kPartList = 175288;
    const uint32_t store = ctx.r3.u32, part = ctx.r4.u32, importance = ctx.r5.u32, noted = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t unpackers = store + kUnpackers;
    if (Load32(store + kReading) == kNone && Load8(store + kIsClosing) == 0)
    {
        // Is what unpacks it free?
        const uint32_t packed = Load32(part + 28);
        bool isFree = false;
        if (packed == kNone)
            isFree = Load32(unpackers + 568) == 0;
        else if ((packed & 0x80000000) != 0)
            isFree = Load32(unpackers + 548) == 0;
        else
        {
            const uint32_t way = Load32(unpackers + (packed + 1) * 4);
            isFree = True(CallMethod(ctx, base, way, 0));
        }
        if (isFree)
        {
            const uint32_t info = Call(ctx, base, joined_table_get_by_handle, Load32(store + kPartList), Whole{Load64(part + 8)});
            const uint32_t file = Call(ctx, base, level_get_open_file, store - 16, uint32_t(Short(info + 4)));
            return Call(ctx, base, map_part_begin_reading, store + kReading, unpackers, file, info, part, importance, noted);
        }
    }
    return Load8(frame.Address(0));  // whatever is on the stack, as in the original
})

// Finds the rooms that must be active or drawn: around the players, or around the camera of a scene; and those that a script wants.
//   In:  r3 512 bytes for the rooms, one bit each; r4 which kind of nearness is meant
// (name unconfirmed)
H3_REPLACE_INT(821B9358, level_find_wanted_rooms, {
    constexpr uint32_t kCameraBytes = 968, kMainMenu = 3, kHasOtherView = 65080;
    constexpr uint32_t kZoneSetBytes = 36, kZoneBytes = 44;
    const uint32_t rooms = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 736);
    const uint32_t map = frame.Address(16), others = frame.Address(144);
    // Begin with everything 0
    Call(ctx, base, memory_fill, rooms, 0u, kRoomListBytes);
    const uint32_t game = TlsSlot(ctx, kGame);
    uint32_t zoneSet = Load32(kZoneSet), scenarioTag = Load32(kScenarioTagNumber);
    // A place: {which part of the level, which room}, 8 bits each; 255 = nowhere
    const auto IsSomewhere = [](uint32_t place) { return (place >> 8 & 0xFF) != 0xFF; };
    const auto FindRooms = [&](uint32_t place, uint32_t to) {
        Call(ctx, base, definition_bit_pairs_fill, scenarioTag, map, zoneSet, place, 0u);
        Call(ctx, base, cluster_bits_copy_from_level, to, map);
    };
    // The players say which rooms are needed. In the main menu there is only a camera
    if (Load32(game + 16) != kMainMenu)
        Call(ctx, base, players_get_visible_clusters, rooms, kind);
    else if (const uint32_t player = FirstPlayer(ctx); player != kNone)
    {
        const uint32_t place = Load16(TlsSlot(ctx, tls::kObservers) + player * kCameraBytes + 272 + 12);
        if (IsSomewhere(place))
            FindRooms(place, rooms);
    }
    if (Load8(game + kHasOtherView) != 0)
    {
        uint32_t place = kNone;
        if (Load8(TlsSlot(ctx, tls::kDirectorScripting)) != 0)
        {
            place = Call(ctx, base, director_get_level_part);
            scenarioTag = Load32(kScenarioTagNumber);
            zoneSet = Load32(kZoneSet);
        }
        if (IsSomewhere(place))
        {
            FindRooms(place, others);
            Call(ctx, base, bit_vector_4096_or, rooms, others, rooms);
        }
    }
    // Only parts of the level that are there, unless they never belong to this place
    const uint32_t level = Load32(kScenario), active = Load32(kActiveParts);
    const uint32_t zone = Load32(Load32(level + 88) + zoneSet * kZoneSetBytes + 4);
    const uint32_t wanted = Load32(Load32(level + 64) + zone * kZoneBytes);
    for (uint32_t part = 0; part < kMostParts; ++part)
    {
        if ((wanted >> part & 1) == 0 || (active >> part & 1) != 0)
            continue;
        for (uint32_t at = 0; at < kRoomBytesPerPart; at += 4)
            Store32(rooms + part * kRoomBytesPerPart + at, 0);
    }
    return ctx.r3.u32;
})

// Finds out again which rooms are active, and tells every part of the game for which something has changed.
// (name unconfirmed)
H3_REPLACE_INT(821B9548, level_update_active_rooms, {
    // Three lists of rooms in the game's state, and which kind of nearness the first two mean
    constexpr uint32_t kNear = 63544, kVisible = 64056, kActive = 64568;
    // What the parts of the game want to know {.., +28 when rooms are near or visible, +32 when they are active}
    constexpr uint32_t kSystems = 0x820397F0, kSystemCount = 92, kSystemBytes = 48;
    GuestFrame frame(ctx, base, 2336);
    const uint32_t characters = frame.Address(16), map = frame.Address(48), nearBefore = frame.Address(176);
    const uint32_t activeBefore = frame.Address(688), visibleBefore = frame.Address(1200), others = frame.Address(1712);
    const auto Game = [&] { return TlsSlot(ctx, kGame); };
    const uint32_t game = Game();
    Call(ctx, base, memory_copy, activeBefore, game + kActive, kRoomListBytes);
    Call(ctx, base, memory_copy, nearBefore, game + kNear, kRoomListBytes);
    Call(ctx, base, memory_copy, visibleBefore, game + kVisible, kRoomListBytes);
    Call(ctx, base, level_find_wanted_rooms, game + kNear, 0u);
    Call(ctx, base, level_find_wanted_rooms, Game() + kVisible, 1u);

    // Active is what is near, and where characters of the computer are
    const uint32_t parts = Load32(kActiveParts), state = Game();
    for (int32_t part = NextPart(parts, -1); part != -1; part = NextPart(parts, part))
    {
        const uint32_t info = Load32(Load32(kScenario) + 24) + uint32_t(part) * kPartInfoBytes, tag = TagData(Load32(info + 12));
        const uint32_t from = state + kNear + uint32_t(part) * kRoomBytesPerPart, to = state + kActive + uint32_t(part) * kRoomBytesPerPart;
        if (True(Call(ctx, base, squad_actor_bits_get, uint32_t(part), characters, Load32(tag + 180))))
        {
            for (int32_t i = (int32_t(Load32(tag + 180) + 31) >> 5) - 1; i >= 0; --i)
                Store32(to + uint32_t(i) * 4, Load32(from + uint32_t(i) * 4) | Load32(characters + uint32_t(i) * 4));
        }
        else
            Copy(to, from, kRoomBytesPerPart);
    }
    // And what a script wants
    const uint32_t place = Call(ctx, base, scripted_visible_cluster_get);
    if ((place >> 8 & 0xFF) != 0xFF)
    {
        Call(ctx, base, definition_bit_pairs_fill, Load32(kScenarioTagNumber), map, Load32(kZoneSet), place, 0u);
        Call(ctx, base, cluster_bits_copy_from_level, others, map);
        Call(ctx, base, bit_vector_4096_or, Game() + kActive, others, Game() + kActive);
    }

    // Tell the others
    const auto Changed = [&](uint32_t before, uint32_t list) {
        const uint32_t now = Game() + list;
        for (uint32_t i = 0; i < kRoomListBytes; i += 4)
        {
            if (Load32(before + i) != Load32(now + i))
                return true;
        }
        return false;
    };
    const auto TellAll = [&](uint32_t which, uint32_t before, uint32_t list, uint32_t kind) {
        for (uint32_t i = 0; i < kSystemCount; ++i)
        {
            if (const uint32_t function = Load32(kSystems + i * kSystemBytes + which))
                CallIndirect(ctx, base, function, before, Game() + list, kind);
        }
    };
    if (Changed(nearBefore, kNear))
        TellAll(28, nearBefore, kNear, 0);
    if (Changed(visibleBefore, kVisible))
        TellAll(28, visibleBefore, kVisible, 1);
    if (Changed(activeBefore, kActive))
        TellAll(32, activeBefore, kActive, 1);
    return ctx.r3.u32;
})

// Is a ball in water? Goes through the bodies of water of all parts of the level that are there.
//   In:  r3 1 if a ball without size is treated like others; r4 the ball's center; f1 how large it is; r6 80 bytes for the result {how
//        deep, +4 the surface, 4 fractions, +20 the side of the water that is nearest, 4 fractions, +36 which way it flows, +48 how much of
//        the ball is in it, +52 the part of the level, +56 which water, +60 what the water is made of}
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(821B9F00, water_find_at, {
    constexpr uint32_t kSmall = 0x8203AA78, kNoFlow = kZeroVector, kUp = 0x8203AAE4, kDeepest = 0x820242D8;  // 0.001, .., 2
    constexpr uint32_t kWaterMaterial = 1344, kWaterBytes = 44, kPlaneBytes = 16;
    constexpr uint32_t kFlowPart = 0x82000AD0;  // 0.63661975
    constexpr uint32_t kOwnMemory = 0x80000000, kRoomOnStack = 1024, kMemoryKind = 21;
    const uint32_t usesSize = ctx.r3.u32, point = ctx.r4.u32, result = ctx.r6.u32;
    const double radius = ctx.f1.f64, zero = Real(kZero), one = Real(kOne), small = Real(kSmall);
    const uint32_t usesSizeAt = ctx.r1.u32 + 23;  // in the caller's part of the stack
    GuestFrame frame(ctx, base, 4352);
    const uint32_t surface = frame.Address(0), ball = frame.Address(32), list = frame.Address(48), place = frame.Address(16);
    Store8(usesSizeAt, usesSize);
    Store32(result + 52, kNone);
    Store32(result + 56, kNone);
    Copy(result + 36, kNoFlow, 12);
    StoreFloat(result + 48, zero);
    Copy(result + 20, kUp, 12);
    StoreFloat(result + 32, zero);
    bool isFound = false;
    // What the level says about one of its parts, and the waters in it
    const auto WatersOf = [](uint32_t part) {
        const uint32_t tagIndex = Load32(Load32(Load32(kScenario) + 24) + part * kPartInfoBytes + 28);
        return tagIndex != kNone ? TagData(tagIndex) : 0;
    };
    // How far a place is above a plane {the direction away from it, +12 how far it is from the middle of the world}
    const auto Above = [&](uint32_t plane) {
        const double along = Single(std::fma(Real(point), Real(plane), Single(Real(point + 4) * Real(plane + 4))));
        return Single(Single(std::fma(Real(point + 8), Real(plane + 8), along)) - Real(plane + 12));
    };

    // Is the point under all planes of this water?
    const auto HoldsPoint = [&](uint32_t water) {
        for (int32_t k = 0; k < int32_t(Load32(water + 20)); ++k)
        {
            const uint32_t plane = Load32(water + 24) + uint32_t(k) * kPlaneBytes;
            const double along = Single(std::fma(Real(plane + 8), Real(point + 8), Single(Real(plane + 4) * Real(point + 4))));
            if (Single(Single(std::fma(Real(plane), Real(point), along)) - Real(plane + 12)) > zero)
                return false;
        }
        return true;
    };
    // Which part of the ball is under a surface that lies this far above its middle? 0 to 1
    const auto ShareUnder = [&](double under) {
        if (!(radius > small))
            return one;
        const double share = Single(Single(Single(under / radius) + one) * Real(kHalf));
        return !(share > zero) ? zero : share < one ? share : one;
    };
    // Is the ball in this water? Notes it in the result if more of the ball is in this one than in the last
    const auto LookAtWater = [&](uint32_t part, uint32_t waters, uint32_t index) {
        const uint32_t water = Load32(waters + 56) + index * kWaterBytes;
        const int32_t planes = int32_t(Load32(water + 20));
        double covered = one, depth = Real(kDeepest);
        int32_t nearest = -1;
        bool hasSurface = false, isOutside = false;
        for (int32_t k = 0; k < planes; ++k)
        {
            const uint32_t plane = Load32(water + 24) + uint32_t(k) * kPlaneBytes;
            const double above = Above(plane);
            if (above > radius)
            {
                isOutside = true;
                break;
            }
            const double up = Real(plane + 8);
            if (!(up > small))
                continue;  // this side doesn't look up
            // How far up it is to the surface, and which part of the ball is under it
            const double slope = Single(std::fma(Single(Real(plane) + Real(plane + 4)), zero, up));
            const double under = slope == zero ? zero : -Single(above / slope), share = ShareUnder(under);
            if (!(share > covered))
            {
                covered = share;
                nearest = k;
            }
            if (!(under < zero) && under < depth)
            {
                depth = under;
                hasSurface = true;
                Copy(surface, plane, kPlaneBytes);
            }
        }
        if (!hasSurface)
        {
            StoreFloat(surface + 12, zero);
            depth = zero;
            Copy(surface, kUp, 12);
        }
        if (isOutside || nearest == -1 || (Load32(result + 56) != kNone && !(covered > Real(result + 48))))
            return;
        const uint32_t side = Load32(water + 24) + uint32_t(nearest) * kPlaneBytes;
        Store32(result + 56, index);
        StoreFloat(result + 48, covered);
        StoreFloat(result, depth - radius);
        Store32(result + 52, part);
        isFound = true;
        Copy(result + 4, surface, kPlaneBytes);
        Copy(result + 20, side, kPlaneBytes);
        Store16(result + 60, Load16(Load32(kGameGlobalsTag) + kWaterMaterial));
    };

    for (int32_t part = NextPart(Load32(kActiveParts), -1); part != -1; part = NextPart(Load32(kActiveParts), part))
    {
        const uint32_t waters = WatersOf(uint32_t(part));
        if (waters == 0 || Load32(waters + 28) == 0)
            continue;
        // Which waters could it be? {where the list is, +4 how many, +8 how much fits, +12 the list itself}
        Copy(place, point, 12);
        StoreFloat(place + 12, zero);
        Store32(list + 4, 0);
        Store32(list, list + 12);
        Store32(list + 8, kOwnMemory | kRoomOnStack);
        Copy(ball, place, 12);
        StoreFloat(ball + 12, radius);
        Call(ctx, base, sub_82677858, Load32(waters + 32), ball, list);

        const bool isPoint = radius == zero && Load8(usesSizeAt) == 0;
        const int32_t count = int32_t(Load32(list + 4));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t index = Load32(Load32(list) + uint32_t(i) * 4);
            if (!isPoint)
                LookAtWater(uint32_t(part), waters, index);
            else if (HoldsPoint(Load32(waters + 56) + index * kWaterBytes))
            {
                isFound = true;
                Store16(result + 60, Load16(Load32(kGameGlobalsTag) + kWaterMaterial));
                break;  // one is enough
            }
        }
        const uint32_t room = Load32(list + 8);
        if ((room & kOwnMemory) == 0)
            ReleaseMemory(ctx, base, list, room << 2, kMemoryKind);
    }

    // Which way does the water flow?
    if (Load32(result + 56) != kNone)
    {
        const uint32_t water = Load32(WatersOf(Load32(result + 52)) + 56) + Load32(result + 56) * kWaterBytes;
        const double speed = Single(std::fma(Single(Real(water + 16) * Real(kFlowPart)), Real(kWaterSpeedMost), Real(kWaterSpeedLeast)));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(result + 36 + i, Real(water + 4 + i) * speed);
    }
    return isFound ? 1 : 0;
})

// Adds speed to the bodies of an object: to all of them, or to the one at a bone. Something that is carried passes it on to what
// carries it, by how heavy both are.
//   In:  r3 the object; r4 a bone, or -1; r5 the place where it is pushed, or 0; r6 the speed, or 0; r7 the turning speed, or 0;
//        r8, r9 and r10 where to put a number of the object's physics, and its speeds afterwards
//   Out: r3 = 1 if the main body was pushed
// (name unconfirmed)
H3_REPLACE_INT(821BDC30, object_add_speed_to_bodies, {
    constexpr uint32_t kPhysicsBytes = 144, kBodyBytes = 72, kLight = 0x8203AA78;
    enum : uint32_t { kIsMoved = 6, kIsFixed = 7 };  // how a body moves: these two can't be pushed
    const uint32_t object = ctx.r3.u32, bone = ctx.r4.u32, place = ctx.r5.u32, speedAt = ctx.r6.u32, turnAt = ctx.r7.u32;
    const uint32_t numberTo = ctx.r8.u32, speedTo = ctx.r9.u32, turnTo = ctx.r10.u32;
    GuestFrame frame(ctx, base, 480);
    const uint32_t speed = frame.Address(0), turn = frame.Address(16), turnPart = frame.Address(48);
    const uint32_t data = Data(ctx, object);
    // Without a body in the physics there is nothing to push
    if (Load32(data + 160) == kNone)
        return 0;
    // The one that carries it, or the one that carries that ..
    uint32_t carrier = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        carrier = next;
    const uint32_t carrierData = Data(ctx, carrier);
    if (speedAt != 0)
        Copy(speed, speedAt, 12);
    if (turnAt != 0)
        Copy(turn, turnAt, 12);
    if (Load32(carrierData + 160) == kNone)
        return 0;
    const uint32_t physics = Load32(Load32(kPhysicsBodies) + 68) + (Load32(carrierData + 160) & 0xFFFF) * kPhysicsBytes;
    double turns[3] = {Real(turn), Real(turn + 4), Real(turn + 8)};
    // Carried by something heavier it gets less speed: divided by how many times heavier that is
    if (carrier != object)
    {
        const double weight = Real(TagData(Load32(data)) + 20);
        if (weight > Real(kLight))
        {
            const double part = Single(Real(TagData(Load32(carrierData)) + 20) / weight);
            for (uint32_t i = 0; i < 12 && speedAt != 0; i += 4)
                StoreFloat(speed + i, Real(speed + i) * part);
            for (uint32_t i = 0; i < 3 && turnAt != 0; ++i)
                turns[i] = Single(turns[i] * part);
        }
    }
    if (!True(Call(ctx, base, physics_any_body_is_active, physics)))
        Call(ctx, base, bodies_refresh_filter, physics, 0u);  // it sleeps

    // Which bodies
    uint32_t only = kNone;
    if (bone != kNone && carrier == object)
        only = Call(ctx, base, object_find_body_of_node, carrier, bone);
    const int32_t count = only != kNone ? 1 : int32_t(Load32(physics + 36));
    bool wasPushed = false;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t index = only != kNone ? only : uint32_t(i);
        const auto Entry = [&] { return Load32(physics + 32) + index * kBodyBytes; };  // {.., +64 the body, +68 bits}
        const uint32_t motion = Load8(Load32(Entry() + 64) + 168);
        if (motion == kIsFixed || motion == kIsMoved)
            continue;
        // A push at a place also turns the body; without a place all of it gets the same speed. Bit 1 (2) of the entry: no turning
        if (speedAt != 0)
        {
            if (place != 0 && (Load8(Entry() + 68) & 2) == 0)
                Call(ctx, base, group_push_body, physics, index, place, speed);
            else
                Call(ctx, base, physics_body_part_add_velocity, physics, index, speed);
        }
        // Turning: the wanted turning speed times how hard the body is to turn
        if (turnAt != 0 && (Load8(Entry() + 68) & 2) == 0)
        {
            const uint32_t body = Load32(Entry() + 64), motionState = body + 160;
            for (uint32_t k = 0; k < 3; ++k)
                StoreFloat(turn + k * 4, turns[k]);
            StoreFloat(turn + 12, Real(kZero));
            Copy(turnPart, turn, 16);
            Call(ctx, base, havok_motion_get_mass, motionState);
            const double weight = ctx.f1.f64;
            StoreFloat(frame.Address(32), weight);
            for (uint32_t k = 0; k < 16; k += 4)
                StoreFloat(turnPart + k, Real(turnPart + k) * weight);
            Call(ctx, base, havok_body_wake, body);
            ctx.f1.f64 = Real(kOne);
            CallMethod(ctx, base, motionState, 88, 0u, turnPart);
        }
        if (int32_t(int16_t(Call(ctx, base, list_selected_index_get, physics))) == int32_t(index))
        {
            // The main body: tell how fast it is now
            Store32(numberTo, Load32(physics + 8));
            Call(ctx, base, physics_body_part_get_velocity, physics, index, speedTo);
            Call(ctx, base, physics_body_part_get_angular_velocity, physics, index, turnTo);
            wasPushed = true;
        }
    }
    return wasPushed ? 1 : 0;
})

// The physics library says that two bodies touch: tells the object of the first one, if there is one.
//   In:  r3 who listens {.., +8 a number}; r4 and r5 the two shapes {.., +16 how far away the body is that they belong to}
// (name unconfirmed)
H3_REPLACE_INT(821C0E50, physics_note_touching_bodies, {
    constexpr uint32_t kPhysicsBytes = 144;
    const uint32_t listener = ctx.r3.u32, one = ctx.r4.u32, other = ctx.r5.u32;
    const uint32_t body = uint32_t(Byte(one + 16)) + one, otherBody = uint32_t(Byte(other + 16)) + other;
    GuestFrame frame(ctx, base, 32);
    // Each shape knows how far in front of it the body lies that it belongs to
    if (body == 0 || otherBody == 0)
        return ctx.r3.u32;
    const uint32_t object = Call(ctx, base, havok_body_get_object, body);
    if (object == kNone)
        return ctx.r3.u32;
    // The group of bodies of that object notes it
    const uint32_t number = Load32(listener + 8), index = Call(ctx, base, havok_body_get_index, body);
    const uint32_t physics = Load32(Load32(kPhysicsBodies) + 68) + (object & 0xFFFF) * kPhysicsBytes;
    return Call(ctx, base, group_note_touching, physics, object, index, body, otherBody, number);
})

// Finds what of a scaled shape lies in a box. The shape itself has no scale, so the box is made smaller or larger instead.
//   In:  r3 the shape {.., +28 its scale, or 0}; r4 the box, two corners; r5 and r6 what is told about each triangle
// (name unconfirmed)
H3_REPLACE_INT(821C1008, scaled_shape_find_in_box, {
    const uint32_t shape = ctx.r3.u32, box = ctx.r4.u32, first = ctx.r5.u32;
    const double scale = Real(shape + 28);
    GuestFrame frame(ctx, base, 64);
    uint32_t used = box;
    // Everything is divided by the scale (0 stands for no scale)
    if (scale != Real(kZero))
    {
        used = frame.Address(16);
        StoreFloat(frame.Address(0), Real(kOne) / scale);
        ScalePlaces(used, box, Real(frame.Address(0)));
    }
    return Call(ctx, base, sub_82620718, shape, used, first);
})

// Gives one of a shape's functions the shape that lies inside of it.
//   In:  r3 the shape; r4 .. what that function wants
// (name unconfirmed)
H3_REPLACE_INT(821C10C0, shape_ask_inner, {
    return Call(ctx, base, sub_826206C8, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

// Finds where a line meets a scaled shape. The shape itself has no scale, so the line is changed instead.
//   In:  r3 the shape {.., +28 its scale, or 0}; r4 the line {from, +16 to, +32 and +36 what counts}; r5 and r6 where to put what it meets
// (name unconfirmed)
H3_REPLACE_INT(821C1190, scaled_shape_find_on_line, {
    const uint32_t shape = ctx.r3.u32, line = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32;
    const double scale = Real(shape + 28);
    GuestFrame frame(ctx, base, 80);
    uint32_t used = line;
    // Both ends are divided by the scale (0 stands for no scale). What counts stays as it is
    if (scale != Real(kZero))
    {
        used = frame.Address(16);
        StoreFloat(frame.Address(0), Real(kOne) / scale);
        Copy(used + 32, line + 32, 8);
        ScalePlaces(used, line, Real(frame.Address(0)));
    }
    return Call(ctx, base, sub_826208A0, shape, used, first, second);
})

// Makes the collision shapes of a model ready after it was loaded: those of its parts, its paths' surfaces, and single triangles.
//   In:  r3 the tag; r4 the shapes {.., +12 how many, +16 those, 184 bytes each}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821C16B8, collision_model_prepare_shapes, {
    constexpr uint32_t kShapeBytes = 184, kMoppBytes = 120, kTriangleBytes = 220;
    const uint32_t tagIndex = ctx.r3.u32, shapes = ctx.r4.u32, tag = TagData(tagIndex);
    GuestFrame frame(ctx, base, 48);
    // The shapes of the parts
    for (int32_t i = 0; i < int32_t(Load32(shapes + 12)); ++i)
        Call(ctx, base, physics_shapes_prepare, Load32(shapes + 16) + uint32_t(i) * kShapeBytes + 128);
    for (int32_t i = 0; i < int32_t(Load32(tag + 432)); ++i)
    {
        // {.., +52 which shape it belongs to, .., +96 how many bytes, +100 those}
        const uint32_t mopp = Load32(tag + 436) + uint32_t(i) * kMoppBytes;
        const uint32_t shape = Load32(shapes + 16) + uint32_t(Short(mopp + 52)) * kShapeBytes;
        if (int32_t(Load32(mopp + 96)) > 0)
            Call(ctx, base, physics_shape_make, Load32(mopp + 100), 0u, shape + 128, shape + 20);
    }
    // The single triangles
    for (int32_t i = 0; i < int32_t(Load32(tag + 180)); ++i)
        Call(ctx, base, triangle_shape_initialize, Load32(tag + 184) + uint32_t(i) * kTriangleBytes + 72, tagIndex);
    return 1;
})

// The same under another name: the entry in the list of what is done after a tag was loaded.
//   In:  r3 the tag; r4 the shapes
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821C17C8, collision_model_after_loading, {
    return Call(ctx, base, collision_model_prepare_shapes, ctx.r3.u32, ctx.r4.u32);
})
