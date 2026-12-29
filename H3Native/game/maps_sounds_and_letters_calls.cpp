// Loading maps and showing how far that is, sounds that are playing, texts in the form that other programs use, where a line of
// Japanese may be broken, and the store of data that is read from a map's file when it is needed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(82101960, map_reader_begin_piece);
H3_GAME_FUNCTION(821394C0, channel_stop_voice);
H3_GAME_FUNCTION(82139578, sound_note_free_channels);
H3_GAME_FUNCTION(8213B140, sound_stop);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(8213D7F0, sound_channel_update_looping);
H3_GAME_FUNCTION(8213F6C0, disc_requests_stop);
H3_GAME_FUNCTION(8219B518, game_load_saved);
H3_GAME_FUNCTION(821A55C0, sound_channel_play);
H3_GAME_FUNCTION(821A6C60, sound_channel_make_levels);
H3_GAME_FUNCTION(821A7070, sound_voice_pause);
H3_GAME_FUNCTION(821A7170, sound_channel_stop);
H3_GAME_FUNCTION(821B1B68, level_get_shared_files);
H3_GAME_FUNCTION(821B1BF8, loader_get_level_resources);
H3_GAME_FUNCTION(821B1E38, data_store_fill_map_entry);
H3_GAME_FUNCTION(821B8B08, game_has_several_players);
H3_GAME_FUNCTION(821B9100, game_note_finished);
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E7820, saved_game_write_for_all);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC680, data_new_at_index);
H3_GAME_FUNCTION(821F3730, map_file_get_header);
H3_GAME_FUNCTION(821F3798, level_copy_is_open);
H3_GAME_FUNCTION(821F5390, sound_file_progress_get);
H3_GAME_FUNCTION(821F56E0, map_file_find);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821FAD80, sound_messages_receive);
H3_GAME_FUNCTION(8221BA88, resource_page_find_place);
H3_GAME_FUNCTION(8221BB78, range_pair_map_offset);
H3_GAME_FUNCTION(8221BCD0, resource_pages_fill);
H3_GAME_FUNCTION(8221BFD8, joined_table_get_handle);
H3_GAME_FUNCTION(8221C490, list_pair_first_get);
H3_GAME_FUNCTION(8221C4F8, list_pair_second_get);
H3_GAME_FUNCTION(8221D0C8, resource_cache_add_entry);
H3_GAME_FUNCTION(8221D9B0, data_store_read_memory);
H3_GAME_FUNCTION(822AC8E0, cache_block_release);
H3_GAME_FUNCTION(822FA1E0, sound_channel_end);
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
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

    namespace atomics = h3::native::cseries::atomics;
    using h3::native::CallIndirect;

    // All sounds that are playing: 36 bytes for each of the voices that the console can mix {+0 the sound, +9 (byte) stopped, +12 (16 bits)
    // which channel, .., +16 and +28 passed on}, and a table of the sounds themselves, 192 bytes each {+0 (16 bits) number, +2 (byte) which
    // kind, +4 (16 bits) bits, +12 its tag, +16 who plays it, +20 functions for that, +32 loudness, .., +178 how a change of the loudness
    // goes, +180 the loudness after it, +184 when it begins, +188 when it ends}
    constexpr uint32_t kVoiceBytes = 36, kSoundBytes = 192, kFading = 128;

    uint32_t VoiceAt(uint32_t which) { return Load32(kSoundChannels) + uint32_t(int32_t(int16_t(which))) * kVoiceBytes; }
    uint32_t SoundAt(uint32_t handle) { return Load32(Load32(kPlayedSounds) + 68) + (handle & 0xFFFF) * kSoundBytes; }
    int32_t VoiceCount() { return Short(Load32(kSoundSystem) + 656); }

    // The store of data that is read from a map's file when it is needed, counted from the start of its state
    constexpr uint32_t kReader = 0x2ACC4, kLoads = 0x2AD00, kPieces = 0x2B0D0, kPiecesOfMaps = 0x2B0BC, kSections = 0x2B0F4;
    constexpr uint32_t kMapFileBytes = 12304, kMapFileCount = 15;
    constexpr uint32_t kSeparateData = 4;  // a bit of a map's entry

    bool IsMapFile(uint32_t file) { return file < kMapFileCount; }

    // Asks for all sections of a map that was opened just now, {from, to}
    struct Sections
    {
        uint32_t first, end;
    };
    uint32_t RequestSections(PPCContext& ctx, uint8_t* base, uint32_t store, Sections sections, uint32_t result)
    {
        for (uint32_t i = sections.first; i != sections.end; ++i)
            result = Call(ctx, base, resource_cache_add_entry, store + kLoads,
                Call(ctx, base, joined_table_get_handle, store + kSections, i), 0u);
        return result;
    }
    // Those of the map that is opened besides the one that is played come after the others
    Sections SectionsOfSecondMap(uint32_t store)
    {
        const uint32_t common = Load32(store + kSections), maps = Load32(store + kSections + 4), second = Load32(store + kSections + 8);
        const uint32_t first = Load32(Load32(maps) + 32) + Load32(common + 8);
        return {first, Load32(Load32(second) + 60) + first};
    }
}

// How much of a map is there already, for the bar that shows it? Maps share data, so the shared files count too.
//   In:  r3 what kind of map (0 menu, 1 campaign, 2 without shared data, 3, 4); r4 its name; r5 0 = as a part of all, else what is missing
//   Out: f1 = 0 to 1, or how much is missing
// (name unconfirmed)
H3_REPLACE_FLOAT(821A1CF0, map_get_progress, {
    constexpr uint32_t kMainMenu = 0x820011D4, kShared = 0x820014C8, kCampaign = 0x82001304, kFirstMap = 0x8203AF28;
    // About how large each file is, in megabytes
    constexpr uint32_t kCampaignSize = 0x82033574, kSharedSize = 0x82000B88, kMenuSize = 0x82058AA8, kMapSize = 0x82022BA4;
    constexpr uint32_t kMenuMapSize = 0x82058AAC, kEnough = 4, kPathBytes = 256;
    enum Kind : uint32_t { kMenu, kCampaignMap, kAlone, kWithMenu, kMultiplayerMap };
    uint32_t kind = ctx.r3.u32;
    const uint32_t name = ctx.r4.u32, how = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 640);
    const double zero = Real(kZero), one = Real(kOne);
    // What is there of each file: a state, and a share from 0 to 1
    const auto State = [&](uint32_t map) { return Call(ctx, base, map_get_load_state, map); };
    const auto Progress = [&](uint32_t map) {
        Call(ctx, base, sound_file_progress_get, map);
        return ctx.f1.f64;
    };
    const uint32_t state = State(name);
    double size = Real(kMapSize);
    const double ofMap = Progress(name);
    double ofMenu = Progress(kMainMenu), ofShared = Progress(kShared), ofCampaign = Progress(kCampaign);

    // One map can always start: its data came with the game
    const uint32_t firstPath = frame.Address(0), path = frame.Address(256);
    Store8(path, 0);
    Call(ctx, base, map_name_make_path, name, path);
    Store8(firstPath, 0);
    Call(ctx, base, map_name_make_path, kFirstMap, firstPath);
    const bool isFirstMap = Call(ctx, base, game_strncmp, path, firstPath, kPathBytes) == 0;
    if (isFirstMap)
        kind = kCampaignMap;
    else if (kind == kMenu)
        size = Real(kMenuMapSize);

    // What is "enough to start" counts as all of it
    const uint32_t menuState = State(kMainMenu), sharedState = State(kShared), campaignState = State(kCampaign);
    if (menuState == kEnough)
        ofMenu = one;
    if (sharedState == kEnough)
        ofShared = one;
    if (campaignState == kEnough || isFirstMap)
        ofCampaign = one;

    // Add up the files that this kind of map needs
    double needed = zero, there = zero;
    const auto Count = [&](double part, double bytes) {
        needed = Single(needed + bytes);
        there = Single(part * bytes + there);
    };
    // (menu, campaign map, map of its own, map with the shared files)
    if (kind == kMenu)
    {
        needed = Real(kCampaignSize);
        there = Single(ofCampaign * needed);
    }
    if (kind == kMenu || kind == kCampaignMap || kind == kMultiplayerMap)
        Count(ofShared, Real(kSharedSize));
    if (kind <= kMultiplayerMap && kind != kAlone)
        Count(ofMenu, Real(kMenuSize));
    if (kind <= kMultiplayerMap)
        Count(ofMap, size);

    // As a share of all, or as megabytes that are missing
    double result = one;
    if (!(needed < zero))
        result = how == 0 ? ClampToUnit(Single(there / needed)) : Single(needed - there);
    return state == kEnough ? zero : result;
})

// Stops or restarts all sounds, for example when another level begins.
//   In:  r3 how: 0 let each voice stop by itself, 1 stop everything at once; r4 (byte) kept for others to look at
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A2A70, voices_stop_or_restart_all, {
    constexpr uint32_t kSoftly = 0, kAtOnce = 1, kChannels = kSoundVoices + 40, kChannelBytes = 32;
    constexpr uint32_t kStateBits = 0xF000, kPlays = 0x3000, kStops = 0x1000, kWantsToStop = 4, kIsStopping = 8;
    const uint32_t how = ctx.r3.u32;
    uint32_t result = how;
    Store8(Load32(kSoundSystem) + 157, 1);  // work in progress
    Store8(Load32(kSoundSystem) + 155, ctx.r4.u32);
    if (how == kSoftly)
    {
        for (int32_t i = 0; i < VoiceCount(); ++i)
            result = Call(ctx, base, sound_voice_pause, uint32_t(int32_t(int16_t(i))));
    }
    else if (how == kAtOnce)
    {
        for (int32_t i = 0; i < VoiceCount(); ++i)
        {
            const uint32_t voice = VoiceAt(uint32_t(i));
            const int32_t which = Short(voice + 12);
            if (which == -1 || Load8(voice + 9) == 0)
                continue;
            const uint32_t channel = kChannels + uint32_t(which) * kChannelBytes;
            Store16(channel + 2, Load16(channel + 2) | kWantsToStop);
            if ((Load16(channel) & kStateBits) == kPlays)
                Store16(channel, (Load16(channel) & ~kStateBits) | kStops);
            Store16(channel + 2, Load16(channel + 2) | kIsStopping);
            Call(ctx, base, sound_channel_end, channel);
            Call(ctx, base, channel_stop_voice, channel);
        }
        // Hear what the other threads still have to say, then forget the voices and what is being read for them
        Call(ctx, base, sound_messages_receive);
        for (int32_t i = 0; i < VoiceCount(); ++i)
            Call(ctx, base, sound_channel_stop, uint32_t(int32_t(int16_t(i))));
        Call(ctx, base, disc_requests_stop, 1u);
        result = Call(ctx, base, system_milliseconds);
        Store32(Load32(kSoundSystem) + 164, result);  // when that was
    }
    Store8(Load32(kSoundSystem) + 157, 0);
    return result;
})

// Lets a sound that is playing go quiet over a third of a second, and end.
//   In:  r3 the sound
//   Out: r3 = how loud it was, as the raw bits of a float, or the sound when it isn't playing any more
// (name unconfirmed)
H3_REPLACE_INT(821A35D0, sound_fade_out, {
    constexpr uint32_t kSlowlyFirst = 2, kMilliseconds = 300;
    const uint32_t sound = ctx.r3.u32;
    if (sound == kNone)
        return sound;
    // Look it up in the table; the upper half of the handle tells whether it is still the same sound
    const uint32_t table = Load32(kPlayedSounds), place = sound & 0xFFFF;
    if (int32_t(place) >= int32_t(Load32(table + 56)))
        return sound;
    const int32_t number = Short(Load32(table + 68) + Load32(table + 36) * place);
    if (number == 0 || number != int32_t(sound) >> 16)
        return sound;
    const uint32_t entry = SoundAt(sound);
    if (Load8(entry + 2) != 0)
        return sound;

    // Whoever plays it may want to know
    const uint32_t functions = Load32(entry + 20);
    if (functions != 0 && Load32(functions + 20) != 0)
        CallIndirect(ctx, base, Load32(functions + 20), Load32(entry + 16), sound);

    // From how loud it is now down to nothing. The entry keeps the loudness, how it goes down, and for how long
    const uint32_t fading = SoundAt(sound), loudness = Call(ctx, base, sound_fade_is_audible, sound);
    Store32(fading + 180, loudness);
    Store8(fading + 178, kSlowlyFirst);
    Store32(fading + 184, kMilliseconds);
    Store32(fading + 188, kNone);
    Store16(fading + 4, Load16(fading + 4) | kFading);
    return loudness;
})

// Gives every voice of the console the loudness and place that its sound has now.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A5FC0, sounds_update_voices, {
    constexpr uint32_t kSilence = 0x8203AA58, kHasOwnRules = 0xF821;  // -64 decibels
    constexpr uint32_t kFadedOut = 4, kPlacedKinds = 0x1E, kSaysNothing = 32;
    constexpr int32_t kMusic = 38, kMenuSound = 48, kMenuMusic = 49;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t loudnessAt = frame.Address(0), otherAt = frame.Address(4), placeAt = frame.Address(16);

    // How loud everything is together (it goes down for a cutscene, for example)
    ctx.f1.f64 = Real(Load32(kSoundSystem) + 616);
    Store32(loudnessAt, Call(ctx, base, gain_to_decibels));
    const uint32_t state = Load32(kSoundSystem);
    uint32_t result = Call(ctx, base, sound_note_free_channels, state);
    const double all = Real(loudnessAt);

    for (int32_t i = 0; i < VoiceCount(); ++i)
    {
        const uint32_t which = uint32_t(int32_t(int16_t(i))), voice = VoiceAt(which), handle = Load32(voice);
        result = handle;
        if (handle == kNone || Load8(voice + 9) != 0)
            continue;

        // As loud as the sound itself is at the moment, in decibels
        const uint32_t sound = SoundAt(handle);
        result = Call(ctx, base, sound_fade_is_audible, handle);
        Store32(otherAt, result);
        Store32(loudnessAt, result);
        const bool isSilent = !(Single(Real(sound + 32) + Real(otherAt)) > Real(kSilence));
        const int32_t begins = int32_t(Load32(sound + 184)), ends = int32_t(Load32(sound + 188));
        const bool isFading = (Load16(sound + 4) & kFading) != 0;
        if (isSilent && isFading && begins > ends)
        {
            // It went quiet in order to end
            result = Call(ctx, base, sound_stop, handle, kFadedOut);
            continue;
        }
        if (isFading && ends > begins && int32_t(Load32(Load32(kSoundSystem) + 168)) >= ends)
            Store16(sound + 4, Load16(sound + 4) & ~kFading & 0xFFFF);  // the change is over
        if (Load16(voice + 12) == 0xFFFF)
            continue;  // no channel for it

        const int32_t soundClass = Byte(TagData(Load32(sound + 12)) + 2);
        result = Call(ctx, base, sound_channel_make_levels, which, loudnessAt, placeAt);

        // Music and the sounds of the menus stay as loud as they are, whatever happens in the game
        bool isApart = soundClass == kMusic || soundClass == kMenuSound || soundClass == kMenuMusic;
        if (Load8(TlsSlot(ctx, kGame) + kHasOwnRules) != 0)
        {
            result = Call(ctx, base, sound_class_get, uint32_t(soundClass));
            isApart = (Load16(result + 10) >> 12 & 1) != 0;
        }
        if (!isApart)
            StoreFloat(loudnessAt, Single(all + Real(loudnessAt)));

        // Sounds with a place in the world go another way than those without
        const bool hasPlace = (ShiftBit(Load8(SoundAt(Load32(voice)) + 2)) & kPlacedKinds) != 0;
        result = Call(ctx, base, hasPlace ? sound_channel_update_looping : sound_channel_play, which, Load32(loudnessAt), placeAt);

        // Tell who plays it where the sound is now, for example to move a mouth
        const uint32_t handleNow = Load32(voice);
        if (handleNow == kNone || Load32(kSoundsAreStopped) != 0 || Load8(Load32(kSoundSystem) + 156) != 0)
            continue;
        const uint32_t now = SoundAt(handleNow), functions = Load32(now + 20);
        if ((Load16(now + 4) & kSaysNothing) != 0 || functions == 0 || Load32(functions + 8) == 0)
            continue;
        ctx.f1.f64 = Real(voice + 16);
        result = CallIndirect(ctx, base, Load32(functions + 8), Load32(now + 16), now + 100, Load32(now + 12), uint32_t(Byte(now + 164)),
                              Load32(voice + 28));
    }
    return result;
})

// Goes back to the last saved game after the player has died, when nobody else is there who plays on.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821AA0F0, game_go_back_to_saved, {
    constexpr uint32_t kCanGoBack = 0x8274B7FC, kGoesBack = kMainRequests + 75;
    constexpr uint32_t kHeadBytes = 63896, kCampaign = 1;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
    {
        Store8(kGoesBack, 0);  // a film can't go back
        return isFilm;
    }
    Call(ctx, base, film_file_close);
    if (Load8(kCanGoBack) != 0 && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign && !True(Call(ctx, base, game_has_several_players)))
    {
        Call(ctx, base, game_load_saved, 0u);
        // Read it from the hard disk: the head of the place that was used last, and the game's memory
        Call(ctx, base, game_memory_before_saving, 0u);
        Call(ctx, base, saved_game_write_for_all, kSavedGames + 16 + Load32(kSavedGames + 8) * kHeadBytes, kHeadBytes,
            Load32(kSavedGames + 0x1F348));
        Call(ctx, base, game_state_change_tell_first, 0u);
    }
    const uint32_t result = Call(ctx, base, game_note_finished);
    Store8(kGoesBack, 0);
    return result;
})

// Turns a text of the game into the form that most other programs use (UTF-8): one to three bytes for each letter.
//   In:  r3 the text, 16 bits for each letter; r4 where to put the result; r5 how many bytes have room there
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821AB1F0, string16_to_utf8, {
    const uint32_t text = ctx.r3.u32, result = ctx.r4.u32;
    const int32_t size = int32_t(ctx.r5.u32);
    int32_t written = 0;
    for (uint32_t at = text; Load16(at) != 0; at += 2)
    {
        const uint32_t letter = Load16(at);
        // The first byte says how many follow
        int32_t bytes = 1;
        uint32_t first = letter;
        if (letter > 0x7FF)
        {
            bytes = 3;
            first = letter >> 12 | 0xE0;
        }
        else if (letter > 0x7F)
        {
            bytes = 2;
            first = letter >> 6 | 0xC0;
        }
        const int32_t room = size - written;
        const uint32_t to = result + uint32_t(written);
        if (room > 0)
            Store8(to, first);
        // The others have six bits of the letter each
        for (int32_t i = 1; i < room && i < bytes; ++i)
            Store8(to + uint32_t(i), ((letter >> ((bytes - 1 - i) * 6)) & 0x3F) | 0x80);
        written += std::min(bytes, room);
    }
    // A 0 at the end, if need be instead of the last letter
    if (written < size)
        Store8(result + uint32_t(written), 0);
    else if (written > 0)
        Store8(result + uint32_t(written) - 1, 0);
    return text;
})

// May this letter not stand at the start of a line? That goes for what closes something, such as brackets, full stops, and small Japanese
// letters that belong to the one before.
//   In:  r3 the letter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AB630, letter_cannot_begin_line, {
    static constexpr uint16_t kLetters[] = {
        33, 34, 37, 41, 44, 46, 58, 59, 63, 93, 125,                                   // ! " % ) , . : ; ? ] }
        176, 183, 8211, 8212, 8217, 8221, 8226, 8230, 8231, 8242, 8243, 8451,          // degrees, dashes, closing quotes, dots, feet
        12289, 12290, 12297, 12299, 12301, 12303, 12305, 12309, 12318,                 // Chinese and Japanese stops and closing brackets
        12353, 12355, 12357, 12359, 12361, 12387, 12419, 12421, 12423, 12430,          // small Japanese letters (hiragana)
        12449, 12451, 12453, 12455, 12457, 12483, 12515, 12517, 12519, 12526, 12540,   // and the same in katakana
        65072, 65104, 65105, 65106, 65108, 65109, 65110, 65111, 65114, 65116, 65118,   // the same signs for upright writing, or small
        65281, 65285, 65289, 65292, 65294, 65306, 65307, 65311, 65341, 65373,          // and as wide as a Chinese letter
        65377, 65380, 65392, 65438, 65439, 65504,                                      // narrow katakana signs, cent
    };
    return std::ranges::binary_search(kLetters, ctx.r3.u32) ? 1u : 0u;
})

// May this letter not stand at the end of a line? That goes for what opens something, such as brackets and signs for money.
//   In:  r3 the letter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AC1A8, letter_cannot_end_line, {
    static constexpr uint16_t kLetters[] = {
        34, 36, 40, 91, 92, 123,                                      // " $ ( [ \ {
        8216, 8220, 8245, 12296, 12298, 12300, 12302, 12304, 12308, 12317,  // opening quotes and brackets
        65113, 65115, 65117, 65284, 65288, 65339, 65371, 65505, 65509, 65510,  // small ones, wide ones, signs for money
    };
    return std::ranges::binary_search(kLetters, ctx.r3.u32) ? 1u : 0u;
})

// Asks for memory for one step of the work on a sound's data, if everything after that step is free.
//   In:  r3 the work {.., 6 steps of 20 bytes: +17 (byte) wanted, +20 its memory, +24 how many bytes, .., +132 a bit for each, +136 who
//        gives memory}; r4 which step
//   Out: r3 = the memory, or 0, or r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821AFB50, work_step_get_memory, {
    constexpr int32_t kSteps = 6;
    const uint32_t work = ctx.r3.u32, which = ctx.r4.u32, step = work + which * 20;
    if (Load32(step + 20) != 0 || Load8(step + 17) == 0)
        return work;
    // Memory is given back in the opposite order, like a pile
    for (int32_t i = int32_t(which) + 1; i < kSteps; ++i)
    {
        const uint32_t later = work + uint32_t(i) * 20;
        if (Load32(later + 20) != 0 || Load8(later + 17) != 0)
            return work;
    }
    // Whoever gives memory: its second function takes the number of bytes
    const uint32_t store = Load32(work + 136);
    const uint32_t memory = CallMethod(ctx, base, store, 4, Load32(step + 24));
    if (memory != 0)
        Store32(step + 20, memory);
    return memory;
})

// Gives back the memory of one step of the work on a sound's data. If a later step still has some, that is only noted.
//   In:  r3 the work (see work_step_get_memory); r4 which step; r5 the memory
//   Out: r3 as it came, or what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AFC20, work_step_give_back_memory, {
    constexpr int32_t kSteps = 6;
    const uint32_t work = ctx.r3.u32, memory = ctx.r5.u32;
    const int32_t which = int32_t(ctx.r4.u32);
    const auto StepAt = [&](int32_t i) { return work + uint32_t(i) * 20; };
    // One bit for each step whose memory waits to be given back
    const auto WaitingAt = [&](int32_t i) { return work + 132 + uint32_t(i >> 5) * 4; };
    const auto BitOf = [](int32_t i) { return 1u << (i & 31); };
    // A later step still has memory: note this one, and wait
    for (int32_t i = which + 1; i < kSteps; ++i)
    {
        if (Load32(StepAt(i) + 20) == 0)
            continue;
        if ((Load32(WaitingAt(which)) & BitOf(which)) == 0)
            Store32(WaitingAt(which), Load32(WaitingAt(which)) | BitOf(which));
        return work;
    }

    // It is the last one: free it, and those before that were waiting for it
    uint32_t bytes = 0;
    const auto Free = [&](int32_t i) {
        bytes += Load32(StepAt(i) + 24);
        Store32(StepAt(i) + 20, 0);
        Store8(StepAt(i) + 17, 0);
        Store32(StepAt(i) + 24, 0);
    };
    Free(which);
    for (int32_t i = which - 1; i >= 0; --i)
    {
        if ((Load32(WaitingAt(i)) & BitOf(i)) == 0)
            continue;
        Free(i);
        Store32(WaitingAt(i), Load32(WaitingAt(i)) & ~BitOf(i));
    }
    Store32(WaitingAt(which), Load32(WaitingAt(which)) & ~BitOf(which));
    const uint32_t store = Load32(work + 136);
    return CallMethod(ctx, base, store, 8, memory, bytes);
})

// Opens the file of another map that the map which is being loaded takes data from (shared.map, campaign.map).
//   In:  r3 the store of loaded data; r4 which of the other maps, or -1 for the map itself, -2 for the one that is opened besides it
//   Out: r3 = 1 when it was opened just now
// (name unconfirmed)
H3_REPLACE_INT(821B1C80, data_store_open_map, {
    constexpr uint32_t kItself = 0xFFFFFFFF, kSecond = 0xFFFFFFFE, kSecondPlace = 4, kEntryBytes = 264;
    const uint32_t store = ctx.r3.u32, which = ctx.r4.u32;
    // {name of the file, +256 (16 bits) which part, +258 (16 bits) bits, +260 where its data starts}
    const uint32_t entry = Load32(Call(ctx, base, level_get_shared_files, store) + 4) + which * kEntryBytes;
    if (!IsMapFile(Call(ctx, base, map_file_find, entry)))
        return 0u;  // it isn't on the hard disk

    if ((Load16(entry + 258) & kSeparateData) != 0)
    {
        // It has lists of its own: read them, and ask for all that is in them
        const uint32_t header = Call(ctx, base, map_file_get_header, entry), part = uint32_t(Short(entry + 256));
        const uint32_t data = Call(ctx, base, loader_get_level_resources, store);
        Call(ctx, base, resource_pages_fill, store + 0x2B0EC, header, data, which, part);
        const uint32_t common = Load32(store + kSections);
        const uint32_t first = Load32(common + 8), count = Load32(Load32(Load32(store + kSections + 4)) + 60);
        RequestSections(ctx, base, store, {first, count + Load32(common + 8)}, 0);
    }

    // Each map has a place in the list of open files. The one besides has the last, and whether it is open stands at +80
    constexpr uint32_t kSecondMap = 80;
    uint32_t place = which + 1;
    if (which == kItself)
        place = 0;
    else if (which == kSecond)
        place = kSecondPlace;
    if (Load32(store + (place == kSecondPlace ? kSecondMap : kPiecesOfMaps + place * 4)) != kNone)
        return 0u;  // open already
    const uint32_t piece = Call(ctx, base, data_new_at_index, Load32(store + kPieces), place);
    if (piece == kNone)
        return 0u;
    Call(ctx, base, data_store_fill_map_entry, store, piece, entry, entry, 0u);
    Store32(store + kPiecesOfMaps + place * 4, piece);
    return 1u;
})

// Fills in what the game knows about a map's file that was opened: how to read it and where its data is.
//   In:  r3 the store of loaded data; r4 the entry in its list; r5 the map's name; r6 what another map says about it, or 0; r7 (byte) not
//        0 = it is the map that is played
//   Out: r3 = its header
// (name unconfirmed)
H3_REPLACE_INT(821B1E38, data_store_fill_map_entry, {
    constexpr uint32_t kPlayedMap = kLevelCopies + 0x2D0F4, kIsPlayed = 1, kKnowsNoStart = 1;
    const uint32_t name = ctx.r5.u32, fromOther = ctx.r6.u32;
    const uint32_t entry = Element(Load32(ctx.r3.u32 + kPieces), ctx.r4.u32, 28);
    if (True(ctx.r7.u32))
    {
        const uint32_t file = Call(ctx, base, map_file_find, name);
        Store32(kPlayedMap, file);
        Store32(entry + 24, file);
        Store16(entry + 2, Load16(entry + 2) | kIsPlayed);
    }
    // Copies a number from what is known about the map's file. The original looks for the file again each time
    const auto TakeOver = [&](uint32_t to, uint32_t from) {
        const uint32_t file = Call(ctx, base, map_file_find, name);
        if (True(Call(ctx, base, level_copy_is_open, file)))
            Store32(entry + to, Load32(kLevelCopies + file * kMapFileBytes + from));
    };
    // How the file is read, and how large its parts are
    TakeOver(12, 12296);
    TakeOver(4, 0);
    TakeOver(8, 12300);
    // Where the map's data begins: another map may know it already
    if (fromOther != 0 && (Load16(fromOther + 258) & kKnowsNoStart) == 0)
        Store32(entry + 20, Load32(fromOther + 260));
    else
        TakeOver(20, 1144);
    const uint32_t header = Call(ctx, base, map_file_get_header, name);
    Store32(entry + 16, header);
    return header;
})

// Asks for data of the map (of a sound or a picture), which is read from the disc or the hard disk.
//   In:  r3 the store of loaded data; r4 which data; r5 (byte) not 0 = read it even if it is there already; r6 where in it, r7 how many
//        bytes; r8 where to put it, 64 bits; r9 where to note that it is done, +24
//   Out: r3 (byte) = 1 if it was there already, else what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B3510, data_store_request, {
    constexpr uint32_t kUsesPieces = 0x8B61C;
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32, inAnyCase = ctx.r5.u32, start = ctx.r6.u32, bytes = ctx.r7.u32;
    const uint32_t doneAt = ctx.r9.u32;
    const uint64_t target = ctx.r8.u64;
    GuestFrame frame(ctx, base, 192);
    const uint32_t partAt = frame.Address(0), placeAt = frame.Address(4), request = frame.Address(16);
    // No data at all
    if (handle == kNone)
        return 0u;

    // The map that is loaded, and its entry for this data
    const auto Header = [&] { return Load32(Load32(Load32(store + 36) + 12) + uint32_t(int32_t(int16_t(Load32(store + 40)))) * 8 + 4); };
    const uint32_t which = handle & 0xFFFF, entry = Load32(Header() + 92) + which * 64;
    if (Short(entry + 16) != int32_t(handle) >> 16)
        return 0u;

    // Perhaps it is in memory, as a part of something larger
    uint32_t result = 0;
    if (Load8(store + kUsesPieces) != 0)
    {
        const uint32_t record = uint32_t(Short(entry + 34));
        Store8(partAt, 0);
        Store32(placeAt, kNone);
        if (True(Call(ctx, base, resource_page_find_place, Load32(store + kSections), record, start, bytes, partAt, placeAt)))
        {
            result = Call(ctx, base, data_store_read_memory, store + kLoads, handle, Load8(partAt) != 0 ? 1u : 0u, Load32(placeAt), bytes,
                          Whole{target});
            if (True(result))
            {
                atomics::Barrier();
                atomics::Exchange(base, doneAt + 24, 1);
            }
        }
    }
    if (True(result))
        return result;

    // Two lists with a bit for each piece of data say whether the map's file has it
    const uint32_t lists = Load32(Header() + 164), word = uint32_t(int32_t(which) >> 5) * 4, bit = 1u << (which & 31);
    const bool isInFile = (Load32(Load32(lists + 4) + word) & bit) != 0 || (Load32(Load32(lists + 40) + word) & bit) != 0;
    if (Load8(store + kUsesPieces) != 0 && !True(inAnyCase) && !isInFile)
        return result;

    // {where to put it, where in the file, +16 place, +20 and +24 how many bytes, +28, +32 (byte)}
    const uint32_t record = uint32_t(Short(entry + 34)), sections = store + kSections;
    Store64(request, target);
    if (!True(Call(ctx, base, range_pair_map_offset, Load32(sections), record, start, bytes, partAt, placeAt)))
        return result;
    const uint32_t section = Call(ctx, base, Load8(partAt) != 0 ? list_pair_second_get : list_pair_first_get, sections, record);
    const uint32_t reader = store + kReader;
    CallMethod(ctx, base, reader, 12, section);
    Store64(request + 8, ctx.r3.u64);
    Store32(request + 20, bytes);
    Store32(request + 24, bytes);
    Store8(request + 32, 0);
    Store32(request + 16, Load32(placeAt));
    Store32(request + 28, kNone);
    return Call(ctx, base, map_reader_begin_piece, kFileQueue, store + 20, request, doneAt);
})

// Closes the map that was opened besides the one that is played, and forgets everything that was loaded from it.
//   In:  r3 the store of loaded data {.., +76 which map that is, or -1, .., +607 (byte) 1 when nothing has to be done}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B3A50, data_store_close_second_map, {
    constexpr uint32_t kSecondLists = 0x2B0F0;
    const uint32_t store = ctx.r3.u32, blocks = store + kLoads + 8;
    // There is no second map
    if (Load32(store + 76) == kNone)
        return store;
    const Sections sections = SectionsOfSecondMap(store);
    // Give back each of its sections, and forget the two notes about it
    for (uint32_t i = sections.first; i != sections.end; ++i)
    {
        const uint32_t block = Call(ctx, base, joined_table_get_handle, store + kSections, i);
        Call(ctx, base, cache_block_release, blocks, block);
        Call(ctx, base, datum_delete, Load32(blocks), block);
        Call(ctx, base, datum_delete, Load32(store + kLoads + 292), block);
    }
    const uint32_t result = Call(ctx, base, piece_store_reset, Load32(store + kSecondLists));
    Store8(Load32(store + kSecondLists) + 41, 0);
    Store32(store + 76, kNone);
    Store8(store + 607, 1);
    return result;
})

// Opens another map besides the one that is played, and asks for everything that is in it: the next level, so that it starts quickly.
//   In:  r3 the store of loaded data; r4 which map, or -1; r5 its name
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B3B40, data_store_open_second_map, {
    constexpr uint32_t kSecondLists = 0x2B0F0, kSecond = 0xFFFFFFFE;
    const uint32_t store = ctx.r3.u32, which = ctx.r4.u32, name = ctx.r5.u32;
    // No map is wanted
    if (which == kNone)
        return store;
    Store32(store + 76, which);
    // Fill the lists with what is in the map, and ask for all of its sections
    const uint32_t header = Call(ctx, base, map_file_get_header, name);
    const uint32_t data = Call(ctx, base, loader_get_level_resources, store);
    uint32_t result = Call(ctx, base, resource_pages_fill, store + kSecondLists, header, data, kSecond, 0u);
    result = RequestSections(ctx, base, store, SectionsOfSecondMap(store), result);
    Store8(store + 607, 1);
    return result;
})

// Tells the store of loaded data which parts of the level are needed now.
//   In:  r3 the store {.., +44 the parts as they were, 32 bytes, .., +604 (byte) they are known, +605 and +606 (bytes) they have changed};
//        r6 the parts {+0 (byte) which level, +4 to +16 what is there, +20 to +28 what is wanted besides}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821B3D08, data_store_set_zones, {
    constexpr uint32_t kIsClosed = 0x8B61D;
    const uint32_t store = ctx.r3.u32, wanted = ctx.r6.u32, now = store + 44;
    // The store is closed: nothing is loaded any more
    if (Load8(store + kIsClosed) != 0)
        return store;
    // Is the level the same, and all numbers from one place to another?
    const auto IsSame = [&](uint32_t first, uint32_t last) {
        if (Load8(now) != Load8(wanted))
            return false;
        for (uint32_t i = first; i <= last; i += 4)
            if (Load32(now + i) != Load32(wanted + i))
                return false;
        return true;
    };
    Store8(store + 605, Load8(store + 604) == 0 || !IsSame(4, 16) ? 1 : 0);
    Store8(store + 606, IsSame(20, 28) ? 0 : 1);
    Copy(now, wanted, 32);
    return store;
})
