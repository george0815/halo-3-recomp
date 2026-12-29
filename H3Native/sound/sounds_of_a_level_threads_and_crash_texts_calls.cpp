// Functions for sounds when a level begins and ends, for saved films that are kept over a restart, for what threads draw with, and for
// crash reports.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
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

H3_GAME_FUNCTION(82080320, input_update);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208E208, user_plays_own_music);
H3_GAME_FUNCTION(82090020, embedded_data_find);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8908, sounds_end_for_level_change);
H3_GAME_FUNCTION(820F9A98, sound_tags_playback_reset);
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(821469E0, textures_set_sharpness);
H3_GAME_FUNCTION(8216CD20, distortion_target_begin);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821924C0, pictures_wait_for_screen);
H3_GAME_FUNCTION(82192880, picture_finish);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(821A0890, language_file_get_name);
H3_GAME_FUNCTION(821A0AE0, kept_file_open);
H3_GAME_FUNCTION(821A1F78, input_update_rumble);
H3_GAME_FUNCTION(821A2C18, sound_step_if_late);
H3_GAME_FUNCTION(821A2E30, sound_apply_mixing_settings);
H3_GAME_FUNCTION(821A8298, render_state_write_begin);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821A9F50, main_request_zone_set_load);
H3_GAME_FUNCTION(821AAC60, intro_film_play_once);
H3_GAME_FUNCTION(821AADE0, frame_state_write_begin);
H3_GAME_FUNCTION(821AAEC0, small_state_write_begin);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AD2D8, crash_report_get_folder);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821AE418, file_search_begin);
H3_GAME_FUNCTION(821AE4A0, file_search_end);
H3_GAME_FUNCTION(821AE500, file_search_next);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F6978, sound_layout_connect);
H3_GAME_FUNCTION(8220D230, whole_screen_draw);
H3_GAME_FUNCTION(8220D3D8, message_screen_draw);
H3_GAME_FUNCTION(82288E88, voice_set_volumes);
H3_GAME_FUNCTION(822FA1E0, sound_channel_end);
H3_GAME_FUNCTION(82589CA0, XPhysicalAllocEx);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E548, memory_page_size_at);
H3_GAME_FUNCTION(8259F5C0, SetEvent);
H3_GAME_FUNCTION(826C00A0, sound_voice_release);
H3_GAME_FUNCTION(826C0548, XAudioShutDown);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // The handle of the next entry of a table that is in use, or kNone. handle: the one before, or kNone for the first one
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        // {.., +36 how large an entry is, .., +68 the entries}. An entry begins with the upper half of its handle
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        return index != kNone ? uint32_t(Load16(Load32(table + 36) * index + Load32(table + 68))) << 16 | index : kNone;
    }

    // The sounds are heard when all three marks of their state are set
    bool SoundsRun(uint32_t state) { return Load8(state + 152) != 0 && Load8(state + 153) != 0 && Load8(state + 154) != 0; }

    constexpr uint32_t kPlayedSize = 192, kLoopingSize = 292;  // an entry of the table of played sounds, and of those that go on and on
    constexpr uint32_t kListeners = 4, kListenerSize = 80;     // in the state of the sounds: one for each player at this console

    // A path of the console has at most so many letters
    constexpr uint32_t kPathSize = 260;
}

// Loads the letters of the console's language.
//   In:  r3 mode: how to load
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821A0940, fonts_load, {
    const uint32_t mode = ctx.r3.u32;
    GuestFrame frame(ctx, base, 288);
    Call(ctx, base, language_file_get_name, Load32(kFontLanguage), frame.Address(0));
    Call(ctx, base, kept_file_open, kFontFile, 0u, frame.Address(0), mode);
    return 1;
})

// Gives the piece of memory that the console keeps when the program starts itself again.
//   Out: r3 = its address, or 0 if there is none or it is too small
// (name unconfirmed)
H3_REPLACE_INT(821A1060, kept_memory_get_if_large_enough, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(0), 0);
    Call(ctx, base, embedded_data_find, 0u, frame.Address(4), frame.Address(0));
    if (Load32(frame.Address(0)) >= 0x3570)
        return Load32(frame.Address(4));
    return 0;
})

// Gives the checksum of the level's file that was noted in the kept memory.
//   In:  r3 sizeOut: gets its size, always 60
//        r4 checksumOut: gets where it is
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(821A18D0, kept_memory_get_level_checksum, {
    const uint32_t sizeOut = ctx.r3.u32, checksumOut = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The memory begins with a head of 0x3000 bytes, whose next byte says whether the checksum was noted
    constexpr uint32_t kHasChecksum = 0x3000, kChecksum = 0x301C, kSize = 0x3570, kChecksumSize = 60;
    const uint32_t sizeAt = frame.Address(0), memoryAt = frame.Address(4);
    Store32(memoryAt, 0);
    Store32(sizeAt, 0);
    Call(ctx, base, embedded_data_find, 0u, memoryAt, sizeAt);
    const uint32_t memory = Load32(sizeAt) < kSize ? 0 : Load32(memoryAt);
    if (memory == 0 || Load8(memory + kHasChecksum) == 0)
        return 0;
    // The caller gets where it is, not a copy
    Store32(sizeOut, kChecksumSize);
    Store32(checksumOut, memory + kChecksum);
    return 1;
})

// Compares the checksum of a level's file with another one.
//   In:  r3 first: the first checksum
//        r4 size: its size; only 60 is right
//        r5 second: the other checksum
//        r6 wholly: 1 to compare all, 0 to compare only the last 20 bytes
//   Out: r3 = 1 if they are the same
// (name unconfirmed)
H3_REPLACE_INT(821A1948, level_checksum_is_same, {
    const uint32_t first = ctx.r3.u32, size = ctx.r4.u32, second = ctx.r5.u32, wholly = ctx.r6.u32;
    constexpr uint32_t kSize = 60, kLastPart = 40;
    if (size != kSize)
        return 0;
    // The last 20 bytes are the checksum of all the others
    const uint32_t from = True(wholly) ? 0 : kLastPart;
    return CompareBytes(first + from, second + from, kSize - from) == 0 ? 1 : 0;
})

// Clears the piece of memory that the console keeps when the program starts itself again.
//   Out: r3 = its address, 0 if there is none
// (name unconfirmed)
H3_REPLACE_INT(821A19D0, kept_memory_clear, {
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(0), 0);
    const uint32_t result = Call(ctx, base, embedded_data_find, 0u, frame.Address(4), frame.Address(0));
    if (Load32(frame.Address(0)) < 0x3570)
        return result;
    const uint32_t memory = Load32(frame.Address(4));
    if (memory == 0)
        return memory;
    // Begin with everything 0
    Call(ctx, base, memory_fill, memory, 0u, 0x3570u);
    return memory;
})

// Tells whether an address is in one of the six pieces of memory that a level's file is loaded to.
//   In:  r3 the address
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821A1A30, cache_file_address_in_partition, {
    const uint32_t address = ctx.r3.u32;
    constexpr uint32_t kPieces = 0x82946250, kPieceCount = 6;  // {where, how large} for each
    for (uint32_t i = 0; i < kPieceCount; ++i)
        if (const uint32_t start = Load32(kPieces + i * 8); address >= start && address <= Load32(kPieces + i * 8 + 4) + start)
            return 1;
    return 0;
})

// Turns off the shaking of all four controllers.
//   Out: r3 = what sending it leaves
// (name unconfirmed)
H3_REPLACE_INT(821A1F08, controllers_stop_rumble, {
    // Only controllers that are there; each has two motors
    for (uint32_t i = 0; i < 4; ++i)
        if (Load8(kInputIsThere + i) != 0)
        {
            Store16(kRumbleSpeeds + i * 4, 0);
            Store16(kRumbleSpeeds + i * 4 + 2, 0);
        }
    return Call(ctx, base, input_update_rumble);
})

// Takes the sounds down at the end of the program: closes the device, and lets go of all voices.
//   In:  r3 first: given back
H3_REPLACE_INT(821A23A8, sound_dispose, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kTimesStarted = 0x827D1D9C, kVoiceSize = 32, kEffectVoices = 2;
    const uint32_t left = Load32(kTimesStarted) - 1;
    Store32(kTimesStarted, left);
    // Others still use it
    if (left != 0)
        return first;
    // The memory for sounds: {.., +112 a table, .., +120 who has given the memory: they get it back}
    Call(ctx, base, data_dispose, Load32(kSoundPieces));
    const uint32_t store = Load32(kSoundPageCache), giver = Load32(store + 120);
    Call(ctx, base, data_dispose, Load32(store + 112));
    CallMethod(ctx, base, giver, 4, store);
    Store32(kSoundMemory, 0);
    Store32(kSoundEngine, 0);
    // The voices of the sound chip
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kDecodedSoundCount)); ++i)
        if (const uint32_t voice = Load32(kSoundVoiceNumbers + i * kVoiceSize); voice != 0)
        {
            Call(ctx, base, sound_voice_release, voice);
            Store32(kSoundVoiceNumbers + i * kVoiceSize, 0);
        }
    Store32(kDecodedSoundCount, 0);
    for (uint32_t i = 0; i < kEffectVoices; ++i)
        Call(ctx, base, sound_voice_release, Load32(kSoundEffectVoices + i * 4));
    const uint32_t last = Call(ctx, base, XAudioShutDown);
    // The tables; their memory goes away with the rest
    for (const uint32_t table : {kPendingSounds, kLoopingSoundTable, kSoundImpulses, kSoundCache, kSoundSystem})
        if (Load32(table) != 0)
            Store32(table, 0);
    if (const uint32_t played = Load32(kPlayedSounds); played != 0)
    {
        Store8(played + 41, 0);
        Store32(kPlayedSounds, 0);
    }
    if (Load32(kSoundChannels) != 0)
        Store32(kSoundChannels, 0);
    return last;
})

// Sets the state of the sounds back when a level begins.
H3_REPLACE_INT(821A2540, sound_initialize_for_new_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLongWait = 0x82024904, kShortWait = 0x82029738, kFullTurn = 0x820249C8;  // 2000 and 300 milliseconds; 6.28
    constexpr uint32_t kCampaign = 1, kIsHeard = 154, kLoudness = 616, kWait = 620;
    Call(ctx, base, sound_layout_connect);
    Call(ctx, base, sound_tags_playback_reset);
    // All sounds begin silent and get louder after a while. In the campaign the wait is longer, because of the cinematics
    const uint32_t state = Load32(kSoundSystem);
    const double zero = Real(kZero);
    StoreFloat(state + kLoudness, zero);
    const bool isCampaign = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
    Store32(state + kWait, ToWhole(Real(isCampaign ? kLongWait : kShortWait)));
    Store8(state + kIsHeard, 1);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    const uint32_t stateNow = Load32(kSoundSystem);
    Store32(stateNow + 640, kNone);
    Store32(stateNow + 168, 0);
    Store8(stateNow + 612, 0);
    Store32(stateNow + 648, kNone);
    Store32(stateNow + 164, now);
    Store32(stateNow + 548, 0);
    StoreFloat(stateNow + 556, zero);
    StoreFloat(stateNow + 564, zero);
    Store32(stateNow + 560, kNone);
    StoreFloat(stateNow + 568, Real(kFullTurn));
    Store32(stateNow + 588, kNone);
    StoreFloat(stateNow + 584, zero);
    StoreFloat(stateNow + 592, zero);
    StoreFloat(stateNow + 596, zero);
    StoreFloat(stateNow + 660, zero);
    // No player at this console hears anything yet
    for (uint32_t i = 0; i < kListeners; ++i)
        Store8(stateNow + 182 + i * kListenerSize, 0);
    return Call(ctx, base, sound_apply_mixing_settings);
})

// Lets all sounds fade away when a level ends, and then stops what is left.
H3_REPLACE_INT(821A2640, sound_dispose_from_old_map, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kFadeTime = 300, kLastRound = 0x82029738;  // both 300 milliseconds
    constexpr uint32_t kIsHeard = 154, kIsPaused = 155, kFades = 0x80;
    const uint32_t state = Load32(kSoundSystem);
    if (Load8(state + kIsPaused) == 0 && SoundsRun(state))
    {
        const uint32_t startedAt = Call(ctx, base, system_milliseconds);
        // Each sound gets 300 ms to become silent: {.., +178 evenly, +180 how loud, +184 how long, +188 from now on}
        bool isAny = false;
        for (uint32_t sound = Call(ctx, base, data_next_handle, Load32(kPlayedSounds), kNone); sound != kNone; isAny = true)
        {
            const uint32_t entry = Element(Load32(kPlayedSounds), sound, kPlayedSize);
            Store32(entry + 180, Call(ctx, base, sound_fade_is_audible, sound));
            Store8(entry + 178, 0);
            Store32(entry + 184, kFadeTime);
            Store32(entry + 188, kNone);
            Store16(entry + 4, Load16(entry + 4) | kFades);
            sound = NextHandle(ctx, base, Load32(kPlayedSounds), sound);
        }
        // Go on with the sounds until that is over
        if (isAny)
            while (Single(double(Call(ctx, base, system_milliseconds))) < Single(ToReal(startedAt) + Real(kLastRound)))
            {
                Call(ctx, base, main_idle);
                Call(ctx, base, sound_step_if_late);
            }
    }
    // Now stop the rest, and empty both tables
    Call(ctx, base, sounds_end_for_level_change, 0u);
    uint32_t stateNow = Load32(kSoundSystem);
    Store8(stateNow + kIsHeard, 0);
    if (const uint32_t looping = Load32(kLoopingSoundTable); looping != 0)
    {
        Call(ctx, base, piece_store_reset, looping);
        stateNow = Load32(kSoundSystem);
    }
    uint32_t last = Load32(kSoundImpulses);
    if (last != 0)
    {
        last = Call(ctx, base, piece_store_reset, last);
        stateNow = Load32(kSoundSystem);
    }
    const uint32_t isKept = Load8(kLevelIsKept);
    Store32(stateNow + 548, 0);
    if (isKept == 0)
        Store32(kSoundTags, 0);
    return last;
})

// Works out again in which part of the level each sound and each listener is, after other parts were loaded.
//   In:  r3 parts: one bit for each new part
H3_REPLACE_INT(821A2820, sound_initialize_for_new_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsInLevel = 0x10;  // the upper half of the kind of place where a sound is
    const uint32_t game = TlsSlot(ctx, kGame), state = Load32(kSoundSystem);
    const bool isPlaying = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    uint32_t last = parts;
    // The listeners: {.., +182 (byte) there is one, .., +176 in which room, .., +224 the place}
    if (isPlaying)
        for (uint32_t i = 0; i < kListeners; ++i)
            if (const uint32_t listener = state + i * kListenerSize; Load8(listener + 182) != 0)
                last = Call(ctx, base, cluster_reference_from_point, listener + 176, listener + 224);
    if (!SoundsRun(state))
        return last;
    // All sounds that play somewhere in the level
    for (uint32_t sound = NextHandle(ctx, base, Load32(kPlayedSounds), kNone); sound != kNone; sound = NextHandle(ctx, base, Load32(kPlayedSounds),
        sound))
    {
        const uint32_t entry = Element(Load32(kPlayedSounds), sound, kPlayedSize), room = frame.Address(0);
        if ((Load8(entry + 27) & 0xF0) != kIsInLevel)
            continue;
        Call(ctx, base, cluster_reference_from_point, room, entry + 36);
        Store32(entry + 76, Load32(room));
    }
    // And all that go on and on
    for (uint32_t sound = NextHandle(ctx, base, Load32(kLoopingSoundTable), kNone); sound != kNone;
         sound = NextHandle(ctx, base, Load32(kLoopingSoundTable), sound))
        if (const uint32_t entry = Element(Load32(kLoopingSoundTable), sound, kLoopingSize); (Load8(entry + 19) & 0xF0) == kIsInLevel)
            Call(ctx, base, cluster_reference_from_point, entry + 68, entry + 28);
    return ctx.r3.u32;
})

// Asks for the data of a sound that will be played soon, so that it is there in time.
//   In:  r3 sound: the sound's tag
// (name unconfirmed)
H3_REPLACE_INT(821A2F38, sound_predict_load, {
    const uint32_t sound = ctx.r3.u32;
    if (sound == kNone)
        return sound;
    const uint32_t definition = TagData(sound);
    // Not a sound with data on the disc
    if (Load8(definition + 3) == 0)
        return sound;
    const uint32_t sounds = Load32(kSoundTags);
    const uint32_t language = Load8(kSoundTagsAreWide);
    const uint32_t permutation = Load32(SignedShort(definition + 6) * 12 + Load32(sounds + 64) + 8);
    // Speech has other data for some languages
    const uint32_t chunkCount = language == 0 ? (permutation >> 20) & 0x3F : permutation >> 26;
    if (chunkCount == 0)
        return sound;
    const uint32_t chunks = Load32(sounds + 152);
    const uint32_t shifted = permutation << 12;
    const uint32_t firstChunk = uint32_t(int32_t(shifted) >> 12);
    const uint32_t chunk = Load32((firstChunk << 4) + Load32(sounds + 76) + 8);
    return Call(ctx, base, sound_data_request, sound, chunk * 20 + chunks, 1u);
})

// Does nothing. It stands where a function is needed but there is nothing to do.
// (name unconfirmed)
H3_REPLACE_INT(821A2FDC, do_nothing_821a2fdc, {
    return ctx.r3.u32;
})

// Does nothing, the same as the function before.
// (name unconfirmed)
H3_REPLACE_INT(821A4880, do_nothing_821a4880, {
    return ctx.r3.u32;
})

// Pauses one of the voices, except when its sound should go on also while the game is stopped.
//   In:  r3 voice: the voice's number
//   Out: r3 = what the pausing leaves
// (name unconfirmed)
H3_REPLACE_INT(821A7070, sound_voice_pause, {
    const uint32_t voice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kChannelSize = 36, kPlaceSize = 32, kIsPaused = 9, kClassCount = 54, kGoesOn = 1;
    const uint32_t channel = Load32(kSoundChannels) + Signed16(voice) * kChannelSize, place = SignedShort(channel + 12), sound = Load32(channel);
    if (place == kNone || Load8(channel + kIsPaused) != 0)
        return voice;
    // The class of the sound says whether it goes on in a pause, such as the sounds of the menu
    if (sound != kNone)
    {
        const uint32_t soundTag = TagData(Load32(Element(Load32(kPlayedSounds), sound, kPlayedSize) + 12)), soundClass = Load8(soundTag + 2);
        if (int8_t(soundClass) >= 0 && int8_t(soundClass) < int32_t(kClassCount))
            if (const uint32_t settings = Call(ctx, base, sound_class_get, Signed8(soundClass)); (Load16(settings + 10) & kGoesOn) != 0)
                return settings;
    }
    // Stop it, and note that it can go on later
    const uint32_t last = Call(ctx, base, sound_channel_end, kSoundPlaces + place * kPlaceSize);
    Store8(channel + kIsPaused, 1);
    return last;
})

// Clears three tables of 4096 bytes and the 16 bytes that are given. The tables say what was looked at already.
//   In:  r3 bits: 16 bytes
// (name unconfirmed)
H3_REPLACE_INT(821A7D48, visibility_clear_marks, {
    const uint32_t bits = ctx.r3.u32;
    SetToZero(kPackBufferPlain, 4096);
    // The second table
    SetToZero(kPackBufferPacked, 4096);
    // The third
    SetToZero(kPackBufferSecret, 4096);
    // And the caller's own
    SetToZero(bits, 16);
    return ctx.r3.u32;
})

// Gets a new piece of memory in which the main thread writes how the game looks now, so that another thread can draw it at the same
// time.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821A8298, render_state_write_begin, {
    constexpr uint32_t kMillisecondsStamp = 0x821423E8, kGameStateSetMainTiming = 0x821A81A8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kMainTiming, kGameStateSetMainTiming, 0u, 0u,
        kMillisecondsStamp);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821A8340, render_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, render_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of how the game looks now; the drawing can take it.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A8358, render_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kMainTiming + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// The code of the thread that feeds the sound device. It goes on until it is told to stop.
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821A8760, sound_thread_main, {
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kBegin = 0x8294A388, kIsDone = 0x8294A394;  // two signals between this thread and the game
    const auto MustEnd = [&] { return Load32(kThreadsMustEnd + TlsSlot(ctx, tls::kThreadIndex) * 4) == 1; };
    while (!MustEnd())
    {
        // Wait until there is something to do
        if (const uint32_t signal = Load32(kBegin); signal != 0)
            Call(ctx, base, wait_for_object, signal, kNone, 0u);
        const uint32_t playsOwnMusic = Call(ctx, base, user_plays_own_music);
        Store8(Load32(kSoundSystem) + 159, playsOwnMusic);
        // How loud is each voice now?
        const uint32_t count = Load32(kDecodedSoundCount);
        for (uint32_t voice = 0; int32_t(voice) < int32_t(count); ++voice)
            Call(ctx, base, voice_set_volumes, 0u, 0u, 0u, voice);
        Call(ctx, base, SetEvent, Load32(kIsDone));
    }
    return 1;
})

// Draws one empty picture before the game goes away.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A9C70, render_draw_black_frame, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kNoWords = 0x82000A74;  // an empty text
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    Call(ctx, base, textures_set_sharpness);
    Call(ctx, base, distortion_target_begin);
    Call(ctx, base, message_screen_draw, kNoWords);
    // Don't wait for the pictures before it
    Call(ctx, base, pictures_wait_for_screen, 0u);
    Call(ctx, base, picture_finish);
    return Call(ctx, base, graphics_chip_release, taken);
})

// Asks for one of the pieces of the level that the makers of a level load and remove by script ("designer zone").
//   In:  r3 zone: the number of the piece
H3_REPLACE_INT(821A9CD0, designer_zone_activate, {
    const uint32_t zone = ctx.r3.u32;
    const uint32_t zoneSet = Load32(kZoneSet);
    uint32_t mayAdd = 0;
    uint32_t never = 0;
    if (zoneSet != kNone)
    {
        const uint32_t sets = Load32(Load32(kScenario) + 88);
        const uint32_t setOffset = zoneSet * 36;
        const uint32_t set = sets + setOffset;
        mayAdd = Load32(set + 16);
        never = Load32(set + 20);
    }
    // Is it allowed in the present set, and not there yet?
    const uint32_t bit = ShiftBit(zone);
    if ((bit & never) != 0 || (bit & mayAdd) == 0 || (bit & Load32(kActiveZonesExtra)) != 0)
        return ctx.r3.u32;
    // It will be added, and no longer removed
    const uint32_t toAdd = Load32(kMainZonesToAdd);
    Store32(kMainZonesToAdd, bit | toAdd);
    const uint32_t toRemove = Load32(kMainZonesToRemove);
    const uint32_t removeLeft = toRemove & ~bit;
    Store32(kMainZonesToRemove, removeLeft);
    const uint32_t isNothing = removeLeft != 0 || (bit | toAdd) != 0 || Load32(kMainCinematicsToRemove) != 0 || Load32(kMainCinematicsToAdd) != 0
        ? 0u : 1u;
    Store8(kMainWishZones, (isNothing == 0 ? 1u : 0u));
    return ctx.r3.u32;
})

// Asks for the pieces of the level that a cinematic needs. If the present set of parts doesn't have that cinematic, first changes to a
// set that does.
//   In:  r3 zone: the number of the piece
H3_REPLACE_INT(821A9E28, cinematic_zone_activate_for_debugging, {
    const uint32_t zone = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kSetSize = 36, kCinematicsOfSet = 24;  // one bit for each cinematic
    const uint32_t zoneSet = Load32(kZoneSet), scenario = Load32(kScenario), bit = ShiftBit(zone);
    const uint32_t cinematics = zoneSet != kNone ? Load32(Load32(scenario + 88) + zoneSet * kSetSize + kCinematicsOfSet) : 0;
    uint32_t last = zone;
    if ((bit & cinematics) == 0)
    {
        // Look for a set of parts that has it
        const uint32_t setCount = Load32(scenario + 84), sets = Load32(scenario + 88);
        for (last = 0; int32_t(last) < int32_t(setCount); ++last)
            if ((Load32(sets + last * kSetSize + kCinematicsOfSet) & bit) != 0)
            {
                last = Call(ctx, base, main_request_zone_set_load, last);
                break;
            }
    }
    // Is it loaded already?
    if ((bit & Load32(kActiveCinematics)) != 0)
        return last;
    // No: the main loop shall add it, and not remove it
    const uint32_t toAdd = Load32(kMainCinematicsToAdd) | bit, toRemove = Load32(kMainCinematicsToRemove) & ~bit;
    Store32(kMainCinematicsToAdd, toAdd);
    Store32(kMainCinematicsToRemove, toRemove);
    const bool isAny = Load32(kMainZonesToRemove) != 0 || Load32(kMainZonesToAdd) != 0 || toRemove != 0 || toAdd != 0;
    Store8(kMainWishZones, isAny ? 1 : 0);
    return last;
})

// Forgets everything that the game was asked to do between two ticks: load, save, start again, change the level and so on.
// (name unconfirmed)
H3_REPLACE_INT(821AA350, main_loop_requests_clear, {
    // Fourteen marks, one byte for each thing that was wished for. (+77 and +78: another set of parts of the level, +79 and +80 begin the level
    // again,
    // the others that have no name here aren't understood)
    constexpr uint32_t kAskedForLevel = kMainRequests + 83;
    for (const uint32_t wish : {kMainRequests + 76, kMainWishRestart, kMainWishRevert, kMainRequests + 87, kMainPackedStateIsNew, kMainRequests + 85,
             kMainRequests + 77, kMainWishStop, kMainWishSkip, kMainWishLeave, kMainRequests + 79, kMainRequests + 80, kMainRequests + 86,
             kMainWishZones})
        if (Load8(wish) != 0)
            Store8(wish, 0);
    // The pieces of the level that should change
    const uint32_t wasAsked = Load8(kAskedForLevel);
    Store32(kMainZonesToRemove, 0);
    Store32(kMainZonesToAdd, 0);
    Store32(kMainCinematicsToRemove, 0);
    Store32(kMainCinematicsToAdd, 0);
    if (wasAsked != 0)
        Store8(kAskedForLevel, 0);
    return ctx.r3.u32;
})

// Plays the first film of the game ("intro_60.bik") when the main menu comes for the first time.
//   Out: r3 = 1 if a film runs now
// (name unconfirmed)
H3_REPLACE_INT(821AAD00, intro_film_play_at_start, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kDemo = 0x8203B52C, kStartedAs = 0x828A1EB0;  // "xdemo", and the text that the program was started with
    if (Load8(kMainRequests) == 0)
        return 0;
    uint32_t runs = 0;
    // Not in the version that shops show
    if (Call(ctx, base, csstricmp, kStartedAs, kDemo) != 0)
    {
        const auto FilmRuns = [] { return Load8(kMoviesAreReady) != 0 && Load8(kMovieRuns) != 0; };
        if (!FilmRuns())
        {
            Call(ctx, base, intro_film_play_once, 0u);
            // Forget the buttons that were pressed meanwhile
            Store32(kButtonsReadTime, Call(ctx, base, system_milliseconds));
            Call(ctx, base, input_update);
            Store8(kMovieMustStop, 1);
        }
        runs = FilmRuns() ? 1 : 0;
    }
    Store32(kButtonsReadTime, Call(ctx, base, system_milliseconds));
    Store8(kMainRequests, 0);
    return runs;
})

// Gets a piece of memory in which this thread writes what one picture needs.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821AADE0, frame_state_write_begin, {
    constexpr uint32_t kGameStateSetTls208 = 0x821A8378, kTimingSampleAdd = 0x821A8398;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kGameStateTiming, kGameStateSetTls208, 0u, kTimingSampleAdd);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821AAE88, frame_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, frame_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of what one picture needs.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AAEA0, frame_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kGameStateTiming + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Gets a piece of the smaller memory that goes from one thread to another.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821AAEC0, small_state_write_begin, {
    constexpr uint32_t kGameStateSetTls472 = 0x821A8388;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDrawBlock, owner, name, secondName, bytes, tls::kRenderTiming, kGameStateSetTls472);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821AAF60, small_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, small_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing in the smaller memory.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AAF78, small_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kRenderTiming + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, buffer);
})

// Puts a text behind another one, both with two bytes for each letter, but never writes past the end of the memory.
//   In:  r3 the text
//        r4 more: what to add
//        r5 size: how many letters fit into the text's memory
H3_REPLACE_INT(821AB008, wide_text_append, {
    const uint32_t text = ctx.r3.u32, more = ctx.r4.u32, size = ctx.r5.u32;
    // Where does the text end now?
    uint32_t to = text, room = size;
    for (; Load16(to) != 0; to += 2)
        --room;
    for (uint32_t from = more; Load16(from) != 0 && int32_t(room) > 1; from += 2, to += 2, --room)
        Store16(to, Load16(from));
    Store16(to, 0);
    return ctx.r3.u32;
})

// Asks the console how large the pages of a certain piece of memory are, and takes that memory at a fixed address. Crash reports are
// kept there.
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(821ACAD0, crash_memory_make_writable, {
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kPlace = 0xA5470000, kSize = 0x1A790000, kHighest = 0x5470000, kReadWrite = 4;
    // How large are the pages there now? They must stay as large as they are
    constexpr uint32_t kLargePages = 0x20000000, kHugePages = 0x80000000;  // 64 KB and 16 MB
    const uint32_t pageSize = Call(ctx, base, memory_page_size_at, kPlace);
    const uint32_t pages = pageSize == 0x10000 ? kLargePages : pageSize == 0x1000000 ? kHugePages : 0;
    return Call(ctx, base, XPhysicalAllocEx, kSize, kHighest, 0u, pages | kReadWrite);
})

// A store's function that takes memory of the console directly.
//   In:  r3 store: +4 what kind of memory
//        r4 size: how many bytes
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(821ACB38, physical_memory_take, {
    const uint32_t store = ctx.r3.u32, size = ctx.r4.u32;
    return Call(ctx, base, physical_memory_take_piece, Load32(store + 4), 0u, size, 1u);
})

// Gives the name of what went wrong when the program crashed, by the number that the console gives.
//   In:  r3 code: the number
//   Out: r3 = a text such as "access violation", or 0 for an unknown one
H3_REPLACE_INT(821ACCE8, crash_get_name, {
    const uint32_t code = ctx.r3.u32;
    // The numbers are those of Windows; the texts are their names
    switch (code)
    {
    // Stops for the makers' tools
    case 0x80000002: return 0x8203B748;  // "EXCEPTION_DATATYPE_MISALIGNMENT"
    case 0x80000003: return 0x8203B730;  // "EXCEPTION_BREAKPOINT"
    case 0x80000004: return 0x8203B768;  // "EXCEPTION_SINGLE_STEP"
    // Bad memory and bad commands
    case 0xC0000005: return 0x8203B714;  // "EXCEPTION_ACCESS_VIOLATION"
    case 0xC000001D: return 0x8203B8E4;  // "EXCEPTION_ILLEGAL_INSTRUCTION"
    case 0xC0000025: return 0x8203B8C0;  // "EXCEPTION_NONCONTINUABLE_EXCEPTION"
    case 0xC000008C: return 0x8203B780;  // "EXCEPTION_ARRAY_BOUNDS_EXCEEDED"
    // Calculations with fractions
    case 0xC000008D: return 0x8203B7A0;  // "EXCEPTION_FLT_DENORMAL_OPERAND"
    case 0xC000008E: return 0x8203B7C0;  // "EXCEPTION_FLT_DIVIDE_BY_ZERO"
    case 0xC000008F: return 0x8203B7E0;  // "EXCEPTION_FLT_INEXACT_RESULT"
    case 0xC0000090: return 0x8203B800;  // "EXCEPTION_FLT_INVALID_OPERATION"
    case 0xC0000091: return 0x8203B820;  // "EXCEPTION_FLT_OVERFLOW"
    case 0xC0000092: return 0x8203B838;  // "EXCEPTION_FLT_STACK_CHECK"
    case 0xC0000093: return 0x8203B854;  // "EXCEPTION_FLT_UNDERFLOW"
    case 0xC00002B4: return 0x8203B904;  // "STATUS_FLOAT_MULTIPLE_FAULTS"
    case 0xC00002B5: return 0x8203B924;  // "STATUS_FLOAT_MULTIPLE_TRAPS"
    // Calculations with whole numbers, and a command that a game must not use
    case 0xC0000094: return 0x8203B86C;  // "EXCEPTION_INT_DIVIDE_BY_ZERO"
    case 0xC0000095: return 0x8203B88C;  // "EXCEPTION_INT_OVERFLOW"
    case 0xC0000096: return 0x8203B8A4;  // "EXCEPTION_PRIV_INSTRUCTION"
    // A library, or a function in one, wasn't found
    case 0xC06D007E: return 0x8203B940;  // "VCPPEXCEPTION_MODULE_NOT_FOUND"
    case 0xC06D007F: return 0x8203B960;  // "VCPPEXCEPTION_PROC_NOT_FOUND"
    default: return 0;
    }
})

// Shows a text in the middle of an otherwise empty picture.
//   In:  r3 the text
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AD0F0, crash_show_text, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kOnlyText = 4;
    if (text == 0)
        return text;
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    // The picture shows only the text. This thread has to take the chip for that, because the one that draws may not run any more
    Call(ctx, base, whole_screen_draw, kOnlyText, text);
    Call(ctx, base, picture_finish);
    return Call(ctx, base, graphics_chip_release, taken);
})

// Deletes the crash reports of earlier days from the hard disk.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821AD1D8, crash_reports_delete_old, {
    GuestFrame frame(ctx, base, 2064);
    constexpr uint32_t kTwoTexts = 0x8203BA04, kAllFiles = 0x8203BAF8;  // "%s%s" and "*.*"
    // The folder's file description, its path {the drive, +32 the folder, ..}, a file that was found, the path as one text, and the search
    const uint32_t folder = frame.Address(0), parts = frame.Address(272), found = frame.Address(608), path = frame.Address(880),
        search = frame.Address(1152);
    uint32_t last = Call(ctx, base, crash_report_get_folder, parts);
    if (Load8(parts + 32) == 0)
        return last;
    Store8(path, 0);
    Call(ctx, base, sprintf_path, path, kTwoTexts, parts, parts + 32);
    Call(ctx, base, file_reference_make, folder, path, 1u);
    last = Call(ctx, base, file_exists, folder);
    if (!True(last))
        return last;
    // First every file in the folder, then the folder itself
    Call(ctx, base, file_search_begin, search, 0u, folder, kAllFiles);
    while (True(Call(ctx, base, file_search_next, search, found, 0u)))
        Call(ctx, base, file_delete, found);
    Call(ctx, base, file_search_end, search);
    return Call(ctx, base, file_delete, folder);
})

// Gives the texts that the path of a crash report is made of.
//   In:  r3 out: three texts of 32 letters: the drive, the folder, and an empty one
// (name unconfirmed)
H3_REPLACE_INT(821AD2D8, crash_report_get_folder, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kDrive = 0x82021334, kFolder = 0x8203BA0C, kTextSize = 32;  // "cache1:\" and "crash_report\"
    Store8(out + 32, 0);
    Store8(out + 64, 0);
    Store8(out, 0);
    Call(ctx, base, csstrncpy, out, kDrive, kTextSize);
    Store8(out + 31, 0);
    Call(ctx, base, csstrncpy, out + 32, kFolder, kTextSize);
    Store8(out + 63, 0);
    return out;
})

// Puts a text behind a path. A path has at most 260 letters.
//   In:  r3 the path
//        r4 more: what to add
H3_REPLACE_INT(821AD340, path_append, {
    const uint32_t path = ctx.r3.u32, more = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Where does the path end now?
    uint32_t length = 0;
    while (length < kPathSize && Load8(path + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, path + length, more, kPathSize - length);
    Store8(path + kPathSize - 1, 0);
    return path;
})
