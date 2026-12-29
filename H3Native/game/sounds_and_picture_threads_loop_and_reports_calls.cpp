// Functions around the main loop: the thread that draws, the start of the sound, films that are written, reports about crashes, and
// places in memory.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "comes_from.h"
#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820855F0, waiting_jobs_cancel);
H3_GAME_FUNCTION(82088EF8, resource_list_release);
H3_GAME_FUNCTION(8209CDC8, heap_current_lock_owned_by_thread);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(8213D6D0, voice_add_sound_piece);
H3_GAME_FUNCTION(821421B8, milliseconds_stamp_widened_48);
H3_GAME_FUNCTION(82142420, decal_lists_clear);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(82142500, milliseconds_stamp_widened_56);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(82187780, crt_wide_print);
H3_GAME_FUNCTION(821878D0, set_last_error_thunk);
H3_GAME_FUNCTION(8219A6C0, text_append);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(8219C8D0, sound_memory_make_table);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A0278, font_blocks_update);
H3_GAME_FUNCTION(821A1F08, controllers_stop_rumble);
H3_GAME_FUNCTION(821A73A8, entry_flag_3_set);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821A8298, render_state_write_begin);
H3_GAME_FUNCTION(821A8480, draw_times_update);
H3_GAME_FUNCTION(821A8ED8, main_loop_step);
H3_GAME_FUNCTION(821AADE0, frame_state_write_begin);
H3_GAME_FUNCTION(821AAEC0, small_state_write_begin);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AC768, memory_enter_level);
H3_GAME_FUNCTION(821AC878, memory_leave_level);
H3_GAME_FUNCTION(821ACB58, crash_copy_state);
H3_GAME_FUNCTION(821AD0F0, crash_show_text);
H3_GAME_FUNCTION(821AD2D8, crash_report_get_folder);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821AF880, kept_blocks_shrink_to);
H3_GAME_FUNCTION(821AFC20, work_step_give_back_memory);
H3_GAME_FUNCTION(821B23D0, level_data_requests_clear);
H3_GAME_FUNCTION(821B3270, resource_mark_with_dependents);
H3_GAME_FUNCTION(821B3A50, data_store_close_second_map);
H3_GAME_FUNCTION(821B3C18, loader_forget_shared_blocks);
H3_GAME_FUNCTION(821B4220, picture_begin_body);
H3_GAME_FUNCTION(821B4298, picture_end_body);
H3_GAME_FUNCTION(821B4520, kept_blocks_sort_by_place);
H3_GAME_FUNCTION(821B4750, kept_blocks_sort_by_file);
H3_GAME_FUNCTION(821B48F0, kept_blocks_part_by_place);
H3_GAME_FUNCTION(821B4E00, kept_blocks_split_by_file);
H3_GAME_FUNCTION(821B5468, checksums_sort_nearly_sorted);
H3_GAME_FUNCTION(821B5590, kept_blocks_heap_sort_by_place);
H3_GAME_FUNCTION(821B5670, kept_blocks_heap_sort_by_file);
H3_GAME_FUNCTION(821B58C8, kept_blocks_heap_put_by_place);
H3_GAME_FUNCTION(821B5C60, kept_blocks_heap_put_by_file);
H3_GAME_FUNCTION(821B5D80, kept_blocks_exchange_halves);
H3_GAME_FUNCTION(821B6400, thread_start);
H3_GAME_FUNCTION(821B64F8, thread_ask_to_end);
H3_GAME_FUNCTION(821B7098, game_initialize);
H3_GAME_FUNCTION(821D5888, collected_data_hand_over);
H3_GAME_FUNCTION(821D5A08, buffer_queue_take);
H3_GAME_FUNCTION(821D5B30, buffer_queue_end_reading);
H3_GAME_FUNCTION(821D6C70, restricted_region_lock);
H3_GAME_FUNCTION(821D6CE0, thread_heap_prepare);
H3_GAME_FUNCTION(821D6D48, restricted_region_unlock);
H3_GAME_FUNCTION(821E3E38, level_end_and_change_memory);
H3_GAME_FUNCTION(821EBC40, memory_stage_tell_users);
H3_GAME_FUNCTION(821EBF98, data_stream_begin);
H3_GAME_FUNCTION(821EC090, zlib_pack_or_unpack);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821F28E8, font_header_is_valid);
H3_GAME_FUNCTION(821F2D58, font_package_header_is_valid);
H3_GAME_FUNCTION(821F3828, map_file_read_section);
H3_GAME_FUNCTION(821F6050, sound_resource_tables_make);
H3_GAME_FUNCTION(821F7AD8, sound_cache_make);
H3_GAME_FUNCTION(821FAC18, sound_player_initialize);
H3_GAME_FUNCTION(82205CC0, memory_test_readable);
H3_GAME_FUNCTION(822106B8, movie_play_with_options);
H3_GAME_FUNCTION(822197D0, crash_dump_write);
H3_GAME_FUNCTION(8221A128, byte_swap_records);
H3_GAME_FUNCTION(8221A188, data_turn_bytes);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221C970, resource_cache_dispose);
H3_GAME_FUNCTION(8221CB40, resource_loader_drop_wish_list);
H3_GAME_FUNCTION(8221D3F8, resource_cache_remove_both_parts);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(82288BB8, sound_voice_stop_and_free);
H3_GAME_FUNCTION(8228A720, sound_set_filter_level);
H3_GAME_FUNCTION(822AC808, block_store_finish);
H3_GAME_FUNCTION(822AC8E0, cache_block_release);
H3_GAME_FUNCTION(822ADA78, cache_control_release_level);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(82447A68, device_finish_drawing);
H3_GAME_FUNCTION(82448640, device_give_to_other_thread);
H3_GAME_FUNCTION(824486B8, device_take_for_this_thread);
H3_GAME_FUNCTION(824489E0, screen_notes_initialize);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(__imp__XAudioGetSpeakerConfig);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptAesCbc);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptAesKey);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kDrawingIsBusy = 0x82948F6C;  // 1 while the second thread draws
    constexpr uint32_t kStateMarks = 0x8294CAA8;  // for each place whether something new is in it, 16 bytes each
    constexpr uint32_t kStatesWritten = 0x8294CAE8;  // how many states for the drawing are finished
}

// The task that reads the file with the letters: first it opens the file, then it reads its first 32 KB and tests the heads of all fonts
// in it. When something is wrong, the file is marked as failed.
//   In:  r3 task: what to read
//   Out: r3 = 1 when the task is over
// (name unconfirmed)
H3_REPLACE_INT(821A0C58, fonts_file_read_step, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kFontLayout = 0x82745F44, kFontLayoutCount = 0x82745F4C, kLetterLayout = 0x82746040, kPairLayout = 0x82746054;
    constexpr uint32_t kHeadLayout = 0x82746068, kHeadLayoutCount = 0x82746070;
    // What is read: the head of the file {.., +4 how many fonts, +8 for each 12 bytes {where its head lies, ..}, .., +264 and +268 how many bytes
    // it has in all, +272 where the pairs of letters are, +276 how many}
    constexpr uint32_t kHead = 0x8293DF4C, kFontCount = kHead + 4, kFontOffsets = kHead + 8, kBytesBefore = kHead + 264, kBytesOfFonts = kHead + 268;
    constexpr uint32_t kPairsAt = kHead + 272, kPairCount = kHead + 276, kHeadSize = 280, kFontHeadSize = 348, kFirstBytes = 0x8000;
    // {.., +36 (byte) 1 when it is open, +37 its name, .., +320 1 when something has failed; other threads look at this}
    const uint32_t file = Load32(task), name = file + 37;
    const auto Fail = [&] {
        Barrier();
        Exchange(base, file + 320, 1u);
        return 1u;
    };
    // The first step: open it. The next call reads
    if (Load8(file + 36) == 0)
    {
        if (!True(Call(ctx, base, file_open, name, 1u, frame.Address(0))))
            return Fail();
        Store8(file + 36, 1);
        return 0;
    }
    // The second step: read. The numbers in the file have their bytes in the other order
    if (!True(Call(ctx, base, file_read_bytes, name, kFirstBytes, 0u, kHead)))
        return Fail();
    Call(ctx, base, data_turn_bytes, kHeadLayout, kHead, Load32(kHeadLayoutCount), 0u, 0u);
    if (!True(Call(ctx, base, font_package_header_is_valid, kHead)))
        return Fail();
    bool isGood = true;
    for (uint32_t i = 0; isGood && int32_t(i) < int32_t(Load32(kFontCount)); ++i)
    {
        // Each font has to lie inside the file
        const uint32_t offset = Load32(kFontOffsets + i * 12), font = kHead + offset;
        isGood = offset >= kHeadSize && offset + kFontHeadSize <= Load32(kBytesBefore) + Load32(kBytesOfFonts);
        if (!isGood)
            break;
        Call(ctx, base, data_turn_bytes, kFontLayout, font, Load32(kFontLayoutCount), 0u, 0u);
        isGood = True(Call(ctx, base, font_header_is_valid, font));
        // Turn its letters around, too: {.., +44 where they are, +48 how many, ..}
        if (const uint32_t letters = Load32(font + 48); isGood && int32_t(letters) > 0)
            Call(ctx, base, byte_swap_records, kLetterLayout, font + Load32(font + 44), letters);
    }
    Call(ctx, base, byte_swap_records, kPairLayout, kHead + Load32(kPairsAt), Load32(kPairCount));
    if (!isGood)
        return Fail();
    // Everything fits: from now on the fonts can be used
    Store32(kFontHeader, kHead);
    return 1;
})

// Reads a part of the level's file and waits until it is there.
//   In:  r3 position: where in the file
//        r4 size: how many bytes
//        r5 to: where they go
//        r6 priority: how important it is
//   Out: r3 = 1 when all bytes came
H3_REPLACE_INT(821A1C60, cache_file_read, {
    constexpr uint32_t kNumberIsSet = 0x82084F90;
    const uint32_t position = ctx.r3.u32, size = ctx.r4.u32, to = ctx.r5.u32, priority = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    // Start the reading
    Call(ctx, base, map_file_read_section, position, size, to, priority, frame.Address(4), frame.Address(0));
    // Wait for its end
    Call(ctx, base, wait_until_done, frame.Address(0), kNumberIsSet, 0u);
    const uint32_t bytesRead = Load32(frame.Address(4));
    Barrier();
    if (bytesRead == to)
        return 1;
    return 0;
})

// Starts the sound of the game: its state, the tables of sources, of sounds and of sounds that repeat, the player, and the voices,
// sorted by five kinds.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821A2078, sound_initialize, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kNoName = 0x820009C0, kFullTurn = 0x820249C8, kStartsText = 0x8203B1B4, kSoundText = 0x8203B1C0, kSourcesName = 0x8203B1C8,
        kSourcesMadeText = 0x8203B1D8, kPlayerMadeText = 0x8203B1E8, kDoneText = 0x8203B1F8, kRepeatingName = 0x8203D5CC, kPendingName = 0x8203D5DC;
    constexpr uint32_t kPlayerSettings = 0x827C5D60, kSoundsOfKind = 0x827C5D6A, kLimitOfKinds = 0x827C5D74, kTimesStarted = 0x827D1D9C;
    constexpr uint32_t kStateSize = 664, kChannels = 196, kChannelSize = 36, kKinds = 5;
    constexpr uint32_t kFirstMark = 0x6C736864, kLastMark = 0x6C736674;  // the letters "lshd" and "lsft"

    // Makes everything, one after the other. When something can't be made, the rest is left out, and there is no sound
    const auto MakeAll = [&] {
        const uint32_t state = Call(ctx, base, sound_memory_take, kNoName, 0u, kStateSize);
        Store32(kSoundSystem, state);
        Call(ctx, base, memory_fill, state, 0u, kStateSize);
        Store8(state + 153, 1);
        Store8(state + 157, 0);
        Call(ctx, base, sound_resource_tables_make);
        // Nothing is loud or quiet yet
        const uint32_t system = Load32(kSoundSystem);
        Store32(system + 548, 0);
        Store32(system + 560, kNone);
        Store32(system + 588, kNone);
        StoreFloat(system + 564, Real(kZero));
        StoreFloat(system + 568, Real(kFullTurn));
        for (const uint32_t volume : { 592u, 596u, 660u })
            StoreFloat(system + volume, Real(kZero));
        // Four blocks of 80 bytes, with marks at both ends to notice damage
        for (uint32_t block = system + 172; block != system + 492; block += 80)
        {
            Store32(block, kFirstMark);
            Store32(block + 76, kLastMark);
        }
        Call(ctx, base, status_line_print, kSoundText, kStartsText);

        // The table of the sounds that play, and the channels: the places where the console can play one
        Store32(kPlayedSounds, Call(ctx, base, sound_memory_make_table, kSourcesName, 384u, 192u));
        Store32(kSoundChannels, Call(ctx, base, sound_memory_take, kNoName, 0u, kChannels * kChannelSize));
        Call(ctx, base, status_line_print, kSoundText, kSourcesMadeText);
        const uint32_t played = Load32(kPlayedSounds);
        if (played == 0 || Load32(kSoundChannels) == 0)
            return;
        Store8(played + 41, 1);
        Call(ctx, base, piece_store_reset, played);
        Call(ctx, base, memory_fill, Load32(kSoundChannels), 0u, kChannels * kChannelSize);
        if (!True(Call(ctx, base, sound_cache_make)))
            return;

        // The tables of the sounds that repeat, and of those that wait
        const auto MakeTable = [&](uint32_t variable, uint32_t name, uint32_t count, uint32_t size) {
            const uint32_t table = Call(ctx, base, sound_memory_make_table, name, count, size);
            Store32(variable, table);
            if (table == 0)
                return false;
            Store8(table + 41, 1);
            Call(ctx, base, piece_store_reset, table);
            return Load32(variable) != 0;
        };
        if (!MakeTable(kLoopingSoundTable, kRepeatingName, 128, 292) || !MakeTable(kPendingSounds, kPendingName, 16, 20))
            return;
        if (!True(Call(ctx, base, sound_player_initialize, kPlayerSettings)))
            return;
        Call(ctx, base, status_line_print, kSoundText, kPlayerMadeText);

        // How many channels of each kind are in use, and how many sounds of each kind wait: none
        const uint32_t ready = Load32(kSoundSystem), channels = Load32(kSoundChannels);
        SetToZero(ready + 96, 28);
        SetToZero(ready + 124, 28);
        // Each of five kinds gets its part of the channels
        uint32_t number = 0;
        for (uint32_t kind = 0; kind < kKinds; ++kind)
        {
            const uint32_t countAt = kSoundsOfKind + kind * 2;
            Store16(ready + 656, uint32_t(Load16(countAt)) + Load16(ready + 656));
            for (uint32_t i = 0; int32_t(i) < Short(countAt); ++i, ++number)
            {
                // {the sound, or none, +4 none, +8 (byte) the kind, +9 to +11 0, +12 and +14 (2 bytes each) none, .., +28 and +32 0}
                const uint32_t channel = channels + number * kChannelSize;
                Store32(channel, kNone);
                Store32(channel + 4, kNone);
                Store8(channel + 8, kind);
                SetToZero(channel + 9, 3);
                Store16(channel + 12, kNone);
                Store16(channel + 14, kNone);
                SetToZero(channel + 28, 8);
            }
        }
        // It is ready
        const uint32_t limit = Load16(kLimitOfKinds);
        Store8(ready + 152, 1);
        Store16(ready + 658, limit);
    };
    // It may be asked for more than once; only the first time counts
    if (Load32(kTimesStarted) == 0)
        MakeAll();
    Store32(kTimesStarted, Load32(kTimesStarted) + 1);
    return Call(ctx, base, status_line_print, kSoundText, kDoneText);
})

// Takes the settings for the mixing of all sounds from the game's tag: numbers for the echo, for the middle loudspeaker and for the
// limits.
//   In:  r3 none: given back when there are no settings
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A2E30, sound_apply_mixing_settings, {
    constexpr uint32_t kSideShare = 0x827E7B98, kCenterShare = 0x827E7B9C, kDistancesA = 0x827E7BA0, kDistancesB = 0x827E7BA8,
        kEchoNumbers = 0x827E7BB0, kHasDigitalSound = 0x827E7BF8;
    const uint32_t none = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t globals = Load32(kGameGlobalsTag);
    // From the game's globals to the tag for the mixing
    const uint32_t soundSettings = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    const uint32_t mixTag = Load32(soundSettings + 44);
    uint32_t result = none;
    if (mixTag == kNone)
        return result;
    const uint32_t definition = TagData(mixTag);
    // Which loudspeakers are there?
    Call(ctx, base, __imp__XAudioGetSpeakerConfig, frame.Address(0), 0u, 0u, 0u, 0u, 0u, 0u,
        (mixTag << 3) & 0x7FFF8);
    // 88 bytes of numbers come straight from the tag
    Store64(kDistancesA, Load64(definition + 24));
    Store64(kDistancesB, Load64(definition + 32));
    const uint32_t speakers = Load32(frame.Address(0));
    Call(ctx, base, memory_copy, kEchoNumbers, definition + 40, 72u);
    const double centerShare = Real(definition + 104);
    const double nothing = Real(kZero);
    const double one = Real(kOne);
    // How much of a voice goes to the middle: not below 0 and not above 1
    double share = 0;
    if (centerShare > nothing && !(centerShare < one))
        share = one;
    else
    {
        share = centerShare;
        if (!(centerShare > nothing))
            share = nothing;
    }
    // Bit 16: the sound goes out as a digital stream
    Store8(kHasDigitalSound, (speakers >> 16) & 1);
    // Split between the middle and the sides, so that the strength stays the same
    StoreFloat(kSideShare, Single(std::sqrt(Single(one - share))));
    StoreFloat(kCenterShare, Single(std::sqrt(share)));
    ctx.f1.f64 = Real(definition + 108);
    const uint32_t isSet = Call(ctx, base, sound_set_filter_level);
    const uint32_t mixer = Load32(kSoundSystem);
    // Three limits for all sounds together
    StoreFloat(mixer + 628, Real(definition + 72));
    StoreFloat(mixer + 632, Real(definition + 76));
    StoreFloat(mixer + 636, Real(definition + 80));
    return isSet;
})

// Ends the sound of a channel: works out how much of its last piece was heard, gives the voice the piece that comes then, so that the
// sound fades instead of breaking off, and tells it that nothing more comes.
//   In:  r3 channel: the number of the channel
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A7170, sound_channel_stop, {
    const uint32_t channel = ctx.r3.u32;
    constexpr uint32_t kChannelBytes = 36, kVoiceBytes = 32, kSoundBytes = 192, kPieceBytes = 20;
    constexpr uint32_t kSamplesPerSecond = 0x82039274;  // for each class of sounds: how many
    constexpr uint32_t kSamplesHeard = 0x829DFD94;      // in the entry of a voice
    constexpr uint32_t kRepeats = 64;                   // bit of a sound
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The channel {the sound, .., +9 (byte) 1 = it plays, +12 (2 bytes) with which voice, +16 for how many seconds already, .., +24 (2 bytes)
    // which piece, +26 (2 bytes) the same in the next recording, +28 the recording, +32 the next one}
    const uint32_t state = Load32(kSoundChannels) + Signed16(channel) * kChannelBytes;
    if (Short(state + 12) == -1 || Load8(state + 9) == 0)
        return channel;
    uint32_t last = Call(ctx, base, sound_voice_stop_and_free, kSoundVoices, SignedShort(state + 12));
    if (const uint32_t recording = Load32(state + 28); recording != 0)
    {
        // How many samples a second has is a property of the sound's class {(byte) which of the usual numbers, ..}
        const auto Sound = [&] { return Element(Load32(kPlayedSounds), Load32(state), kSoundBytes); };
        const uint32_t classes = Load32(Load32(kSoundTags) + 4), itsClass = classes + SignedShort(TagData(Load32(Sound() + 12)) + 4) * 3;
        const uint32_t perSecond = Load32(kSamplesPerSecond + Signed8(Load8(itsClass)) * 4), heardAt = frame.Address(0);
        Store64(heardAt, uint64_t(int64_t(int32_t(perSecond))));
        Store32(heardAt, ToWhole(Single(ToReal(perSecond) * Real(state + 16))));
        // Without those of the pieces before this one {.., +12 the first sample, +16 the one behind the last}
        const auto Piece = [](uint32_t i) { return Load32(Load32(kSoundTags) + 152) + i * kPieceBytes; };
        const uint32_t first = Load32(recording + 8), number = SignedShort(state + 24);
        uint32_t before = 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(number); ++i)
            before += Load32(Piece(first + i) + 16) - Load32(Piece(first + i) + 12);
        const auto OfVoice = [&](uint32_t list) { return list + SignedShort(state + 12) * kVoiceBytes; };
        Store32(OfVoice(kSamplesHeard), Load32(heardAt) - before);
        last = Call(ctx, base, voice_add_sound_piece, OfVoice(kSoundPlaces), Piece(first + number));
        if (const uint32_t next = Load32(state + 32); next != 0)
            last = Call(ctx, base, voice_add_sound_piece, OfVoice(kSoundPlaces), Piece(Load32(next + 8) + SignedShort(state + 26)));
        // A sound that repeats is taken away as a whole
        if ((Load16(Sound() + 4) & kRepeats) != 0)
            last = Call(ctx, base, entry_flag_3_set, channel);
    }
    Store8(state + 9, 0);
    return last;
})

// Works out how loud a sound is while it becomes quieter or louder, so that two sounds that change places are together always the same
// loudness.
//   In:  f1 time: how long it has been changing
//        f2 length: how long it takes altogether; below 0 = it becomes quieter
//   Out: f1 = the loudness in decibels; r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A7848, sound_get_fade_part, {
    const double time = ctx.f1.f64, length = ctx.f2.f64;
    constexpr uint32_t kPerDecibel = 0x820009BC;       // 0.115129255: decibels to a power of e
    constexpr uint32_t kQuietest = 0xC2800000;         // -64 decibels, as a real number
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // How much of the time is over, between 0 and 1
    double part = ClampToUnit(std::fabs(Single(time / length)));
    if (length < Real(kZero))
        part = Single(Real(kOne) - part);
    part = ClampToUnit(part);
    const auto StrengthOf = [&](uint32_t decibels) {
        Store32(frame.Address(0), decibels);
        ctx.f1.f64 = Single(Real(frame.Address(0)) * Real(kPerDecibel));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    const double quietest = StrengthOf(kQuietest), loudest = StrengthOf(0);
    // The root keeps the strength of both sounds together equal
    const double root = Single(std::sqrt(quietest < loudest ? part : Single(Real(kOne) - part)));
    ctx.f1.f64 = Single(Single(loudest - quietest) * root + quietest);
    return Call(ctx, base, gain_to_decibels);
})

// Prepares a writer of files for packing and locking up what is written: it empties its three pieces of memory and makes the key.
//   In:  r3 the writer; its first 16 bytes are the key
//   Out: r3 = what the packer said
H3_REPLACE_INT(821A7DC8, film_writer_begin_packing, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // {+0 key, +16 file, +20 settings of the packer, +76 the packer, +96 the key as the console wants it, +448 how full the piece is}
    const uint32_t settings = writer + 20;
    // Begin with everything 0
    Call(ctx, base, memory_fill, settings, 0u, 56u);
    Store32(writer + 76, 0);
    Store32(writer + 80, 0);
    Store32(writer + 84, 0);
    Store32(writer + 88, 0);
    Store32(writer + 92, 0);
    const uint32_t keyTable = writer + 96;
    Call(ctx, base, memory_fill, keyTable, 0u, 352u);
    Store32(writer + 448, 0);
    Store32(writer + 452, 0);
    Store32(writer + 456, 0);
    Store32(writer + 460, 0);
    Call(ctx, base, memory_fill, kPackBufferPlain, 0u, 4096u);
    Call(ctx, base, memory_fill, kPackBufferPacked, 0u, 4096u);
    Call(ctx, base, memory_fill, kPackBufferSecret, 0u, 4096u);
    const uint32_t packer = writer + 76;
    // The packer
    const uint32_t result = Call(ctx, base, data_stream_begin, 1u, packer, Load32(kFilmPackMemory), 0x4B000u, settings, 3u);
    Call(ctx, base, __imp__XeCryptAesKey, keyTable, writer);
    return result;
})

// Packs bytes, locks them up with the key and writes them to the file, in pieces of 4096 bytes.
//   In:  r3 writer: {.., +16 the file, +20 the packer, .., +80 and +96 the key, .., +448 how many packed bytes wait, +452 how many bytes went
//          in, +456 how many came out of the packer, +460 how many are in the file}
//        r4 from: the bytes
//        r5 size: how many
//        r6 isLast: 1 when nothing comes after them
//   Out: r3 = 1 when it worked
H3_REPLACE_INT(821A7EA8, film_writer_write_packed, {
    const uint32_t writer = ctx.r3.u32, from = ctx.r4.u32, size = ctx.r5.u32, isLast = ctx.r6.u32;
    constexpr uint32_t kPiece = 4096, kUnreadable = 252;
    GuestFrame frame(ctx, base, 144);
    const auto Smaller = [](uint32_t a, uint32_t b) { return int32_t(a) < int32_t(b) ? a : b; };
    const uint32_t isFinishedAt = frame.Address(32), packedAt = frame.Address(36), takenAt = frame.Address(40);
    Store8(isFinishedAt, 0);
    uint32_t done = 0, isFine = 1;
    do
    {
        // All is packed. At the very end the packer may still have something left
        if (done >= size && (!True(isLast) || Load8(isFinishedAt) != 0))
            break;
        const uint32_t piece = Smaller(size - done, kPiece);
        Store32(takenAt, 0);
        Store32(packedAt, 0);
        if (int32_t(piece) > 0)
        {
            // Memory that can't be read is written as the byte 252
            const uint32_t begin = from + done;
            if (True(Call(ctx, base, memory_test_readable, begin, piece)))
                Call(ctx, base, memory_fill, kPackBufferPlain, kUnreadable, piece);
            else if (begin + piece > kPackBufferPlain && begin < kStatusLines)
                Call(ctx, base, memory_move, kPackBufferPlain, begin, piece);
            else
                Call(ctx, base, memory_copy, kPackBufferPlain, begin, piece);
        }
        // (The three last arguments: is this the last piece, where to put how much came out, and whether it is finished)
        Store8(frame.Address(15), isLast);
        Store32(frame.Address(4), packedAt);
        Store32(frame.Address(20), isFinishedAt);
        isFine = Call(ctx, base, zlib_pack_or_unpack, 1u, 0u, writer + 20, kPackBufferPlain, piece, takenAt, kPackBufferPacked, kPiece);
        if (const uint32_t packed = Load32(packedAt); True(isFine) && int32_t(packed) > 0)
        {
            const uint32_t waiting = Load32(writer + 448), fits = Smaller(packed, kPiece - waiting);
            Store32(writer + 456, Load32(writer + 456) + packed);
            if (int32_t(fits) > 0)
            {
                Call(ctx, base, memory_copy, kPackBufferSecret + waiting, kPackBufferPacked, fits);
                Store32(writer + 448, Load32(writer + 448) + fits);
            }
            // A piece is full: lock it up and write it
            if (Load32(writer + 448) == kPiece)
            {
                Call(ctx, base, __imp__XeCryptAesCbc, writer + 96, kPackBufferSecret, kPiece, kPackBufferSecret, writer + 80, 1u);
                isFine = Call(ctx, base, file_writer_write, Load32(writer + 16), kPackBufferSecret, kPiece);
                Store32(writer + 460, Load32(writer + 460) + kPiece);
                Store32(writer + 448, 0);
            }
            // What didn't fit begins the next piece
            if (const uint32_t rest = packed - fits; int32_t(rest) > 0)
            {
                Call(ctx, base, memory_copy, kPackBufferSecret, kPackBufferPacked + fits, rest);
                Store32(writer + 448, Load32(writer + 448) + rest);
            }
        }
        done += Load32(takenAt);
    } while (True(isFine));
    if (True(isFine))
        Store32(writer + 452, Load32(writer + 452) + size);
    return isFine;
})

// What the thread that draws does all the time: it waits for a new state of the game, takes hold of it, draws a picture and lets it go.
//   Out: r3 = 1
H3_REPLACE_INT(821A8500, render_thread_main, {
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kLongestWait = 66;  // thousandths of a second: two pictures
    enum : uint32_t { kChipIsOurs = 1, kChipIsMainThreads = 2 };
    const auto MustEnd = [&] { return Load32(kThreadsMustEnd + TlsSlot(ctx, tls::kThreadIndex) * 4) == 1; };
    // The states of the game lie in a ring: the number of all states that were written, modulo the places, is the newest one. It has a mark as
    // long as nobody has drawn it
    uint32_t place = 0;
    const auto IsNew = [&] {
        const uint32_t isNew = Load32(kStateMarks + place * 16);
        Barrier();
        return isNew != 0;
    };
    const auto GoToNewest = [&] {
        const uint32_t written = Load32(kStatesWritten);
        place = Remainder(written, Load32(kMappingStateCount));
    };
    // Draws the newest state
    const auto Draw = [&] {
        uint32_t state;
        {
            // (H3Recomp/hooks/effect_requests.cpp notes that it is being drawn)
            const h3::native::ComesFrom from(ctx, 0x821A866C);
            state = Call(ctx, base, buffer_queue_take, kMappingStatePart);
        }
        Store32(Load32(ctx.r13.u32) + tls::kGameState, state);
        if (state == 0)
            return;
        Exchange(base, kDrawingIsBusy, 0u);
        Call(ctx, base, picture_begin_body);
        Call(ctx, base, device_take_for_this_thread);
        Call(ctx, base, draw_times_update, 1u);
        Call(ctx, base, device_finish_drawing, 0u);
        const uint32_t time = Call(ctx, base, picture_end_body);
        Call(ctx, base, device_give_to_other_thread);
        const uint32_t loader = Load32(kDataLoader);
        if (Load32(loader + 40) != kNone)
            Call(ctx, base, resource_list_release, Load32(loader + 176260), time);
        // Done: give the state back
        if (True(Call(ctx, base, heap_current_lock_owned_by_thread, kMappingStatePart)))
        {
            Store32(Load32(ctx.r13.u32) + tls::kGameState, 0);
            Call(ctx, base, buffer_queue_end_reading, kMappingStatePart, 1u);
        }
    };
    while (!MustEnd())
    {
        const uint32_t user = Load32(kChipUser);
        if (user == kChipIsMainThreads)
            Call(ctx, base, font_blocks_update);
        if (user != kChipIsOurs)
            continue;
        Call(ctx, base, font_blocks_update);
        Exchange(base, kDrawingIsBusy, 1u);
        // Wait for a new state, but not for long
        const uint32_t begin = Call(ctx, base, system_milliseconds);
        uint32_t waited = 0;
        GoToNewest();
        for (bool isNew = IsNew(); !isNew && waited < kLongestWait;)
        {
            GoToNewest();
            waited = Call(ctx, base, system_milliseconds) - begin;
            isNew = IsNew();
        }
        // Nobody else may draw now: take two locks, in this order
        if (IsNew() && True(Call(ctx, base, thread_heap_prepare, 2u)))
        {
            if (True(Call(ctx, base, thread_heap_prepare, 4u)))
            {
                if (Load32(kChipUser) != 0 && !MustEnd())
                    Draw();
                // (The same hook notes here that it is done)
                const h3::native::ComesFrom from(ctx, 0x821A8708);
                Call(ctx, base, restricted_region_unlock, 4u);
            }
            Call(ctx, base, restricted_region_unlock, 2u);
        }
        Exchange(base, kDrawingIsBusy, 0u);
    }
    return 1;
})

// Prepares the main loop: its marks, what happens while the game waits for data, its clocks, and the numbers that say how long each part
// takes.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821A8838, main_loop_initialize, {
    constexpr uint32_t kGlobalsText = 0x8203B204, kMainTimingName = 0x8203B20C, kGlobalText = 0x8203B220, kTimingSamplesName = 0x8203B228,
        kLoaderWaitALittle = 0x821B2F48,
        kStatusReport = 0x821F0630, kMainTimingPart = 0x8274B834, kLoopTimesPart = 0x8274B850, kDrawTimesPart = 0x8274B85C, kIsLeaving = 0x8295E715;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    Store8(kMainRequests, 1);
    Store8(kIntroFilmIsOver, 0);
    Store8(kMainLoopIsBusy, 0);
    Store8(kIsLeaving, 0);
    // What is done while the game waits
    Store32(kStatusShowFunction, kLoaderWaitALittle);
    Store32(kStatusReportFunction, kStatusReport);
    Store32(kStatusHideFunction, kLoaderWaitALittle);
    Store32(kStatusFunctionValue, 0);
    const uint32_t state = Call(ctx, base, render_state_write_begin, kMainTimingPart, kMainTimingName, kGlobalsText, 64u);
    Store32(Load32(ctx.r13.u32) + tls::kMainTiming, state);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    // +8 the time of the last round; the other clocks begin at 0
    Store64(TlsSlot(ctx, tls::kMainTiming) + 8, uint64_t(now));
    Store64(TlsSlot(ctx, tls::kMainTiming) + 16, 0);
    Store64(TlsSlot(ctx, tls::kMainTiming) + 24, 0);
    Store64(TlsSlot(ctx, tls::kMainTiming) + 32, 0);
    Store64(TlsSlot(ctx, tls::kMainTiming) + 40, 0);
    Call(ctx, base, screen_notes_initialize);
    Call(ctx, base, game_initialize);
    // How long the parts of the loop take, in this thread and in the one that draws
    const uint32_t times = Call(ctx, base, frame_state_write_begin, kLoopTimesPart, kTimingSamplesName, kGlobalText, 20u);
    Store32(Load32(ctx.r13.u32) + tls::kGameStateTiming, times);
    const uint32_t drawTimes = Call(ctx, base, small_state_write_begin, kDrawTimesPart, kTimingSamplesName, kGlobalText, 20u);
    Store32(Load32(ctx.r13.u32) + tls::kRenderTiming, drawTimes);
    Call(ctx, base, memory_enter_level);
    const double nothing = Real(kZero);
    // Nothing is measured yet
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 4, nothing);
    Store32(TlsSlot(ctx, tls::kGameStateTiming), 0);
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 8, nothing);
    Store32(TlsSlot(ctx, tls::kGameStateTiming) + 16, 0);
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 12, nothing);
    Store32(TlsSlot(ctx, tls::kRenderTiming), 0);
    StoreFloat(TlsSlot(ctx, tls::kRenderTiming) + 4, nothing);
    Store32(TlsSlot(ctx, tls::kRenderTiming) + 16, 0);
    StoreFloat(TlsSlot(ctx, tls::kRenderTiming) + 8, nothing);
    StoreFloat(TlsSlot(ctx, tls::kRenderTiming) + 12, nothing);
    // The lists that the main thread fills for the drawing
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    Call(ctx, base, milliseconds_stamp_widened_48);
    Call(ctx, base, milliseconds_stamp_widened_56);
    // Give the graphics chip away, then start the thread that draws (2) and the one for the controllers (5)
    Call(ctx, base, device_give_to_other_thread);
    Call(ctx, base, thread_start, 2u);
    return Call(ctx, base, thread_start, 5u);
})

// Draws a picture in the main thread. That is used when no second thread draws, for instance while a level is loaded.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A9558, main_loop_draw_when_alone, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // One round of the main loop; when no picture came out of it, there is nothing to draw
    const uint32_t isDone = Call(ctx, base, main_loop_step);
    if ((Load32(TlsSlot(ctx, tls::kGameStateTiming)) & 0xFFF) == 0)
        return isDone;
    // Letters that are needed must be loaded before; and note how late it is
    Call(ctx, base, font_blocks_update);
    Call(ctx, base, milliseconds_stamp_widened_48);
    const uint32_t hasState = Call(ctx, base, collected_data_hand_over, kMappingStatePart);
    if (!True(hasState))
        return hasState;
    Call(ctx, base, milliseconds_stamp_widened_56);
    Call(ctx, base, restricted_region_unlock, 3u);
    // Take the state and draw it. (H3Recomp/hooks/effect_requests.cpp notes that it is being drawn)
    uint32_t state;
    {
        const h3::native::ComesFrom place(ctx, 0x821A95C0);
        state = Call(ctx, base, buffer_queue_take, kMappingStatePart);
    }
    Store32(Load32(ctx.r13.u32) + tls::kGameState, state);
    if (state != 0)
    {
        // Draw, and wait for the chip
        Call(ctx, base, picture_begin_body);
        Call(ctx, base, draw_times_update, 1u);
        Call(ctx, base, device_finish_drawing, 0u);
        const uint32_t time = Call(ctx, base, picture_end_body);
        const uint32_t loader = Load32(kDataLoader);
        // While a level is loaded: its pieces that nobody needs any more can go
        if (Load32(loader + 40) != kNone)
            Call(ctx, base, resource_list_release, Load32(loader + 176260), time);
        const uint32_t isDrawn = Call(ctx, base, heap_current_lock_owned_by_thread, kMappingStatePart);
        if (True(isDrawn))
        {
            Store32(Load32(ctx.r13.u32) + tls::kGameState, 0);
            Call(ctx, base, buffer_queue_end_reading, kMappingStatePart, 1u);
        }
    }
    // Begin to measure anew. (The same hook notes here that the drawing is done)
    {
        const h3::native::ComesFrom place(ctx, 0x821A9648);
        Call(ctx, base, restricted_region_lock, 3u);
    }
    const double nothing = Real(kZero);
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 4, nothing);
    Store32(TlsSlot(ctx, tls::kGameStateTiming), 0);
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 8, nothing);
    Store32(TlsSlot(ctx, tls::kGameStateTiming) + 16, 0);
    StoreFloat(TlsSlot(ctx, tls::kGameStateTiming) + 12, nothing);
    return Call(ctx, base, decal_lists_clear);
})

// Ends all parts of the game when the program is left, in the opposite order of the start.
H3_REPLACE_INT(821A9678, game_dispose, {
    constexpr uint32_t kLastDispose = 0x8203A904;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    // First the thread that draws, then the level
    Call(ctx, base, thread_ask_to_end, 2u, kNone);
    Call(ctx, base, level_end_and_change_memory, 0u);
    Call(ctx, base, memory_leave_level, 3u);
    const uint32_t user = Load32(kMemoryUsers);
    // Tell whoever uses the free memory that it goes away
    if (user != 0)
    {
        const uint32_t functions = Load32(user);
        const uint32_t level = Load32(kMemoryLevel);
        const uint32_t toCall = Load32(functions + 8);
        const uint32_t levelBytes = level * 20;
        const uint32_t begin = Load32(kMemoryBegins + levelBytes);
        const uint32_t end = Load32(kMemoryEnds + levelBytes);
        CallIndirect(ctx, base, toCall, user,
            h3::native::Whole{uint64_t(begin | 0xA0000000) << 32 | ((end | 0xA0000000) - (begin | 0xA0000000))});
    }
    const uint32_t lastResult = Call(ctx, base, memory_leave_level, 2u);
    Store32(Load32(ctx.r13.u32) + tls::kGameGlobals, 0);
    // Each part of the game has a function for its end; the last one comes first
    uint32_t disposeAt = kLastDispose;
    do
    {
        CallIndirect(ctx, base, Load32(disposeAt), lastResult);
        disposeAt = disposeAt - 48;
    } while (int32_t(disposeAt) >= -2113693708);
    Store32(kStatusShowFunction, 0);
    Store32(kStatusReportFunction, 0);
    Store32(kStatusHideFunction, 0);
    Store8(kMainLoopIsBusy, 0);
    Store32(kStatusFunctionValue, 0);
    return ctx.r3.u32;
})

// Writes what the 32 last notes of the threads say into the report about a crash.
//   In:  r3 file: the report, or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AAB08, crash_write_thread_notes, {
    const uint32_t file = ctx.r3.u32;
    constexpr uint32_t kHeadline = 0x8203B4F4, kLineFormat = 0x8203B520, kNewLine = 0x8203B544;
    constexpr uint32_t kNotes = 32, kNoteBytes = 768, kNameBytes = 256;  // a note: the name, then the text
    GuestFrame frame(ctx, base, 320);
    const auto WriteLine = [&](uint32_t text, uint32_t length) {
        Call(ctx, base, file_write, file, length, text);
        return Call(ctx, base, file_write, file, 2u, kNewLine);
    };
    uint32_t last = file;
    if (file != 0)
    {
        uint32_t length = 0;
        while (Load8(kHeadline + length) != 0)
            ++length;
        last = WriteLine(kHeadline, length);
    }
    const uint32_t line = frame.Address(0);
    for (uint32_t i = 0; i < kNotes; ++i)
    {
        const uint32_t note = kStatusLines + i * kNoteBytes;
        // (nobody has written this one)
        if (Load8(note) == 0)
            continue;
        // "    name: text"
        Store8(line, 0);
        last = Call(ctx, base, text_print_256, line, kLineFormat, note, note + kNameBytes);
        if (file != 0)
            last = WriteLine(line, Call(ctx, base, string_length_256, line));
    }
    return last;
})

// Plays the first film of the game ("d:\\bink\\intro_60.bik") when the game has just been started; every later call does nothing.
//   In:  r3 maySkip: whether the player may break it off
//   Out: r3 = 1 when it was played
// (name unconfirmed)
H3_REPLACE_INT(821AAC60, intro_film_play_once, {
    constexpr uint32_t kIntroName = 0x8204E014, kFilmPath = 0x8204E048;
    const uint32_t maySkip = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    uint32_t wasPlayed = 0;
    if (Load8(kMainRequests) != 0)
    {
        Store8(frame.Address(0), 0);
        // The film has 60 pictures in a second; that is in its name
        Call(ctx, base, text_print_256, frame.Address(0), kFilmPath, kIntroName, 60u);
        Call(ctx, base, movie_play_with_options, frame.Address(0), kNone, (True(maySkip) ? 0x100u : 0u) | 222);
        // Once is enough
        Store8(kMainRequests, 0);
        wasPlayed = 1;
    }
    Store8(kIntroFilmIsOver, 1);
    return wasPlayed;
})

// Writes a text with numbers in wide letters into a place of a certain size.
//   In:  r3 out: gets the text
//        r4 size: how many letters fit
//        r5 format: what to write
//   Out: r3 = how many letters
H3_REPLACE_INT(821AB128, usprintf_s, {
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, format = ctx.r5.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 3);
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, crt_wide_print, out, size, kNone, format, moreArguments);
})

// Begins a new level in the use of the memory: remembers the borders as they are now, and tells who uses the free memory, so that they can
// take their part.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AC768, memory_enter_level, {
    constexpr uint32_t kLevelBytes = 20, kTakesPart = 0;  // (the second one: a function of the user)
    constexpr uint32_t kUsualAddresses = 0xA0000000;      // the same memory can be reached at several addresses; the free memory is used at these
    GuestFrame frame(ctx, base, 32);
    // Each level begins as a copy of the one below it {where the free memory begins, +4 where it ends, and what has been taken from it}
    const auto EnterLevel = [&] {
        const uint32_t level = Load32(kMemoryLevel), borders = kMemoryBegins + level * kLevelBytes;
        Copy(borders + kLevelBytes, borders, kLevelBytes);
        Store32(kMemoryLevel, level + 1);
        return borders + kLevelBytes;
    };
    const uint32_t borders = EnterLevel(), user = Load32(kMemoryUsers);
    uint32_t last = user;
    if (user != 0)
    {
        // Where the free memory begins and how large it is, both in one number of 64 bits
        const uint32_t begin = Load32(borders) | kUsualAddresses, end = Load32(borders + 4) | kUsualAddresses, range = frame.Address(0);
        Store32(range, begin);
        Store32(range + 4, end - begin);
        last = CallMethod(ctx, base, user, kTakesPart, h3::native::Whole{Load64(range)});
    }
    // A second level on top of it for what is left
    EnterLevel();
    return last;
})

// Ends a level in the use of the memory: the borders are again those of the level below. Who uses the free memory is told.
//   In:  r3 stage: which part of the program ends
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AC878, memory_leave_level, {
    const uint32_t stage = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t level = Load32(kMemoryLevel);
    const uint32_t levelBytes = level * 20;
    const uint32_t begin = Load32(kMemoryBegins + levelBytes);
    const uint32_t end = Load32(kMemoryEnds + levelBytes);
    const uint32_t levelBefore = level - 1;
    Store32(kMemoryLevel, levelBefore);
    // The innermost level is nobody's business
    if (stage == 6)
        return stage;
    const uint32_t bytesBefore = levelBefore * 20;
    const uint32_t beginBefore = Load32(kMemoryBegins + bytesBefore);
    const uint32_t endBefore = Load32(kMemoryEnds + bytesBefore);
    // Only the levels 4 to 6 have somebody who has to be told
    if ((level - 4) > 2)
        return stage;
    const uint32_t user = Load32(kMemoryUsers);
    if (user == 0)
        return 0;
    // Its second function: gives the memory back, and learns the borders of before
    const uint32_t sizeBefore = (endBefore | 0xA0000000) - (beginBefore | 0xA0000000);
    return CallMethod(ctx, base, user, 4,
        h3::native::Whole{uint64_t(begin | 0xA0000000) << 32 | ((end | 0xA0000000) - (begin | 0xA0000000))},
        h3::native::Whole{uint64_t(beginBefore | 0xA0000000) << 32 | sizeBefore}, end, 0xA0000000, endBefore, endBefore | 0xA0000000,
        sizeBefore);
})

// Copies what the processor held when the program crashed, for the report: the numbers in it, the kind of fault and where it was.
//   In:  r3 fault: what the system says about the crash
//        r4 out: gets the copy
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821ACB58, crash_copy_state, {
    const uint32_t fault = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (out == 0)
        return fault;
    Call(ctx, base, memory_fill, out, 0u, 2664u);
    if (fault == 0)
        return out;
    const uint32_t thread = Call(ctx, base, get_current_thread_id);
    Store32(out + 4, thread);
    // All numbers of the processor
    const uint32_t copied = Call(ctx, base, memory_copy, out + 8, Load32(fault + 4), 2624u);
    // What kind of crash it was, its flags, and where the program was
    Store32(out + 2632, Load32(Load32(fault)));
    Store32(out + 2636, Load32(Load32(fault) + 4));
    Store32(out + 2640, Load32(Load32(fault) + 12));
    const uint32_t record = Load32(fault);
    uint32_t lastResult = copied;
    // Up to four more numbers that the system tells about it
    const uint32_t count = Load32(record + 16);
    const uint32_t countHere = count >= 4 ? 4 : count;
    Store32(out + 2644, countHere);
    lastResult = Call(ctx, base, memory_copy, out + 2648, Load32(fault) + 20, countHere << 2);
    Barrier();
    // The copy is complete
    Exchange(base, out, 1u);
    return lastResult;
})

// Keeps the first crash that happens, and when it was. All later ones are left alone.
//   In:  r3 fault: what the system says about the crash
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821ACC40, crash_note_first, {
    constexpr uint32_t kTimeOfCrash = 0x827DAFCC, kIsTaken = 0x82949028;
    const uint32_t fault = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Barrier();
    const uint32_t isTaken = Exchange(base, kIsTaken, 1u);
    // Another thread was quicker
    if (isTaken != 0)
        return fault;
    const uint32_t isNoted = Load32(kCrashNote);
    Barrier();
    if (isNoted != 0)
        return fault;
    // Copy all registers, and only then say that the note is complete
    Call(ctx, base, crash_copy_state, fault, kCrashNote);
    Barrier();
    Exchange(base, kCrashNote, 1u);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kTimeOfCrash, now);
    return now;
})

// Writes the report about a crash into a file; also shows on the screen how far it is.
//   In:  r3 none: given back when it was done before
//        r4 facts: what the console says about the crash
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821ACF10, crash_send_report, {
    const uint32_t none = ctx.r3.u32, facts = ctx.r4.u32;
    constexpr uint32_t kPathFormat = 0x8203AF48, kWritingText = 0x8203B980, kDoneText = 0x8203B9A8, kFileName = 0x8203CFF8;
    constexpr uint32_t kMustNotWrite = 0x828A1EFD, kIsSending = 0x8319A3EC;
    constexpr uint32_t kLetters = 0x6000, kReferenceBytes = 272, kIsShown = 4;  // a bit for crash_dump_write
    GuestFrame frame(ctx, base, 25264);
    // A second crash while this report is made must not begin a new one
    if (Load8(kIsSending) != 0)
        return none;
    const uint32_t folder = frame.Address(0), name = frame.Address(32), path = frame.Address(64), file = frame.Address(336),
        text = frame.Address(608);
    Store8(file, 0);
    Call(ctx, base, memory_fill, file + 1, 0u, kReferenceBytes - 1);
    Store8(text, 0);
    Call(ctx, base, memory_fill, text + 1, 0u, kLetters - 1);
    const bool isShown = Load8(kCrashReportsAreShown) != 0 || Load8(kCrashReportsAreFull) != 0;
    Call(ctx, base, crash_report_get_folder, folder);
    Store8(kIsSending, 1);
    const auto Show = [&](uint32_t what) {
        Store8(text, 0);
        Call(ctx, base, text_append, text, what, kLetters);
        return Call(ctx, base, crash_show_text, text);
    };
    if (isShown)
        Show(kWritingText);
    // (They would go on forever)
    Call(ctx, base, controllers_stop_rumble);
    // The path of the report: folder, name, ending. An old report of this name goes away
    Call(ctx, base, sprintf_path, path, kPathFormat, folder, name, kFileName);
    uint32_t last = Call(ctx, base, file_reference_make, file, path, 0u);
    if (last != 0)
    {
        last = Call(ctx, base, file_exists, file);
        if (True(last))
            last = Call(ctx, base, file_delete, file);
    }
    // How much is written: 1 or 2; or 0, but only if the whole report is wanted
    if (const uint32_t howMuch = Load32(kReportsAreOff); Load8(kMustNotWrite) == 0 && (howMuch != 0 || Load8(kCrashReportsAreFull) != 0))
    {
        Call(ctx, base, sprintf_path, path, kPathFormat, folder, name, kFileName);
        last = Call(ctx, base, crash_dump_write, (howMuch <= 2 ? howMuch : 0) | (isShown ? kIsShown : 0), path, 0u, facts);
    }
    return isShown ? Show(kDoneText) : last;
})

// Makes sure that the folder for reports about crashes is there.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AD158, crash_folder_prepare, {
    constexpr uint32_t kPathFormat = 0x8203BA04;
    GuestFrame frame(ctx, base, 880);
    Call(ctx, base, crash_report_get_folder, frame.Address(544));
    Store8(frame.Address(272), 0);
    Call(ctx, base, sprintf_path, frame.Address(272), kPathFormat, frame.Address(544), frame.Address(576));
    // Is there something with the name of this folder?
    const uint32_t reference = Call(ctx, base, file_reference_make, frame.Address(0), frame.Address(272), 1u);
    if (reference == 0)
        return 0;
    const uint32_t isThere = Call(ctx, base, file_exists, frame.Address(0));
    if (True(isThere))
        return isThere;
    // Something else has its name: away with it
    Call(ctx, base, folder_make_all, frame.Address(0));
    return Call(ctx, base, file_create, frame.Address(0));
})

// Writes a text with numbers, as printf does, into a place for the name of a file (260 letters).
//   In:  r3 out: gets the text
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(821AD408, sprintf_path, {
    const uint32_t out = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, out, 259u, format, moreArguments);
    Store8(out + 259, 0);
    return out;
})

// Writes a text with numbers, as printf does, into a place of 1156 letters.
//   In:  r3 out: gets the text
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(821AD470, sprintf_1156, {
    const uint32_t out = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, out, 1155u, format, moreArguments);
    Store8(out + 1155, 0);
    return out;
})

// Writes a text with numbers behind another one in a place of 1156 letters.
//   In:  r3 text: the text that gets longer
//        r4 format: what to write
//   Out: r3 = the text
H3_REPLACE_INT(821AD4D8, csnzappendf_1156, {
    const uint32_t text = ctx.r3.u32, format = ctx.r4.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kRoom = 1156;
    // Find the end. If the text is full already the new one gets no room
    uint32_t length = 0;
    while (length < kRoom && Load8(text + length) != 0)
        ++length;
    const uint32_t end = text + length, room = kRoom - length;
    // Write the new text there. The last place is always kept for the 0 that ends the text
    Call(ctx, base, text_format_values, end, room - 1, format, moreArguments);
    Store8(end + room - 1, 0);
    return text;
})

// Used when something with a file went wrong: puts together a text with the name of the file and the number of the error. In this
// version of the game nobody gets the text.
//   In:  r3 what: what was tried
//        r4 the file
//        r5 second: a second file, or 0
//        r6 isQuiet: 1 when nothing is to be said
//   Out: r3 = 0
H3_REPLACE_INT(821AEAC0, file_error_report, {
    constexpr uint32_t kTwoFilesFormat = 0x8203BB00, kOneFileFormat = 0x8203BB10, kNumberFormat = 0x8203BB1C;
    const uint32_t what = ctx.r3.u32, file = ctx.r4.u32, second = ctx.r5.u32, isQuiet = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2144);
    // The number of the last error
    const uint32_t error = Call(ctx, base, get_last_error_thunk);
    // Not if this thread or the caller wants to be quiet
    if (Load8(549 + Load32(ctx.r13.u32)) == 0 && !True(isQuiet))
    {
        if (second != 0)
        {
            const uint32_t text = frame.Address(48);
            const uint32_t name = file + 8;
            Call(ctx, base, text_print_limited, text, 1024u, kTwoFilesFormat, what, name, second + 8);
            // (The text isn't shown anywhere: that was only in the version for the makers)
            Call(ctx, base, text_print_limited, frame.Address(1072), 1024u, kNumberFormat, error);
            Call(ctx, base, set_last_error_thunk, 0u);
            return 0;
        }
        const uint32_t textOfOne = frame.Address(48);
        const uint32_t nameOfOne = file + 8;
        Call(ctx, base, text_print_limited, textOfOne, 1024u, kOneFileFormat, what, nameOfOne);
        Call(ctx, base, text_print_limited, frame.Address(1072), 1024u, kNumberFormat, error);
    }
    Call(ctx, base, set_last_error_thunk, 0u);
    return 0;
})

// Says where bytes go that are read into memory.
//   In:  r3 the target
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821AF008, memory_target_set_range, {
    const uint32_t target = ctx.r3.u32;
    const uint64_t range = ctx.r4.u64;
    Store64(target + 8, range);
    return 1;
})

// Puts bytes behind those that are there already, when there is room for them.
//   In:  r3 target: {.., +4 bytes used, +8 where it begins, +12 how large it is}
//        r5 out: gets where they lie now, may be 0
//   Out: r3 = 1 when they fitted
// (name unconfirmed)
H3_REPLACE_INT(821AF018, memory_target_append, {
    const uint32_t target = ctx.r3.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t bytes = ctx.r4.u64;
    GuestFrame frame(ctx, base, 48);
    Store64(callersPlace + 24, bytes);
    const uint32_t size = Load32(callersPlace + 28);
    const uint32_t used = Load32(target + 4);
    if ((used + size) > Load32(target + 12))
        // No room
        return 0;
    const uint64_t range = Load64(target + 8);
    const uint32_t from = Load32(callersPlace + 24);
    const uint32_t begin = uint32_t(range >> 32);
    const uint32_t to = used + begin;
    Call(ctx, base, memory_copy, to, from, size);
    if (out != 0)
        Store64(out, uint64_t(to) << 32 | size);
    Store32(target + 4, size + Load32(target + 4));
    return 1;
})

// Takes bytes of a file as they come and keeps only those that somebody wants: a list says which pieces of the file are wanted, and they
// are put one behind the other.
//   In:  r3 target: {.., +4 the list {.., +4 how many pieces, +8 the pieces {where in the file, +4 how many bytes}}, +8 where they go, ..,
//          +16 how far the file has been read}
//        r4 (64 bits) bytes: {where the new bytes are, how many}
//        r5 out: gets the bytes back, may be 0
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821AF0E0, scattered_target_append, {
    const uint32_t target = ctx.r3.u32, out = ctx.r5.u32, callersPlace = ctx.r1.u32;
    const uint64_t bytes = ctx.r4.u64;
    const uint32_t from = uint32_t(bytes >> 32), size = uint32_t(bytes);
    GuestFrame frame(ctx, base, 96);
    Store64(callersPlace + 24, bytes);  // (as the original does)
    uint32_t before = 0;                       // how many bytes the pieces before this one have
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(target + 4) + 4)); ++i)
    {
        // What do this piece and the new bytes have in common? From the later beginning to the earlier end
        const uint32_t piece = Load32(Load32(target + 4) + 8) + i * 8, position = Load32(target + 16);
        const uint32_t pieceBegin = Load32(piece), pieceEnd = pieceBegin + Load32(piece + 4), bytesEnd = position + size;
        const uint32_t begin = pieceBegin <= position ? position : pieceBegin, end = pieceEnd > bytesEnd ? bytesEnd : pieceEnd;
        if (begin < end)
            Call(ctx, base, memory_copy, Load32(target + 8) + before + (begin - pieceBegin), from + (begin - position), end - begin);
        before += Load32(piece + 4);
    }
    if (out != 0)
        Store64(out, bytes);
    // That is how far we have come
    Store32(target + 16, Load32(target + 16) + size);
    return 1;
})

// Tells whether all bytes of the file have come.
//   In:  r3 the target
//        r4 out: gets an empty piece of memory when it is full, may be 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AF1D0, scattered_target_is_full, {
    const uint32_t target = ctx.r3.u32, out = ctx.r4.u32;
    if (out != 0 && Load32(target + 16) >= Load32(target + 20))
    {
        Store32(out, 0);
        Store32(out + 4, 0);
    }
    return (Load32(target + 16) >= Load32(target + 20) ? 1u : 0u);
})

// Prepares the reading of several pieces of a file: takes memory for each one from a store, and 128 KB more to read into.
//   In:  r3 reader: the reader {.., +4 the memory for each piece, .., +512 how many, +516 the tables, .., +572 where to read into, +576
//          how much of that}
//        r4 store: where the 128 KB come from
//        r5 (64 bits) pieces: {how many, where they are described, 16 bytes each}: the ways in which pages can be packed
//        r6 pieceStore: where the memory for the pieces comes from
//        r7 (64 bits) tables: {how many, where}: the tables of the pages that are read in parts; only noted
//   Out: r3 = where to read into
// (name unconfirmed)
H3_REPLACE_INT(821AF210, pieces_reader_begin, {
    const uint32_t reader = ctx.r3.u32, store = ctx.r4.u32, pieceStore = ctx.r6.u32, callersPlace = ctx.r1.u32;
    constexpr uint32_t kTakeMemory = 0, kPlaceInSource = 0x8203BB24, kReadBytes = 0x20000, kPieceBytes = 16;
    const uint64_t pieces = ctx.r5.u64, tables = ctx.r7.u64;
    const h3::native::Whole wholePieces{pieces}, wholePieceStore{ctx.r6.u64}, wholeTables{tables};  // (stay in their registers)
    GuestFrame frame(ctx, base, 64);
    Store64(callersPlace + 32, pieces);
    Store64(reader + 516, tables);
    const uint32_t count = Load32(callersPlace + 32), first = Load32(callersPlace + 36);
    // Take memory for each piece
    Store32(reader + 512, count);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        Store32(reader + 4 + i * 4, CallMethod(ctx, base, pieceStore, kTakeMemory, first + i * kPieceBytes, wholePieces, wholePieceStore,
            wholeTables));
    // And 128 KB to read into
    const uint32_t place = CallMethod(ctx, base, store, kTakeMemory, kReadBytes, kPlaceInSource);
    Store64(reader + 572, uint64_t(place) << 32 | kReadBytes);
    return place;
})

// Looks into the list of blocks that are kept in memory for one with this check sum and place. The list is sorted, so half of it can be
// left out at each step.
//   In:  r3 list: {16,384 entries of 24 bytes, +393,216 how many, +393,220 where the memory begins, +393,224 how large it is}
//        r4 the file
//        r5 the block
//        r6 out: gets where it lies and how long it is
//   Out: r3 = 1 when it was found
// (name unconfirmed)
H3_REPLACE_INT(821AF5E0, kept_blocks_find, {
    const uint32_t list = ctx.r3.u32, file = ctx.r4.u32, block = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEntrySize = 24, kKeySize = 16;
    // What is looked for: file, place and check sum. An entry begins with the same {.., +16 where it lies, +20 how long it is}
    const uint32_t wanted = frame.Address(0);
    Store32(wanted, Load32(file + 12));
    Store32(wanted + 4, Load32(file + 20) + Load32(block + 8));
    Store32(wanted + 8, Load32(block + 12));
    Store32(wanted + 12, Load32(block + 16));
    // Find the first entry that isn't smaller: compare the one in the middle, and go on in the half where it must be
    const uint32_t count = Load32(list + 393216);
    uint32_t entry = list;
    for (uint32_t left = count; int32_t(left) > 0;)
    {
        const uint32_t half = left / 2, middle = entry + half * kEntrySize;
        if (int32_t(CompareBytes(middle, wanted, kKeySize)) < 0)
        {
            entry = middle + kEntrySize;
            left -= half + 1;
        }
        else
            left = half;
    }
    // Is it really the same one?
    if (entry == list + count * kEntrySize || CompareBytes(entry, wanted, kKeySize) != 0)
        return 0;
    // And does it still lie in the memory that is kept?
    const uint32_t memory = Load32(list + 393220), memoryEnd = memory + Load32(list + 393224), begin = Load32(entry + 16),
        end = begin + Load32(entry + 20);
    if (begin < memory || begin > memoryEnd || end < memory || end > memoryEnd)
        return 0;
    // Tell the caller where it is
    Store32(out, begin);
    Store32(out + 4, Load32(entry + 20));
    return 1;
})

// Notes that a block lies in memory now: file, place, check sum, and where. The borders of the memory that is kept grow with it.
//   In:  r3 the list, see kept_blocks_find
//        r4 the file
//        r5 the block
// (name unconfirmed)
H3_REPLACE_INT(821AF798, kept_blocks_add, {
    const uint32_t list = ctx.r3.u32, file = ctx.r4.u32, block = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t range = ctx.r6.u64;
    Store64(callersPlace + 40, range);
    const uint32_t count = Load32(list + 393216);
    // The list is full
    if (count == 0x4000)
        return ctx.r3.u32;
    Store32(list + 393216, count + 1);
    const uint32_t entryBytes = count * 24;
    const uint32_t entry = entryBytes + list;
    Store32(entry + 4, Load32(file + 20) + Load32(block + 8));
    Store32(entry + 8, Load32(block + 12));
    Store32(entry + 12, Load32(block + 16));
    const uint32_t fileNumber = Load32(file + 12);
    Store64(entry + 16, range);
    Store32(entry, fileNumber);
    if (Load32(list + 393224) == 0)
        Store64(list + 393220, range);
    const uint32_t begin = Load32(callersPlace + 40);
    // The kept memory begins earlier now
    if (Load32(list + 393220) > begin)
    {
        const uint32_t keptSize = Load32(list + 393224);
        const uint32_t keptBegin = Load32(list + 393220);
        Store64(list + 393220, uint64_t(begin) << 32 | (keptSize - begin + keptBegin));
    }
    const uint32_t size = Load32(callersPlace + 44);
    const uint32_t keptBegin2 = Load32(list + 393220);
    if ((Load32(list + 393224) + keptBegin2) >= (size + begin))
        return ctx.r3.u32;
    Store64(list + 393220, uint64_t(keptBegin2) << 32 | (size - keptBegin2 + begin));
    return ctx.r3.u32;
})

// Takes care of the blocks that are kept when a part of the memory is needed for something else. What lies in the part that stays is
// moved together at its beginning, as far as there is room.
//   In:  r3 the list, see kept_blocks_find {.., +393216 how many, +393220 where the memory begins, +393224 how large it is, +393228
//          how many blocks were moved}
//        r5 the part of the memory that stays: where it begins (upper 32 bits), and how large it is (lower 32 bits)
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AF880, kept_blocks_shrink_to, {
    const uint32_t list = ctx.r3.u32, callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t range = ctx.r5.u64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    Store64(callersPlace + 32, range);
    constexpr uint32_t kEntrySize = 24;
    const uint32_t countAt = list + 393216, keptAt = list + 393220, keptSizeAt = list + 393224, movedAt = list + 393228;
    const uint32_t begin = uint32_t(range >> 32), size = uint32_t(range), end = begin + size;
    if (Load32(keptSizeAt) == 0)
        return list;
    // Nothing is to be done when all of it can stay
    const auto Stays = [&](uint32_t address) { return address >= begin && address <= end; };
    if (Stays(Load32(keptAt)) && Stays(Load32(keptAt) + Load32(keptSizeAt)))
        return list;
    // The blocks in front of the new beginning have to go: move them behind the others, as long as there is room
    uint32_t result = list;
    if (Load32(keptAt) < begin)
        while (Load32(movedAt) < Load32(countAt))
        {
            // {.., +16 where, +20 size}
            const uint32_t entry = list + Load32(movedAt) * kEntrySize, from = Load32(entry + 16), bytes = Load32(entry + 20);
            const uint32_t to = Load32(keptAt) + Load32(keptSizeAt);
            if (from >= begin || end - to < bytes)
                break;
            Store32(keptSizeAt, Load32(keptSizeAt) + bytes);
            result = Call(ctx, base, memory_copy, to, from, bytes);
            Store32(entry + 16, to);
            Store32(entry + 20, bytes);
            Store32(movedAt, Load32(movedAt) + 1);
        }
    // From now on only the part that both have in common is kept: from the later beginning to the earlier end
    const uint32_t newBegin = std::max(Load32(keptAt), begin), newEnd = std::min(Load32(keptAt) + Load32(keptSizeAt), end);
    Store32(keptAt, newBegin);
    Store32(keptSizeAt, newEnd - newBegin);
    return result;
})

// Sets all numbers of the object that loads the data of a level to 0 or "none" when it is made.
//   In:  r3 loader: the object
//   Out: r3 = the object
H3_REPLACE_INT(821B0230, level_data_loader_clear_members, {
    const uint32_t loader = ctx.r3.u32, callersPlace = ctx.r1.u32;  // (the second one: where a function can keep its arguments)
    GuestFrame frame(ctx, base, 32);
    // The original keeps these on its stack
    Store32(callersPlace + 20, loader);
    for (uint32_t at = 0; at <= 16; at += 4)
        Store32(frame.Address(at), 0);
    Store32(frame.Address(20), loader + 108);
    Store32(frame.Address(24), loader + 208);
    const auto Clear = [&](uint32_t begin, uint32_t end) {
        for (uint32_t at = begin; at < end; at += 4)
            Store32(loader + at, 0);
    };
    // Nothing is open and nothing is asked for; no work in the background, no times, no parts of the memory
    Clear(24, 32);
    Clear(36, 52);
    Clear(120, 176);
    Clear(212, 268);
    // Nothing is being read
    Clear(284, 292);
    Store16(loader + 296, 0);
    Clear(320, 324);
    Store8(loader + 416, 0);
    Clear(420, 428);
    Store8(loader + 512, 0);
    Clear(516, 524);
    // Three places for files
    constexpr uint32_t kPlaces = 544, kPlaceBytes = 56, kPlaceCount = 3;
    for (uint32_t i = 0; i < kPlaceCount; ++i)
    {
        const uint32_t place = kPlaces + i * kPlaceBytes;
        Clear(place, place + 32);
        Clear(place + 40, place + 52);
    }
    // No file and no level
    Clear(712, 716);
    for (uint32_t at = 716; at <= 724; at += 4)
        Store32(loader + at, kNone);
    Clear(728, 736);
    return loader;
})

// Is told when the main part of the program gives a piece of memory back: makes it writable again and looks which blocks can be kept.
//   In:  r3 loader: the object
//        r5 range: {where the piece begins, how many bytes}, both in one register
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B03A0, level_data_loader_memory_given_back, {
    const uint32_t loader = ctx.r3.u32;
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t range = ctx.r5.u64;  // {where it begins, how many bytes}, both in one register
    GuestFrame frame(ctx, base, 32);
    const uint32_t keepsBlocks = Load8(loader + 570885);
    Store64(callersPlace + 32, range);
    // Only if blocks are kept at all
    if (keepsBlocks == 0)
        return loader;
    // 4: reading and writing
    Call(ctx, base, XPhysicalProtect, Load32(callersPlace + 32), Load32(callersPlace + 36), 4u);
    return Call(ctx, base, kept_blocks_shrink_to, loader + 0x2B2F4, 0u, h3::native::Whole{ range });
})

// Ends the loading of level data when a level is left: stops all reading, gives back the data that was loaded, forgets the open files,
// and sorts the list of the blocks that can be kept for the next level.
//   In:  r3 loader: the object
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821B1658, level_data_loader_close_level, {
    const uint32_t loader = ctx.r3.u32;
    constexpr uint32_t kPiecesOfPart = 0x8203BBF8, kPiecesOfShared = 0x8203BBFC, kGiveBack = 0x8203BC54;
    // Parts of the loader. The cache begins with what it wishes to read; the blocks begin with the table of all requests
    constexpr uint32_t kCache = 0x2AD00, kBlocks = kCache + 8, kOthers = kCache + 292, kMemory = 0x2B0A0, kShared = 0x2B0F4;
    constexpr uint32_t kWorkSignal = 0x2AFCC, kReadSignal = 0x2B078, kIsStopping = 176096, kIsStopping2 = 176132;
    constexpr uint32_t kKept = 0x2B30C, kKeptCount = 570124, kKeptBytes = 24;
    constexpr uint32_t kIsLoaded = 3;  // from this state on the data of a request is in memory
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t cache = loader + kCache, blocks = loader + kBlocks;
    const auto Clear = [&](std::initializer_list<uint32_t> places) {
        for (const uint32_t place : places)
            Store32(loader + place, 0);
    };

    // Wait until nobody reads any more
    Call(ctx, base, signal_take_all_places, loader + kReadSignal);
    Store32(loader + kReadSignal + 12, 0);
    Call(ctx, base, signal_release_as_often_as_needed, loader + kReadSignal);
    Call(ctx, base, signal_take_all_places, loader + kWorkSignal);
    // What still waits for being read isn't needed
    Store8(loader + kIsStopping, 1);
    Store8(loader + kIsStopping2, 1);
    Call(ctx, base, resource_loader_drop_wish_list, cache);
    Call(ctx, base, waiting_jobs_cancel, cache, 1u);
    Call(ctx, base, signal_release_as_often_as_needed, loader + kWorkSignal);
    Store8(loader + kIsStopping, 0);
    Store8(loader + kIsStopping2, 0);
    Call(ctx, base, cache_control_release_level, cache + 108, cache + 208);
    Call(ctx, base, block_store_finish, blocks, cache + 4);

    // Give back all data that is in memory: go through all requests {.., +3 (byte) the state, .., +12 where the data is}
    const uint32_t giver = frame.Address(8), found = frame.Address(16), walk = frame.Address(20);
    Store32(giver + 4, loader);
    Store32(giver, kGiveBack);
    Store32(walk + 8, kNone);
    Store32(walk + 4, kNone);
    Store32(walk, Load32(blocks));
    const auto NextRequest = [&] {
        Store32(found, Call(ctx, base, data_iterator_next, walk));
        return Load32(found) != 0;
    };
    while (NextRequest())
    {
        const uint32_t request = Load32(walk + 4), entry = Element(Load32(blocks), request, 20);
        if (Load8(entry + 3) >= kIsLoaded)
            CallMethod(ctx, base, giver, 0, request, h3::native::Whole{Load64(entry + 12)});
    }
    // The second file, and the blocks that several levels share
    Call(ctx, base, data_store_close_second_map, loader);
    Call(ctx, base, loader_forget_shared_blocks, loader);

    // Go through all pieces in the memory for graphics {the functions, +4 the list, +8 how far, +12 (byte) which of two halves}
    constexpr uint32_t kWhichHalf = 570908, kNext = 0;
    const uint32_t piece = frame.Address(4), pieces = frame.Address(32), others = frame.Address(48);
    Store32(pieces, kPiecesOfPart);
    Store32(pieces + 8, 0);
    Store32(pieces + 4, Load32(Load32(Load32(loader + 36) + 12) + Signed16(Load32(loader + 40)) * 8 + 4));
    Store8(pieces + 12, Load8(loader + kWhichHalf));
    while (True(CallMethod(ctx, base, pieces, kNext, piece)))
        Call(ctx, base, resource_cache_remove_both_parts, cache, Load32(piece));
    // And those in the other memory
    Store32(others + 12, 0);
    Store8(others + 8, Load8(loader + kWhichHalf));
    Store32(others + 4, loader + kShared);
    Store32(others, kPiecesOfShared);
    while (True(CallMethod(ctx, base, others, kNext, piece, 0u)))
    {
        const uint32_t block = Load32(piece);
        Call(ctx, base, cache_block_release, blocks, block);
        Call(ctx, base, datum_delete, Load32(blocks), block);
        Call(ctx, base, datum_delete, Load32(loader + kOthers), block);
    }
    // The users of this memory have to know it
    if (Load8(loader + 570768) != 0)
        Call(ctx, base, memory_stage_tell_users);

    // No file is open, and nothing is counted
    for (uint32_t i = 0; i < 6; ++i)
        Store8(loader + 0x8B59D + i * 20, 0);
    Clear({ 175308, 175312 });
    Call(ctx, base, resource_cache_dispose, cache);
    Clear({ kShared, kShared + 4, kShared + 8 });
    Call(ctx, base, data_dispose, Load32(loader + 176368));
    Call(ctx, base, data_dispose, Load32(loader + 176364));
    Clear({ 176352, 176348, 176360, 176356, 570652 });
    // Give the memory itself back
    const auto Free = [&](uint32_t place) { CallMethod(ctx, base, loader + kMemory, 4, Load32(loader + place)); };
    Free(570712);
    Clear({ 570712, 570716, 175304, 175288, 175284 });
    Store8(loader + 175292, 0);
    Store32(loader + 175280, kNone);
    Free(175264);
    Clear({ 175264, 175268 });
    Free(175260);
    Clear({ 175260, 175256 });
    // No requests, and the blocks that are kept in order for the next level
    Call(ctx, base, level_data_requests_clear, loader);
    Store32(loader + 40, kNone);
    const uint32_t compare = frame.Address(0);
    Store8(compare, 0);
    Clear({ 176300, 176304, 176292, 176296 });
    const uint32_t kept = loader + kKept, keptEnd = kept + Load32(loader + kKeptCount) * kKeptBytes;
    const uint32_t last = Call(ctx, base, kept_blocks_sort_by_place, kept, keptEnd, uint32_t(int32_t(keptEnd - kept) / int32_t(kKeptBytes)),
        uint32_t(Load8(compare)));
    Clear({ 570136 });
    // One level less in the use of the memory
    Store32(kMemoryLevel, Load32(kMemoryLevel) - 1);
    Clear({ 176308, 176312 });
    return last;
})

// Forgets everything that was asked for, and closes the table of requests.
//   In:  r3 loader: the object that loads the data of a level {.., +176336 the table of requests}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821B23D0, level_data_requests_clear, {
    const uint32_t loader = ctx.r3.u32;
    constexpr uint32_t kRequestBytes = 28, kIsForMenu = 1;
    GuestFrame frame(ctx, base, 64);
    const auto Requests = [&] { return Load32(loader + 176336); };
    const uint32_t foundAt = frame.Address(0), walk = frame.Address(4);
    BeginTableSearch(walk, Requests());
    while (true)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next, walk);
        Store32(foundAt, found);
        if (found == 0)
            break;
        // The request for the pictures of the menu goes, too
        const uint32_t request = Load32(walk + 4);
        if ((Load16(Element(Requests(), request, kRequestBytes) + 2) & kIsForMenu) != 0)
            Store32(kLevelCopyWanted, kNone);
        Call(ctx, base, datum_delete, Requests(), request);
    }
    // Nothing can be put into the table now
    Store32(loader + 176332, 0);
    Store8(Requests() + 41, 0);
    // Nothing is being loaded
    for (uint32_t at : { 76u, 80u, 84u, 344u })
        Store32(loader + at, kNone);
    for (uint32_t at : { 88u, 348u, 607u })
        Store8(loader + at, 0);
    return 0;
})

// Notes up to where the memory for reading is filled.
//   In:  r3 loader: the object
//        r5 out: gets the filled part
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821B2A58, read_memory_set_end, {
    const uint32_t loader = ctx.r3.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t bytes = ctx.r4.u64;
    Store64(callersPlace + 24, bytes);
    const uint32_t begin = Load32(loader + 175296);
    const uint32_t size = Load32(callersPlace + 28);
    const uint32_t from = Load32(callersPlace + 24);
    // The range is given as {begin, size}; what counts here is where it ends
    const uint32_t sizeBefore = size - begin;
    const uint32_t filled = sizeBefore + from;
    Store64(loader + 175304, uint64_t(begin) << 32 | filled);
    Store64(loader + 175312, uint64_t(begin) << 32 | filled);
    Store64(out, uint64_t(begin) << 32 | filled);
    return 1;
})

// Makes sure that a number of bytes is free in the memory for reading. If they aren't, it waits until some of the reading is over.
//   In:  r3 loader: the object
//        r4 out: gets the free part
//        r5 needed: at least so many bytes
//        r6 wanted: so many would be good
//   Out: r3 = 1 when there is enough
// (name unconfirmed)
H3_REPLACE_INT(821B2AB0, read_memory_get_room, {
    const uint32_t loader = ctx.r3.u32, out = ctx.r4.u32, needed = ctx.r5.u32, wanted = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // the free memory: where it begins, how much there is in all, where it ends
    constexpr uint32_t kFree = 175296, kSize = 175300, kFreeEnd = 175320;
    constexpr uint32_t kStages = 0x8B580, kStageSize = 20, kStageCount = 6, kEndWork = 8;
    // More than the whole memory can never be free
    if (needed > Load32(loader + kSize))
        return 0;
    const auto Room = [&] { return Load32(loader + kFreeEnd) - Load32(loader + kFree); };
    uint32_t room = Room();
    while (room < needed)
    {
        // Not enough: help the last stage that has something to do; it is the nearest to being done {.., +16 (byte) 1 if somebody works on it,
        // +20 what it does, .., +28 who does it}
        for (uint32_t i = kStageCount; i-- > 0;)
        {
            const uint32_t stage = loader + kStages + i * kStageSize, work = Load32(stage + 20);
            if (work == 0)
                continue;
            if (Load8(stage + 16) == 0)
                Call(ctx, base, work_step_give_back_memory, loader + kStages, i, work);
            else
                CallMethod(ctx, base, Load32(stage + 28), kEndWork, work);
            break;
        }
        // Did it help? If nothing changes any more, there is no hope
        const uint32_t roomNow = Room();
        if (roomNow == room)
            return 0;
        room = roomNow;
    }
    // Pieces of memory {where, how much}: what is wanted, and what there is
    const auto NotePiece = [&](uint32_t at, uint32_t size) {
        Store32(at, Load32(loader + kFree));
        Store32(at + 4, size);
    };
    NotePiece(loader + 175304, std::min(wanted, Load32(loader + kSize)));
    NotePiece(loader + 175312, std::min(wanted, room));
    NotePiece(out, std::min(wanted, room));
    return 1;
})

// Says which bytes the loading waits for next.
//   In:  r3 loader: the object
// (name unconfirmed)
H3_REPLACE_INT(821B2CC8, read_memory_set_wanted_range, {
    const uint32_t loader = ctx.r3.u32;
    const uint64_t range = ctx.r4.u64;
    Store64(loader + 175332, range);
    Store8(loader + 175328, 0);
    return ctx.r3.u32;
})

// Says that nothing is in the memory for reading.
//   In:  r3 loader: the object
//        r4 out: gets the empty part
// (name unconfirmed)
H3_REPLACE_INT(821B2D00, read_memory_clear, {
    const uint32_t loader = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // All three parts begin at the start of the memory and have no size: what is read, what is waiting, and the answer
    const uint32_t begin = Load32(loader + 175296);
    const uint32_t size = begin - begin;
    Store64(loader + 175312, uint64_t(begin) << 32 | size);
    Store64(loader + 175304, uint64_t(begin) << 32 | size);
    Store64(out, uint64_t(begin) << 32 | size);
    return ctx.r3.u32;
})

// Finds out which files of the level a group of parts needs, and calls a function for each one.
//   In:  r3 caller: {.., +8 the level, +12 which file}
//        r4 zone: the group of parts, or none
//        r5 priority: handed on
//        r6 visitor: the object with the function to call
//   Out: r3 = 1, or 0 when the function said to stop
// (name unconfirmed)
H3_REPLACE_INT(821B30C8, zone_requests_for_each_file, {
    constexpr uint32_t kMarkBytes = 2500, kEntrySize = 44, kFileSize = 64;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole priority{ ctx.r5.u64 };
    const uint32_t caller = ctx.r3.u32, zone = ctx.r4.u32, visitor = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2592);
    const uint32_t header = Load32(Load32(Load32(caller + 8) + 12) + Signed16(Load32(caller + 12)) * 8 + 4);
    // One bit for each block of the level: is it needed?
    const uint32_t marking = frame.Address(0), marks = frame.Address(16);
    Call(ctx, base, memory_fill, marks, 0u, kMarkBytes);
    Store32(marking, zone);
    Store32(marking + 4, header);
    Store32(marking + 8, marks);
    Store32(marking + 12, 0);
    if (zone != kNone)
    {
        // Look for the group {.., +12 its name, ..}. The list is sorted, so half of it can be left out at each step
        uint32_t group = Load32(header + 456);
        for (uint32_t left = Load32(header + 452); int32_t(left) > 0;)
        {
            const uint32_t half = left / 2, middle = group + half * kEntrySize;
            if (int32_t(Load32(middle + 12)) < int32_t(zone))
            {
                group = middle + kEntrySize;
                left -= half + 1;
            }
            else
                left = half;
        }
        // Mark all blocks that this group needs
        if (Load32(group + 12) == zone)
            Call(ctx, base, resource_mark_with_dependents, marking, group);
    }
    // Now all files of the level {.., +12 the block, +16 (2 bytes) the upper half of its handle}: call the function for those whose bit is there
    uint32_t goesOn = 1;
    for (uint32_t i = 0; True(goesOn) && int32_t(i) < int32_t(Load32(header + 88)); ++i)
    {
        const uint32_t file = Load32(header + 92) + i * kFileSize, block = Load32(file + 12), salt = SignedShort(file + 16);
        if (salt == kNone || block == kNone)
            continue;
        if ((Load32(marks + (block & 0xFFFF) / 32 * 4) & ShiftBit(block & 31)) != 0)
            goesOn = CallMethod(ctx, base, visitor, 0, priority, salt << 16 | i);
    }
    return goesOn;
})

// Sorts the list of kept blocks by where they lie in memory: large pieces are parted in two again and again, small ones are sorted by
// moving entries. After too many partings another way is used that is never slow.
//   In:  r3 first: the first entry
//        r4 end: behind the last one
//        r5 depth: how often it may be parted
//        r6 compare: (byte) not used; the comparison is built in
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B4520, kept_blocks_sort_by_place, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32, depth = ctx.r5.u32, compare = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kEntrySize = 24, kPlace = 16;  // an entry: {.., +16 the place, ..}
    constexpr int32_t kShortRow = 32;
    const auto CountOf = [](uint32_t from, uint32_t to) { return int32_t(to - from) / int32_t(kEntrySize); };
    uint32_t begin = first, last = end, answer = first;
    int32_t count = CountOf(begin, last);
    for (int32_t partingsLeft = int32_t(depth); count > kShortRow; count = CountOf(begin, last))
    {
        // Parted too often: sort it as a heap. First make a heap of it: begin in the middle and go to the front
        if (partingsLeft <= 0)
        {
            for (int32_t i = count / 2 - 1; i >= 0; --i)
            {
                const uint32_t entry = begin + uint32_t(i) * kEntrySize;
                Call(ctx, base, kept_blocks_heap_put_by_place, begin, uint32_t(i), uint32_t(count), h3::native::Whole{Load64(entry)},
                    h3::native::Whole{Load64(entry + 8)}, h3::native::Whole{Load64(entry + 16)}, compare);
            }
            return Call(ctx, base, kept_blocks_heap_sort_by_place, begin, last, compare);
        }
        // Part it: small ones to the left, large ones to the right. It gives back where the left part ends and where the right one begins;
        // those between them are equal
        const uint32_t parts = frame.Address(0);
        Call(ctx, base, kept_blocks_part_by_place, parts, begin, last);
        const uint32_t leftEnd = Load32(parts), rightBegin = Load32(parts + 4);
        // The smaller part is sorted now, the other one in the next turn. The number of partings is multiplied with 3/4 each time
        partingsLeft = partingsLeft / 2 + partingsLeft / 4;
        if (CountOf(begin, leftEnd) < CountOf(rightBegin, last))
        {
            answer = Call(ctx, base, kept_blocks_sort_by_place, begin, leftEnd, uint32_t(partingsLeft), compare);
            begin = rightBegin;
        }
        else
        {
            answer = Call(ctx, base, kept_blocks_sort_by_place, rightBegin, last, uint32_t(partingsLeft), compare);
            last = leftEnd;
        }
    }
    // A short row: put each entry between those that are in order already. (One entry alone is in order)
    if (count <= 1)
        return answer;
    for (uint32_t entry = begin + kEntrySize; entry != last; entry += kEntrySize)
    {
        const uint32_t place = Load32(entry + kPlace);
        uint32_t target = entry;
        if (place < Load32(begin + kPlace))
            target = begin;
        else
            while (place < Load32(target - kEntrySize + kPlace))
                target -= kEntrySize;
        if (target == entry)
            continue;
        // The entries between move on by one
        Call(ctx, base, kept_blocks_exchange_halves, target, entry, entry + kEntrySize);
        answer = target;
    }
    return answer;
})

// Sorts the list of kept blocks by file, place and check sum, in the same way as the one by place.
//   In:  r3 first: the first entry
//        r4 end: behind the last one
//        r5 depth: how often it may be parted
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B4750, kept_blocks_sort_by_file, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32, depth = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kEntrySize = 24;
    constexpr int32_t kShortRow = 32;
    const auto CountOf = [](uint32_t from, uint32_t to) { return int32_t(to - from) / int32_t(kEntrySize); };
    uint32_t begin = first, last = end, answer = first;
    int32_t count = CountOf(begin, last);
    for (int32_t partingsLeft = int32_t(depth); count > kShortRow; count = CountOf(begin, last))
    {
        // Parted too often: sort it as a heap. First make a heap of it: begin in the middle and go to the front
        if (partingsLeft <= 0)
        {
            for (int32_t i = count / 2 - 1; i >= 0; --i)
            {
                const uint32_t entry = begin + uint32_t(i) * kEntrySize;
                Call(ctx, base, kept_blocks_heap_put_by_file, begin, uint32_t(i), uint32_t(count), h3::native::Whole{Load64(entry)},
                    h3::native::Whole{Load64(entry + 8)}, h3::native::Whole{Load64(entry + 16)});
            }
            return Call(ctx, base, kept_blocks_heap_sort_by_file, begin, last);
        }
        // Part it: small ones to the left, large ones to the right. It gives back where the left part ends and where the right one begins;
        // those between them are equal
        const uint32_t parts = frame.Address(0);
        Call(ctx, base, kept_blocks_split_by_file, parts, begin, last);
        const uint32_t leftEnd = Load32(parts), rightBegin = Load32(parts + 4);
        // The smaller part is sorted now, the other one in the next turn. The number of partings is multiplied with 3/4 each time
        partingsLeft = partingsLeft / 2 + partingsLeft / 4;
        if (CountOf(begin, leftEnd) < CountOf(rightBegin, last))
        {
            answer = Call(ctx, base, kept_blocks_sort_by_file, begin, leftEnd, uint32_t(partingsLeft));
            begin = rightBegin;
        }
        else
        {
            answer = Call(ctx, base, kept_blocks_sort_by_file, rightBegin, last, uint32_t(partingsLeft));
            last = leftEnd;
        }
    }
    // Few are left: put each one in its place
    return count > 1 ? Call(ctx, base, checksums_sort_nearly_sorted, begin, last) : answer;
})

// The second half of sorting as a heap, by place: the largest entry stands in front; it changes places with the last one, and the rest
// is put in order again.
//   In:  r3 first: the first entry
//        r4 end: behind the last one
//        r5 compare: (byte) not used; the comparison is built in
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B5590, kept_blocks_heap_sort_by_place, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32, compare = ctx.r5.u32;
    constexpr int32_t kEntryBytes = 24;
    GuestFrame frame(ctx, base, 80);
    const uint32_t taken = frame.Address(0);
    for (int32_t bytes = int32_t(end - first); bytes / kEntryBytes > 1; bytes -= kEntryBytes)
    {
        // The first one goes to the end, where it belongs. The one from there finds its place among the rest
        const uint32_t last = first + uint32_t(bytes) - kEntryBytes;
        Copy(taken, last, kEntryBytes);
        Copy(last, first, kEntryBytes);
        Call(ctx, base, kept_blocks_heap_put_by_place, first, 0u, uint32_t((bytes - kEntryBytes) / kEntryBytes), h3::native::Whole{Load64(taken)},
            h3::native::Whole{Load64(taken + 8)}, h3::native::Whole{Load64(taken + 16)}, compare);
    }
    return ctx.r3.u32;
})

// The second half of sorting as a heap, by file: the largest entry stands in front; it changes places with the last one, and the rest is
// put in order again.
//   In:  r3 first: the first entry
//        r4 end: behind the last one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B5670, kept_blocks_heap_sort_by_file, {
    const uint32_t first = ctx.r3.u32, end = ctx.r4.u32;
    constexpr int32_t kEntryBytes = 24;
    GuestFrame frame(ctx, base, 80);
    const uint32_t taken = frame.Address(0);
    for (int32_t bytes = int32_t(end - first); bytes / kEntryBytes > 1; bytes -= kEntryBytes)
    {
        // The first one goes to the end, where it belongs. The one from there finds its place among the rest
        const uint32_t last = first + uint32_t(bytes) - kEntryBytes;
        Copy(taken, last, kEntryBytes);
        Copy(last, first, kEntryBytes);
        Call(ctx, base, kept_blocks_heap_put_by_file, first, 0u, uint32_t((bytes - kEntryBytes) / kEntryBytes), h3::native::Whole{Load64(taken)},
            h3::native::Whole{Load64(taken + 8)}, h3::native::Whole{Load64(taken + 16)});
    }
    return ctx.r3.u32;
})

// Puts three entries in order by their place in memory; the middle one is used for parting the list.
//   In:  r3 a: the first entry
//        r4 b: the second
//        r5 c: the third
// (name unconfirmed)
H3_REPLACE_INT(821B5750, kept_blocks_order_three_by_place, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The first two change places
    // Each entry has 24 bytes, +16 is its place. To change places, one of them is kept on the stack in between
    if (Load32(b + 16) < Load32(a + 16))
    {
        // Copy 6 words
        Copy(frame.Address(0), b, 24);
        // Copy 6 words
        Copy(b, a, 24);
        // Copy 6 words
        Copy(a, frame.Address(0), 24);
    }
    // The last two change places
    if (Load32(c + 16) < Load32(b + 16))
    {
        // Copy 6 words
        Copy(frame.Address(0), c, 24);
        // Copy 6 words
        Copy(c, b, 24);
        // Copy 6 words
        Copy(b, frame.Address(0), 24);
    }
    if (Load32(b + 16) >= Load32(a + 16))
        return ctx.r3.u32;
    // Now the first two may be wrong again
    Copy(frame.Address(0), b, 24);
    // Copy 6 words
    Copy(b, a, 24);
    // Copy 6 words
    Copy(a, frame.Address(0), 24);
    return ctx.r3.u32;
})

// Puts three entries in order by file, place and check sum; the middle one is used for parting the list.
//   In:  r3 a: the first entry
//        r4 b: the second
//        r5 c: the third
// (name unconfirmed)
H3_REPLACE_INT(821B5A78, kept_blocks_order_three_by_file, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // The first 16 bytes are compared: file, place and check sum. To change places, one entry is kept on the stack in between
    const uint32_t order = CompareBytes(b, a, 16);
    // The first two change places
    if (int32_t(order) < 0)
    {
        // Copy 6 words
        Copy(frame.Address(0), b, 24);
        // Copy 6 words
        Copy(b, a, 24);
        // Copy 6 words
        Copy(a, frame.Address(0), 24);
    }
    const uint32_t orderOfLast = CompareBytes(c, b, 16);
    // The last two change places
    if (int32_t(orderOfLast) < 0)
    {
        // Copy 6 words
        Copy(frame.Address(0), c, 24);
        // Copy 6 words
        Copy(c, b, 24);
        // Copy 6 words
        Copy(b, frame.Address(0), 24);
    }
    // The new middle one and the first one change places
    const uint32_t orderOfMiddle = CompareBytes(b, a, 16);
    if (int32_t(orderOfMiddle) >= 0)
        return ctx.r3.u32;
    // Copy 6 words
    Copy(frame.Address(0), b, 24);
    // Copy 6 words
    Copy(b, a, 24);
    // Copy 6 words
    Copy(a, frame.Address(0), 24);
    return ctx.r3.u32;
})
