// Functions that find out who leads and who has won, take away what lies around, start the sound, and choose copies of levels.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_players.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820815A8, list_count_entries);
H3_GAME_FUNCTION(82081AC8, level_load_ahead_step);
H3_GAME_FUNCTION(82081E90, map_get_load_state);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82084D28, loading_update);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820F9298, sound_get_minimum_distance);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219A310, console_get_free_memory);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(8219EEE0, async_task_change_priority);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A0E60, cache_file_header_verify);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821F56E0, map_file_find);
H3_GAME_FUNCTION(821F5AA0, level_copy_get_room);
H3_GAME_FUNCTION(821F5AF0, level_copy_get_path);
H3_GAME_FUNCTION(821FA7D8, sound_channel_get_place);
H3_GAME_FUNCTION(821FB270, sound_classes_set_gain);
H3_GAME_FUNCTION(82200B48, sound_environment_take_state);
H3_GAME_FUNCTION(82200C20, scripted_sounds_take_state);
H3_GAME_FUNCTION(822064E0, players_clear_life_counters);
H3_GAME_FUNCTION(82206CE0, team_get_points_of_match_or_round);
H3_GAME_FUNCTION(82206D98, player_get_total_score);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(82207368, engine_count_sides);
H3_GAME_FUNCTION(822074A8, players_count_teams);
H3_GAME_FUNCTION(82207890, player_get_place);
H3_GAME_FUNCTION(822078F8, team_get_place);
H3_GAME_FUNCTION(82208080, round_clear_level);
H3_GAME_FUNCTION(822084A0, match_get_kind_of_game);
H3_GAME_FUNCTION(82208550, engine_list_contains);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220BBF8, object_is_walked_to);
H3_GAME_FUNCTION(8220BF98, teams_compare_standing);
H3_GAME_FUNCTION(8220CE68, game_engine_texts_take_state);
H3_GAME_FUNCTION(8220CF40, game_engine_take_state);
H3_GAME_FUNCTION(8220D018, sprintf_32);
H3_GAME_FUNCTION(8220D080, text_narrow_32);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(82250160, game_get_rules);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(82287CF8, sound_effects_begin);
H3_GAME_FUNCTION(82288428, sound_make_covered_effect);
H3_GAME_FUNCTION(82288730, sound_make_effect_voices);
H3_GAME_FUNCTION(82288870, sound_ways_make);
H3_GAME_FUNCTION(82288960, sound_voices_begin);
H3_GAME_FUNCTION(8229A880, round_time_get_text);
H3_GAME_FUNCTION(8229E388, leaders_get_player_place);
H3_GAME_FUNCTION(8229E418, leaders_get_team_place);
H3_GAME_FUNCTION(8229E4A8, leaders_get);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(8239D920, object_get_change_colors);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(825BEC98, stub_empty);
H3_GAME_FUNCTION(826C06D0, XAudioInitialize);
H3_GAME_FUNCTION(826E1C00, X3DAudioInitialize);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    constexpr uint32_t kGameEngineTexts = 376;  // what the game tells the players

    // Places in the game's memory
    constexpr uint32_t kCopyMustEnd = 0x829DF234;  // 1 when it has to stop
    constexpr uint32_t kCopyRuns = 0x829DF23C;  // 1 while a level is copied to the hard disk
}

// Stops the copying of a level to the hard disk and waits until it is really over.
//   In:  r3 leftover: given back when nothing is copied
//   Out: r3 = nothing of use
H3_REPLACE_INT(821F45A0, level_copy_stop_and_wait, {
    constexpr uint32_t kCopyWasStopped = 0x829DF244;
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load32(kCopyRuns) == 0)
        return leftover;
    // Make the task the most important one, so that it ends soon
    Call(ctx, base, async_task_change_priority, Load32(kLevelCopyTask), 9u);
    // The task looks at the first mark between two pieces. The second one stays set: what it is for isn't known
    do
    {
        Barrier();
        Exchange(base, kCopyMustEnd, 1u);
        Store8(kCopyWasStopped, 1);
        Call(ctx, base, level_load_ahead_step);
    } while (Load32(kCopyRuns) != 0);
    return ctx.r3.u32;
})

// Tells how large the file of a level is that lies on the hard disk or is being copied there. The page that shows how far the loading is needs it.
//   In:  r3 level: the name of the level
//   Out: r3 = how many bytes, 0 when it is neither there nor being copied
// (name unconfirmed)
H3_REPLACE_INT(821F5428, level_copy_get_size, {
    constexpr uint32_t kSizes = 0x829AE8D0, kSizeOfCopy = 0x829DF214, kCopyStep = 0x829DF220;
    const uint32_t level = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t copy = Call(ctx, base, map_file_find, level);
    // There are 15 places for copies, 0x3010 bytes for each {.., +8 the head of the file {"head", version, size, ..}}
    if (copy != kNone && 14 >= copy)
        return Load32(kSizes + copy * 0x3010);
    const uint32_t loadState = Call(ctx, base, map_get_load_state, level);
    // It is being copied: from step 7 on the size is known
    if (loadState == 2 && int32_t(Load32(kCopyStep)) >= 7)
        return Load32(kSizeOfCopy);
    return 0;
})

// Reads the first 12 KB of a copy of a level and tests whether it is a right one.
//   In:  r3 copy: the number of the copy (0 to 14)
//   Out: r3 = 1 when it is right
H3_REPLACE_INT(821F5530, level_copy_read_header, {
    constexpr uint32_t kIsDone = 0x82084F90;
    const uint32_t copy = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(0), 0);
    Call(ctx, base, level_copy_get_path, copy, frame.Address(16));
    const uint32_t entryBytes = copy * 0x3010;
    const uint32_t header = entryBytes + kLevelCopyHeads;
    // The head has 0x3000 bytes, right at the beginning of the file
    Call(ctx, base, file_work_begin, Load32(kLevelCopies + entryBytes), header, 0x3000u, 0u, 0u, 9u, frame.Address(0), frame.Address(4));
    // Wait until it has come
    Call(ctx, base, wait_until_done, frame.Address(4), kIsDone, 0u);
    const uint32_t bytesRead = Load32(frame.Address(0));
    Barrier();
    // Only a whole head can be right. The check looks at its version, its sums and its signature
    if (bytesRead != 0x3000)
        return 0;
    const uint32_t isRight = Call(ctx, base, cache_file_header_verify, header);
    if (True(isRight))
        return 1;
    return 0;
})

// Chooses which of two copies of levels is thrown away for a new one: the one that was used longer ago, or a wrong one whose date lies in the
// future.
//   In:  r3 first: the first copy, or none
//        r4 wanted: the second one, or none
//   Out: r3 = 1 when it is the second one, 0 when it is the first one
// (name unconfirmed)
H3_REPLACE_INT(821F5750, level_copy_is_better_to_replace, {
    constexpr uint32_t kDates = 0x829AEA0C;
    const uint32_t first = ctx.r3.u32, wanted = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // What date is it now?
    Call(ctx, base, system_get_date, frame.Address(8));
    Store64(frame.Address(0), Load64(frame.Address(8)));
    // If there is only one, it is that one
    if (first == kNone)
        return 1;
    if (wanted == kNone)
        return 0;
    const uint32_t firstBytes = first * 0x3010;
    const uint32_t firstDate = firstBytes + kDates;
    const uint32_t firstToNow = Call(ctx, base, CompareFileTime, firstDate, frame.Address(0));
    // A date after today can't be right (the clock was changed, or the file is broken): such a copy goes first
    if (int32_t(firstToNow) > 0)
        return 0;
    const uint32_t secondBytes = wanted * 0x3010;
    const uint32_t secondDate = secondBytes + kDates;
    const uint32_t secondToNow = Call(ctx, base, CompareFileTime, secondDate, frame.Address(0));
    if (int32_t(secondToNow) > 0)
        return 1;
    const uint32_t firstSize = Call(ctx, base, level_copy_get_room, first);
    const uint32_t secondSize = Call(ctx, base, level_copy_get_room, wanted);
    // The one with more room goes; with as much room or less for the second one, the older one of them counts
    if (firstSize < secondSize)
        return 1;
    const uint32_t secondToFirst = Call(ctx, base, CompareFileTime, secondDate, firstDate);
    if (int32_t(secondToFirst) < 0)
        return 1;
    return 0;
})

// Writes the path of a copy of a level, such as "cache0:\\cache003.map".
//   In:  r3 copy: the number of the copy (0 to 14)
//        r4 out: gets the path
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821F5AF0, level_copy_get_path, {
    const uint32_t copy = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kNoText = 0x820009C0, kRooms = 0x820392DC, kPathFormat = 0x8203D548, kRootOfFirst = 0x82021314, kRootOfSecond = 0x82021334,
                       kEnding = 0x8203AF20;
    GuestFrame frame(ctx, base, 80);
    // Is it a right number? Five kinds of copies {first number, last number, how large they can be}: 0 the menu, 1 and 2 what
    // levels share, 3 to 12 multiplayer levels, 13 and 14 levels of the campaign
    bool isRight = false;
    for (uint32_t kind = 0; kind < 5 && !isRight; ++kind)
        isRight = int32_t(copy) >= int32_t(Load32(kRooms + kind * 12)) && int32_t(copy) <= int32_t(Load32(kRooms + kind * 12 + 4));
    // An empty path, if it isn't
    Call(ctx, base, csstrncpy, out, kNoText, 256u);
    Store8(out + 255, 0);
    if (!isRight)
        return out;
    // The first ten copies are on one part of the hard disk, the other five on a second one
    const uint32_t root = int32_t(copy) <= 9 ? kRootOfFirst : copy <= 14 ? kRootOfSecond : 0u;
    return Call(ctx, base, text_print_limited, out, 256u, kPathFormat, root, copy, kEnding);
})

// When a level ends: waits until no page with sounds is being loaded or heard, at most five seconds in all, and gives them back.
//   In:  nothing
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821F6118, sound_pages_wait_and_release, {
    GuestFrame frame(ctx, base, 64);
    const uint32_t begin = Call(ctx, base, system_milliseconds), pageAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, Load32(kSoundPieces));
    const auto NextPage = [&] {
        const uint32_t page = Call(ctx, base, data_iterator_next, search);
        Store32(pageAt, page);
        return page;
    };
    // Go through the pages with sounds, 40 bytes each {.., +2 and +3 (bytes) how many use them, .., +28 its state: 2 it is just being loaded, .., +36
    // where it is in the memory}
    for (uint32_t page = NextPage(); page != 0; page = NextPage())
    {
        const uint32_t place = (Load32(search + 4) & 0xFFFF) * 40;
        const auto IsBusy = [&] {
            const uint32_t entry = Load32(Load32(kSoundPieces) + 68) + place;
            if (Load8(entry + 2) != 0 || Load8(entry + 3) != 0)
                return true;
            const uint32_t state = Load32(entry + 28);
            Barrier();
            return state == 2;
        };
        // Wait as long as somebody uses this one. Meanwhile the loading must go on, otherwise it would never end. (The five seconds are for all
        // pages together, because the time isn't taken anew)
        while (IsBusy())
        {
            Call(ctx, base, list_count_entries);
            Call(ctx, base, loading_update, Load32(kDataLoader));
            if (Call(ctx, base, system_milliseconds) - begin >= 5000)
                break;
        }
        // Its memory can be used for something else now
        const uint32_t block = Load32(Load32(page + 36) + 8);
        if (block != kNone)
            Call(ctx, base, cache_delete_entry, Load32(kSoundPageCache), block, 0u);
    }
    return 0;
})

// Is asked by a voice where the sound that it plays comes from now, and whether that sound still exists.
//   In:  r5 voice: {.., +40 which sound}
//        r6 placeAt: gets the place (see sound_channel_get_place)
//   Out: r3 = 1 when the sound still exists
// (name unconfirmed)
H3_REPLACE_INT(821FA4F8, sound_voice_get_place, {
    const uint32_t voice = ctx.r5.u32, placeAt = ctx.r6.u32;
    constexpr uint32_t kEntrySize = 36, kEntryCount = 56, kEntries = 68;  // in the table of the sounds that are played or wait for it
    constexpr uint32_t kIsOver = 1 << 0, kStaysWhereItIs = 1 << 4;        // bits of a sound, at +4
    GuestFrame frame(ctx, base, 16);
    // Does the number still belong to the same sound? Its upper half must be the one that stands at the beginning of the entry
    const uint32_t sound = Load32(voice + 40), table = Load32(kPendingSounds), place = sound & 0xFFFF;
    if (sound == kNone || int32_t(place) >= int32_t(Load32(table + kEntryCount)))
        return 0;
    const uint32_t entry = Load32(table + kEntries) + place * Load32(table + kEntrySize);
    if (Load16(entry) == 0 || Load16(entry) != sound >> 16 || (Load16(entry + 4) & kIsOver) != 0)
        return 0;
    if ((Load16(entry + 4) & kStaysWhereItIs) == 0)
        Call(ctx, base, sound_channel_get_place, sound, placeAt);
    return 1;
})

// Starts the system's player for sounds, makes the voices of all kinds, and a list of 392 notes for what the player tells.
//   In:  r3 settings: how the sound is to be {.., +24 the loudness of all}
//   Out: r3 = 1
H3_REPLACE_INT(821FAC18, sound_player_initialize, {
    constexpr uint32_t kMemoryForSound = 0x82017F58, kEntryReturnToFreeList = 0x82139528, kFirstNote = 0x8275E2C0, kLastNote = 0x827613A0,
                       kNotesAreReady = 0x827613D0, kNoteCount = 0x827613D4, kSoundInSpace = 0x829E4AF0;
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, console_get_free_memory, frame.Address(0));
    // How the player is to be started: memory, and on which parts of the processor it runs (the numbers aren't known in detail)
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(4), kMemoryForSound);
    Store8(frame.Address(0), 4);
    Store8(frame.Address(1), 5);
    Store8(frame.Address(2), 48);
    const uint32_t error = Call(ctx, base, XAudioInitialize, frame.Address(0));
    // The player is there: make its voices
    if (int32_t(error) >= 0)
    {
        Call(ctx, base, stub_empty);
        Call(ctx, base, stub_empty);
        Call(ctx, base, sound_effects_begin);
        Call(ctx, base, sound_make_effect_voices);
        Call(ctx, base, sound_make_covered_effect);
        Call(ctx, base, sound_ways_make);
        Call(ctx, base, sound_voices_begin, kSoundVoices, 0u, settings, 0u, kEntryReturnToFreeList);
        // For sounds in space: which loudspeakers there are (six), and how fast sound is
        ctx.f1.f64 = Real(settings + 24);
        Call(ctx, base, X3DAudioInitialize, 63u, 0u, kSoundInSpace);
        Store32(kSoundEngine, kSoundVoices);
    }
    // Two lists for several threads: notes that were sent, and free ones
    Store64(kSoundsSent, 0);
    Store64(kSoundMessagesFree, 0);
    // 392 notes, 32 bytes each. The first word of each is the next one in a list
    for (uint32_t i = 0; i < 392; ++i)
        Store32(kFirstNote + i * 32, 0);
    Store8(kNotesAreReady, 1);
    Store32(kNoteCount, 392);
    // Put them into the list of free ones, the last one first, so that the first one is on top
    for (uint32_t note = kLastNote; note >= kFirstNote; note -= 32)
    {
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kSoundMessagesFree, note);
    }
    Call(ctx, base, console_get_free_memory, frame.Address(0));
    return 1;
})

// Prepares the sound that belongs to the state of the game: the table of sounds that repeat, what the surroundings do, and the sounds
// that scripts start.
//   Out: r3 = nothing of use
H3_REPLACE_INT(821FBEE8, game_sound_initialize, {
    constexpr uint32_t kNameOfLooping = 0x8203DB6C, kNameOfGlobals = 0x8203DB84, kNameOfImpulses = 0x8203DB98, kLoopingMemory = 0x82761400,
                       kGlobalsMemory = 0x8276140C, kImpulsesMemory = 0x82761418, kFirstNote = 0x829E4C40, kLastNote = 0x829E6C00,
                       kNotesSent = 0x829E6C40, kNotesFree = 0x829E6C48, kNotesAreReady = 0x829E6C50, kNoteCount = 0x829E6C54;
    GuestFrame frame(ctx, base, 32);
    // Two lists for several threads: notes that were sent, and free ones
    Store64(kNotesSent, 0);
    Store64(kNotesFree, 0);
    // 128 notes, 64 bytes each. The first word of each is the next one in a list
    for (uint32_t i = 0; i < 128; ++i)
        Store32(kFirstNote + i * 64, 0);
    Store8(kNotesAreReady, 1);
    Store32(kNoteCount, 128);
    // Put them into the list of free ones, the last one first
    for (uint32_t note = kLastNote; note >= kFirstNote; note -= 64)
    {
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kNotesFree, note);
    }
    // Three pieces of the game's state, which are saved with it: 1,024 sounds that repeat, 344 bytes for the surroundings, and
    // 32 sounds of scripts with 16 bytes each
    const uint32_t table = Call(ctx, base, data_make, kNameOfLooping, 1024u, 28u, 0u, kLoopingMemory);
    Store32(Load32(ctx.r13.u32) + tls::kLoopingSounds, table);
    const uint32_t soundState = Call(ctx, base, sound_environment_take_state, kGlobalsMemory, kNameOfGlobals, 0u, 344u);
    Store32(Load32(ctx.r13.u32) + tls::kGameSound, soundState);
    const uint32_t scriptedState = Call(ctx, base, scripted_sounds_take_state, kImpulsesMemory, kNameOfImpulses, 0u, 512u);
    Store32(Load32(ctx.r13.u32) + tls::kScriptedSounds, scriptedState);
    return scriptedState;
})

// Clears the sound that belongs to the state of the game when a level begins: no sound repeats, no echo, and full loudness.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821FC020, game_sound_initialize_for_new_map, {
    constexpr uint32_t kAllClasses = 0x820009C0, kTwoSeconds = 0x820242D8, kMusic = 0x8203D740,
                       kScriptedDialog = 0x8203DBCC;  // (kAllClasses: an empty text)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double nothing = Real(kZero), one = Real(kOne);
    if (TlsSlot(ctx, tls::kLoopingSounds) != 0)
    {
        Store8(TlsSlot(ctx, tls::kLoopingSounds) + 41, 1);
        const uint32_t table = Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLoopingSounds));
        // Four listeners, 12 bytes each {-1, -1, a byte 0}: they are nowhere yet. (Three bytes behind the 0 are what was on the stack)
        const uint32_t sounds = TlsSlot(ctx, tls::kGameSound);
        Store8(frame.Address(8), 0);
        Store32(sounds, kNone);
        Store32(sounds + 4, kNone);
        Store32(sounds + 8, Load32(frame.Address(8)));
        Copy(sounds + 12, sounds, 36);
        Store32(sounds + 52, 0);
        // 128 rooms, all without an echo: fraction 0 as a number of 16 bits
        ctx.f1.f64 = nothing;
        ctx.f2.f64 = nothing;
        ctx.f3.f64 = one;
        const uint32_t noEcho = Call(ctx, base, real_quantize, table, 0u, 0u, 16u, 0u, 0u);
        for (uint32_t i = 0; i < 128; ++i)
            Store16(sounds + 56 + i * 2, noEcho);
        Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kScriptedSounds), kNone, 512u);
        // Four kinds of loudness begin at 1. (What 8000 is isn't known; it may be a frequency)
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(sounds + 312 + i * 4, one);
        Store32(sounds + 328, 8000);
        StoreFloat(sounds + 332, nothing);
        StoreFloat(sounds + 340, nothing);
    }
    // The table of repeating sounds marks its entries with numbers that begin with the letters "mu" and the highest bit, so that
    // an old number isn't taken for a new one
    Call(ctx, base, csstrncpy, kLoopingSoundSalt, kMusic, 2u);
    Store16(kLoopingSoundOrder, 0);
    Store16(kLoopingSoundSalt, Load8(kLoopingSoundSalt) | uint32_t(Load8(kLoopingSoundSalt + 1)) << 8 | 0x8000);
    const uint32_t isRunning = Call(ctx, base, game_engine_is_running);
    if (!True(isRunning))
        return isRunning;
    // At the beginning of a match: everything silent at once, then up to full loudness within two seconds, but what is spoken
    // for scripts at once
    const auto SetLoudness = [&](uint32_t classes, double loudness, double seconds) {
        ctx.f1.f64 = loudness;
        const uint32_t decibels = Call(ctx, base, gain_to_decibels);
        ctx.f1.f64 = seconds;
        return Call(ctx, base, sound_classes_set_gain, classes, decibels, 0u, 0u);
    };
    SetLoudness(kAllClasses, nothing, nothing);
    SetLoudness(kAllClasses, one, Real(kTwoSeconds));
    return SetLoudness(kScriptedDialog, one, nothing);
})

// Lets a script start a sound that comes from a direction around the player, as when something is heard far behind them.
//   In:  r3 sound: the tag of the sound
//        f1 angle: the direction in degrees
//        f2 loudness: how loud
//   Out: r3 = nothing of use
H3_REPLACE_INT(821FD238, sound_impulse_start_3d, {
    constexpr uint32_t kRadiansPerDegree = 0x82024FD4, kZeroY = 0x8203AA94, kZeroZ = 0x8203AA98, kNoTurnX = 0x8203AAA8, kNoTurnY = 0x8203AAAC,
        kNoTurnZ = 0x8203AAB0, kNoTurnW = 0x8203AAB4;
    const double loudness = ctx.f2.f64;
    const double angle = ctx.f1.f64;
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    uint32_t result = sound;
    if (sound == kNone)
        return result;
    double turn = angle;
    uint32_t userAt = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
    uint32_t user = 0;
    // Which is the first player at this console? (+184 the players of the four users)
    while (true)
    {
        if (Load32(userAt) == kNone)
        {
            const uint32_t next = user + 1;
            if (int32_t(next) >= 4)
                break;
            userAt = userAt + 4;
            user = next;
            continue;
        }
        if (user == kNone)
            break;
        const uint32_t mixer = Load32(kSoundSystem);
        const uint32_t listenerBytes = user * 80;
        // Where that player hears from: 80 bytes for each {.., +182 (byte) 1 = it is known, +184 the turn and the place}
        const uint32_t listener = listenerBytes + mixer;
        if (Load8(listener + 182) == 0)
            break;
        ctx.f1.f64 = Single(turn * Real(kRadiansPerDegree));
        // The direction as an arrow, then as long as the sound can be heard
        Call(ctx, base, vector_from_angle, frame.Address(0));
        Call(ctx, base, sound_get_minimum_distance, sound);
        const double distance = ctx.f1.f64;
        StoreFloat(frame.Address(0), Single(Real(frame.Address(0)) * distance));
        StoreFloat(frame.Address(4), Single(distance * Real(frame.Address(4))));
        StoreFloat(frame.Address(8), Single(Real(frame.Address(8)) * distance));
        // From the ears of the player into the level
        Call(ctx, base, matrix4x3_transform_point, listener + 184, frame.Address(0), frame.Address(16));
        const uint32_t noTurnY = Load32(kNoTurnY);
        const uint32_t noTurnZ = Load32(kNoTurnZ);
        const uint32_t noTurnW = Load32(kNoTurnW);
        // The place of the sound: {the place, +12 the turn (none), +28 the speed (it stands still), +40 the room}
        Store32(frame.Address(28), Load32(kNoTurnX));
        Store32(frame.Address(32), noTurnY);
        Store32(frame.Address(36), noTurnZ);
        Store32(frame.Address(40), noTurnW);
        Store32(frame.Address(44), Load32(kZeroVector));
        Store32(frame.Address(48), Load32(kZeroY));
        Store32(frame.Address(52), Load32(kZeroZ));
        Call(ctx, base, cluster_reference_from_point, frame.Address(56), frame.Address(16));
        ctx.f1.f64 = loudness;
        return Call(ctx, base, sound_start_at_place, sound, frame.Address(16));
    }
    return result;
})

// Tells a script how long a sound that is spoken still goes on, so that the script can wait for its end.
//   In:  r3 sound: the tag of the sound
//   Out: r3 = the time in thirtieths of a second
H3_REPLACE_INT(821FDE38, sound_impulse_language_time, {
    const uint32_t sound = ctx.r3.u32;
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double nothing = Real(kZero), half = Real(kHalf);
    // Look for the sound in the list of 32 {the sound, +4 when it began, .., +12 which form of it is played}
    const uint32_t sounds = TlsSlot(ctx, tls::kScriptedSounds), number = frame.Address(0);
    uint32_t entry = 0;
    for (uint32_t i = 0; sound != kNone && entry == 0 && i < 32; ++i)
        if (Load32(sounds + i * 16) == sound)
            entry = sounds + i * 16;
    double secondsLeft = nothing;
    if (entry != 0)
    {
        // How long the sound is in the language of the console
        Call(ctx, base, sound_permutation_get_duration, sound, entry + 12);
        const double seconds = ctx.f1.f64;
        // What is left of it, in ticks and then in seconds. (The original turns the numbers round on the stack)
        const uint32_t time = TlsSlot(ctx, kGameTime), ticksPerSecond = SignedShort(time + 4);
        const double secondsPerTick = Real(time + 8);
        Store64(number, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(number, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
        const uint32_t ticksLeft = Load32(number) - Load32(time + 12) + Load32(entry + 4);
        Store64(number, uint64_t(int64_t(int32_t(ticksLeft))));
        const double left = Single(ToReal(ticksLeft) * secondsPerTick);
        secondsLeft = left > nothing ? left : nothing;
    }
    // Rounded to the nearest number
    Store32(number, ToWhole(Single(secondsLeft * Real(kThirty) + half)));
    return Load32(number);
})

// Tests whether a piece of memory can be read: tries it in the largest steps that fit. If the processor refuses, the memory can't be used.
//   In:  r3 begin: where it begins
//        r4 size: how long it is
//   Out: r3 = 0 when it can be read, 1 when it can't
// (name unconfirmed)
H3_REPLACE_INT(82205CC0, memory_test_readable, {
    const uint32_t begin = ctx.r3.u32, size = ctx.r4.u32;
    constexpr uint32_t kSizes = 4;
    GuestFrame frame(ctx, base, 96);
    const uint32_t number = frame.Address(0), sizes = frame.Address(16), piece = frame.Address(16);
    // The largest step that fits without a rest: 8, 4, 2 or 1 bytes. (There is always one: a step of 1 fits everything)
    for (uint32_t i = 0; i < kSizes; ++i)
        Store32(sizes + i * 4, 8 >> i);
    uint32_t step = 0;
    for (uint32_t i = 0; i < kSizes && step == 0; ++i)
        if (size % Load32(sizes + i * 4) == 0)
            step = Load32(sizes + i * 4);
    // Copy the memory step by step. If that isn't possible, the original ends here and gives 1
    Store64(piece, 0);
    for (uint32_t i = 0; i < size / step; ++i)
    {
        Store32(number, i);
        Call(ctx, base, memory_move, piece, begin + i * step, step);
    }
    Store32(number, size / step);
    return 0;
})

// Prepares what multiplayer games need: 128 free notes for events, the state of the rules, and what the players are told.
//   Out: r3 = nothing of use
H3_REPLACE_INT(82205E90, game_engine_initialize, {
    constexpr uint32_t kNameOfGlobals = 0x8203DFCC, kNameOfLocalGlobals = 0x8203DFE0, kLocalMemory = 0x8276148C, kGlobalsMemory = 0x82761498,
                       kFirstNote = 0x829E6C80, kLastNote = 0x829E7470, kNotesAreReady = 0x829E7490, kNoteCount = 0x829E7494;
    GuestFrame frame(ctx, base, 48);
    Store64(kButtonMessages, 0);
    Store64(kButtonMessagesFree, 0);
    // 128 notes, 16 bytes each. The first word of each is the next one in a list
    for (uint32_t i = 0; i < 128; ++i)
        Store32(kFirstNote + i * 16, 0);
    Store8(kNotesAreReady, 1);
    Store32(kNoteCount, 128);
    // Put them into the list of free ones, the last one first
    for (uint32_t note = kLastNote; note >= kFirstNote; note -= 16)
    {
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kButtonMessagesFree, note);
    }
    Store32(kFadeWasSent, 0);
    // Two pieces of the game's state: one that all consoles share (0x157F0 bytes), and one only for this console
    const uint32_t sharedState = Call(ctx, base, game_engine_take_state, kGlobalsMemory, kNameOfGlobals, 0u, 0x157F0u);
    Store32(Load32(ctx.r13.u32) + tls::kGameEngineGlobals, sharedState);
    const uint32_t localState = Call(ctx, base, game_engine_texts_take_state, kLocalMemory, kNameOfLocalGlobals, 0u, 196u);
    Store32(Load32(ctx.r13.u32) + tls::kLocalGameEngineGlobals, localState);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kGameEngineGlobals), 0u, 0x157F0u);
    Call(ctx, base, memory_fill, localState, 0u, 196u);
    // No kind of game yet
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228, 0);
    // Nothing is noted yet in any of the 64 places
    for (uint32_t k = 0, placeAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xF9A8; k < 64; ++k, placeAt += 20)
        Store32(placeAt, kNone);
    return localState;
})

// Counts how many sides take part in a multiplayer game: teams when there are teams, else players.
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82207368, engine_count_sides, {
    constexpr uint32_t kTeams = 8, kHasTeams = 8, kTeamsThatPlay = 14;
    GuestFrame frame(ctx, base, 32);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    uint32_t count = 0;
    if (True(Call(ctx, base, engine_has_teams)))
    {
        // Teams: count the bits of those that take part
        for (uint32_t team = 0; team < kTeams; ++team)
            if (EngineOfMatch(ctx) != 0 && (Load32(Match()) & kHasTeams) != 0 && (Load16(Match() + kTeamsThatPlay) & ShiftBit(team)) != 0)
                ++count;
    }
    else
    {
        // Everybody for themselves: count the players
        const uint32_t player = frame.Address(0), search = frame.Address(4);
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        Store32(player, Call(ctx, base, data_iterator_next, search));
        for (; Load32(player) != 0; ++count)
            Store32(player, Call(ctx, base, data_iterator_next, search));
    }
    return Signed16(count);
})

// Finds out whether a round of a multiplayer game is over because nobody is left to play against, or because somebody has reached the
// goal, and why.
//   In:  r3 winner: gets the side that has won: a team, or a player if there are no teams
//        r4 isDraw: 0, or gets whether nobody has won
//        r5 reason: 0, or gets the reason: 2 only one side is left, 3 nobody is left, 4 the kind of game says so
//   Out: r3 = 1 when it is over
// (name unconfirmed)
H3_REPLACE_INT(822075A8, engine_round_has_winner, {
    constexpr uint32_t kOneSideIsLeft = 2, kNobodyIsLeft = 3, kRulesSaySo = 4;  // reasons
    constexpr uint32_t kForge = 5, kKindOfGame = 0, kHasWinner = 220;           // a kind of game; functions of a kind of game
    const uint32_t winnerAt = ctx.r3.u32, isDrawAt = ctx.r4.u32, reasonAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    bool isOver = false, isDraw = false;
    uint32_t reason = 0;
    if (EngineOfMatch(ctx) != 0)
    {
        // The last player who is still in the round, how many teams have somebody in it, and how many have players at all
        const uint32_t teamsInRoundAt = frame.Address(0), teamsAt = frame.Address(4), lastPlayerAt = frame.Address(8);
        Store32(lastPlayerAt, kNone);
        const uint32_t sides = Call(ctx, base, engine_count_sides);
        Call(ctx, base, players_count_teams, lastPlayerAt, teamsInRoundAt, teamsAt);
        // The round is over when fewer than two teams are still in it. The forge needs only one, and so does a game that had only one side from
        // the beginning, as when somebody plays alone
        const bool needsTwo = int16_t(sides) > 1 && CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kKindOfGame) != kForge;
        const int32_t least = needsTwo ? 2 : 1;
        isOver = int32_t(Load32(teamsInRoundAt)) < least;
        // If the other teams have really left the game, it counts as if nobody had won
        isDraw = int32_t(Load32(teamsAt)) < least;
        if (isOver)
        {
            // The one who is left has won: the team, if there are teams
            reason = needsTwo ? kOneSideIsLeft : kNobodyIsLeft;
            if (const uint32_t last = Load32(lastPlayerAt); last != kNone)
                Store32(winnerAt, True(Call(ctx, base, engine_has_teams)) ? Load32(TlsElement(ctx, kPlayers, last, 880) + 312) : last);
        }
        else if (True(CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kHasWinner, winnerAt)))
        {
            isOver = true;
            reason = kRulesSaySo;
        }
    }
    // Tell the asker
    if (isDrawAt != 0)
        Store8(isDrawAt, isDraw ? 1 : 0);
    if (reasonAt != 0)
        Store32(reasonAt, reason);
    return isOver ? 1 : 0;
})

// Tells which place a player has in a multiplayer game. The table has two numbers for each place, so that equal points can be shown.
//   In:  r3 the player
//   Out: r3 = the place from 0 on, or none
// (name unconfirmed)
H3_REPLACE_INT(82207890, player_get_place, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t playerPlace = Call(ctx, base, leaders_get_player_place, player,
        (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
    if (playerPlace == kNone)
        return playerPlace;
    return uint32_t(int32_t(playerPlace) / 2);
})

// Tells which place a team has in a multiplayer game.
//   In:  r3 the team
//   Out: r3 = the place from 0 on, or none
// (name unconfirmed)
H3_REPLACE_INT(822078F8, team_get_place, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t teamPlace = Call(ctx, base, leaders_get_team_place, team, (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
    if (teamPlace == kNone)
        return teamPlace;
    return uint32_t(int32_t(teamPlace) / 2);
})

// Tells whether all teams share the first place.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82207960, teams_are_all_first, {
    GuestFrame frame(ctx, base, 64);
    for (uint32_t team = 0; team < 8; ++team)
    {
        // Is this one of the teams that take part? Kinds 1 to 10 are real ones, bit 3 of the first word says that there are teams,
        // and +14 has a bit for each team
        const uint32_t isTeamGame = EngineOfMatch(ctx) == 0
            || (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & 8) == 0 ? 0u : 1u;
        if (!True(isTeamGame) || int32_t(team) < 0 || int32_t(team) >= 8
            || (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 14)) & ShiftBit(team)) == 0)
            continue;
        // At the end of the match all rounds count, otherwise only this one
        const uint32_t teamPlace = Call(ctx, base, leaders_get_team_place, team,
            (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
        // The lowest bit of a place says that it is shared: 0 and 1 are the first place
        if (teamPlace != kNone && int32_t(uint32_t(int32_t(teamPlace) / 2)) > 0)
            return 0;
    }
    return 1;
})

// Tells whether all players share the first place.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82207A78, players_are_all_first, {
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t hasPlayer = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(hasPlayer))
        return 1;
    uint32_t index = 0;
    while (true)
    {
        const uint32_t playerPlace = Call(ctx, base, leaders_get_player_place, Load32(frame.Address(8)),
            (uint32_t(Load8(TlsSlot(ctx, kGame) + 63528)) != 0 ? 1u : 0u));
        if (playerPlace != kNone && int32_t(uint32_t(int32_t(playerPlace) / 2)) > 0)
        {
            const uint32_t next = index + 1;
            if (next == 1)
                return 0;
            return 0;
        }
        const uint32_t hasNext = Call(ctx, base, players_iterator_next_active, frame.Address(0));
        index = index + 1;
        if (!True(hasNext))
            break;
    }
    // One player alone doesn't count
    if (index == 1)
        return 0;
    return 1;
})

// Takes away what lies around in a multiplayer game: weapons that nobody touches any more, bodies, and other loose things. How soon that happens
// depends on how full the level is. Each thing is only looked at once a second.
//   In:  r3 leftover: given back on a console that isn't the host
//   Out: r3 = nothing of use
H3_REPLACE_INT(82207BF0, garbage_collect_multiplayer, {
    // Seconds, twice each: for a level with much room and for a full one. 30 and 30 for weapons, 30 and 5 for bodies at rest, 90 and 15 since
    // the death, 15 and 5 for other things at rest, 90 and 10 since they are loose
    constexpr uint32_t kItemSeconds = 0x82035CCC, kBodyRestSeconds = 0x82035CD4, kDeadSeconds = 0x82035CDC, kThingRestSeconds = 0x82035CE4;
    constexpr uint32_t kThingSeconds = 0x82035CEC;
    constexpr uint32_t kCharacter = 0, kWeapon = 2, kEquipment = 3;    // types of objects
    constexpr uint32_t kWantedTypes = 0x40F, kCanBeAPlayer = 0x1003;  // one bit for each type: 0 to 3 and 10; 0, 1 and 12
    constexpr int32_t kTurns = 30;                                    // each thing gets its turn once in so many ticks
    constexpr uint32_t kIsMoved = 1, kIsLoose = 2, kIsDead = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // Only the host decides that; the others are told
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t search = frame.Address(64), playerSearch = frame.Address(52);
    BeginObjectSearch(search, kWantedTypes);
    const uint32_t fullness = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81220), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const auto IsLongAgo = [&](uint32_t tick, uint32_t seconds) {
        return !(Single(ToReal(now - tick) * Real(TlsSlot(ctx, kGameTime) + 8)) < Real(seconds + fullness * 4));
    };
    const auto IsWalkedTo = [&](uint32_t object) { return True(Call(ctx, base, object_is_walked_to, object)); };

    // Weapons and equipment. One of the level's own stays, unless it was moved or is empty. +353 is not 0 while somebody has it, +360 since
    // when it lies there. The last condition keeps every piece of equipment, so it never goes
    const auto MayItemGo = [&](uint32_t object, uint32_t data, bool hasAmmo) {
        if (True(Call(ctx, base, engine_list_contains, object)) && (Load8(data + 352) & kIsMoved) == 0 && hasAmmo)
            return false;
        if ((IsWalkedTo(object) && hasAmmo) || Load8(data + 353) != 0)
            return false;
        return IsLongAgo(Load32(data + 360), kItemSeconds) && Load8(data + 154) != kEquipment;
    };
    // Things that belong to the kind of game, such as a flag or a ball: the kind of game may say that they can go
    const auto MayGoalGo = [&](uint32_t object) {
        const uint32_t rules = Call(ctx, base, multiplayer_engine_get);
        if (rules != 0 && !True(CallMethod(ctx, base, rules, 228, object)))
            return false;
        return !IsWalkedTo(object);
    };
    const auto MayGo = [&](uint32_t object, uint32_t data, uint32_t type) {
        switch (type)
        {
        case kWeapon:
        {
            // +1028 of its tag: 0 for a real weapon, otherwise what it is in a game
            const uint32_t goalKind = Load16(TagData(Load32(Data(ctx, object))) + 1028);
            const bool hasAmmo = True(Call(ctx, base, weapon_has_ammo, object));
            return goalKind == 0 ? MayItemGo(object, data, hasAmmo) : MayGoalGo(object);
        }
        case kEquipment:
            return MayItemGo(object, data, true);
        case kCharacter:
            // A body goes when it hasn't moved for a while (+168), or in any case some time after the death (+908)
            return (Load32(data + 276) & kIsDead) != 0
                && (IsLongAgo(Load32(data + 168), kBodyRestSeconds) || IsLongAgo(Load32(data + 908), kDeadSeconds));
        default:
            // A loose thing goes some time after +288, or sooner if it hasn't moved for a while
            return (Load8(data + 282) & kIsLoose) != 0 && int32_t(now) >= int32_t(Load32(data + 288))
                && (IsLongAgo(Load32(data + 168), kThingRestSeconds) || IsLongAgo(Load32(data + 288), kThingSeconds));
        }
    };
    // Is it the body of a player now (+40), or was it last (+44)?
    const auto IsBodyOfPlayer = [&](uint32_t object) {
        const auto NextPlayer = [&] {
            const uint32_t player = Call(ctx, base, data_iterator_next, playerSearch);
            Store32(frame.Address(48), player);
            return player;
        };
        BeginTableSearch(playerSearch, TlsSlot(ctx, kPlayers));
        for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
            if (Load32(player + 40) == object || Load32(player + 44) == object)
                return true;
        return false;
    };

    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), object = Load32(search + 20);
        if (int32_t(object & 0xFFFF) % kTurns != int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) % kTurns)
            continue;
        const uint32_t type = Load8(data + 154);
        if (!MayGo(object, data, type) || ((ShiftBit(type) & kCanBeAPlayer) != 0 && IsBodyOfPlayer(object)))
            continue;
        Call(ctx, base, object_set_fixed_in_physics, object, 0u);
        Call(ctx, base, object_delete, object);
    }
    return ctx.r3.u32;
})

// What happens when a multiplayer game goes into another state: 1 a round begins, 3 a round is over.
//   In:  r3 state: the new state
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82209DC8, game_engine_set_state, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (state == 1)
    {
        // From now on the time of the round runs
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57612, Load32(TlsSlot(ctx, kGameTime) + 12));
        const uint32_t leftover = Call(ctx, base, players_clear_life_counters);
        // Function 7 of the kind of game: a round begins
        if (EngineOfMatch(ctx) != 0)
            return CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), 28);
        return leftover;
    }
    if (state != 3)
        return state;
    // After a round the level is cleaned up, and each player gets the number of lives anew. (More than 5 can't be right and
    // counts as 0)
    Call(ctx, base, round_clear_level);
    const uint32_t playerAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        return player;
    };
    for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
    {
        const uint32_t lives = Load8(Call(ctx, base, game_get_rules) + 312);
        Store8(player + 724, lives <= 5 ? lives : 0);
    }
    return 0;
})

// Puts together what the small table of points on the screen shows for a player: their points, those of the best other side, the time that is left,
// and who speaks.
//   In:  r3 user: which player at this console
//        r4 out: gets 440 bytes {the kind of game, +4 its name, .., +68 (byte) sudden death, +69 (byte) the time is limited, +70 the time as a
//        text, .., +110 (byte) the first five seconds, +111 (byte) 1, .., +116 the own color, +120 the own points, +124 (byte) there is another
//        side, +128 its color, +132 its points, +136 which one it is, +140 (byte) the own side is ahead, +144 the points to win, +148 (byte)
//        somebody speaks, +150 who}
//   Out: r3 = 1 when there is something to show
// (name unconfirmed)
H3_REPLACE_INT(8220B4B8, scoreboard_make_for_user, {
    constexpr uint32_t k255 = 0x82000A2C, kTextFormat = 0x8203E030;
    constexpr uint32_t kTeams = 8, kPlayerBytes = 880, kName = 280, kTeam = 312, kFullBytes = 440;
    constexpr int32_t kTicksOfSpeech = 4, kSecondsOfBeginning = 5;
    constexpr uint32_t kLowest = 0xFFFF8000;  // below all points (-32768)
    const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 784);
    const bool hasEngine = EngineOfMatch(ctx) != 0;
    const uint32_t ownPlayer = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) : kNone;
    // Begin with an empty one
    Call(ctx, base, memory_fill, out, 0u, kFullBytes);
    Store32(out, Call(ctx, base, match_get_kind_of_game));
    if (ownPlayer == kNone || !hasEngine)
        return 0;
    // If one point is enough for a round, the rounds are counted instead of the points
    const uint32_t countsRounds = Call(ctx, base, game_engine_get_points_to_win) == 1 ? 1 : 0;

    // Who speaks? For each user and player the state for this console has a number (+68): for how many ticks that player has been heard without a
    // break. From 4 ticks on it counts, and the one who began last is shown
    const uint32_t cursor = frame.Address(64), handleAt = frame.Address(72);
    const auto NextPlayer = [&] { return True(Call(ctx, base, players_iterator_next_active, cursor)); };
    int32_t shortest = 0x7FFF;
    uint32_t speaker = kNone;
    BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
    while (NextPlayer())
    {
        const uint32_t other = Load32(handleAt);
        const int32_t ticks = Short(TlsSlot(ctx, kGameEngineTexts) + 68 + user * 32 + (other & 0xFFFF) * 2);
        if (ticks < kTicksOfSpeech || ticks >= shortest)
            continue;
        speaker = other;
        shortest = ticks;
    }
    if (speaker != kNone)
    {
        Store8(out + 148, 1);
        Call(ctx, base, wide_text_print, out + 150, 32u, kTextFormat, TlsElement(ctx, kPlayers, speaker, kPlayerBytes) + kName);
    }

    const uint32_t player = TlsElement(ctx, kPlayers, ownPlayer, kPlayerBytes);
    const bool isShown = Load32(player + kTeam) < 16;
    if (isShown)
    {
        // The rules {.., +20 the name, .., +261 minutes for a round, +262 how many rounds}
        const auto Rules = [&] { return RulesOfMatch(ctx); };
        Call(ctx, base, wide_text_print, out + 4, 32u, kTextFormat, Rules() + 20);
        Store8(out + 69, Load8(Rules() + 261) != 0 ? 1 : 0);
        Call(ctx, base, round_time_get_text, out + 70);
        // The first five seconds of a round
        const int32_t ticks = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57612));
        Store8(out + 110, std::max(ticks, 0) < Short(TlsSlot(ctx, kGameTime) + 4) * kSecondsOfBeginning ? 1 : 0);
        // How many points are needed to win
        const uint32_t rounds = countsRounds != 0 ? Load8(Rules() + 262) : 1;
        Store32(out + 144, Call(ctx, base, game_engine_get_points_to_win) * rounds);

        // A color as one number, with a byte each for full, red, green and blue
        const auto Pack = [&](uint32_t colorAt) {
            const auto ToByte = [&](uint32_t fractionAt) {
                Store32(frame.Address(32), ToWhole(Single(Real(fractionAt) * Real(k255))));
                return Load32(frame.Address(32));
            };
            const uint32_t red = ToByte(colorAt), green = ToByte(colorAt + 4), blue = ToByte(colorAt + 8);
            return 0xFF000000 | red << 16 | green << 8 | blue;
        };
        const bool hasTeams = True(Call(ctx, base, engine_has_teams));
        const auto ColorOf = [&](uint32_t side) {
            if (hasTeams)
            {
                const uint32_t color = frame.Address(40);
                Call(ctx, base, multiplayer_color_get, frame.Address(64), side);
                Copy(color, frame.Address(64), 12);
                return Pack(color);
            }
            const uint32_t colors = frame.Address(80);
            Call(ctx, base, object_get_change_colors, kNone, 0u, TlsElement(ctx, kPlayers, side, kPlayerBytes) + 113, colors);
            return Pack(colors);
        };
        // The best of the other sides
        uint32_t points, best = kNone, bestPoints = kLowest;
        const auto Compare = [&](uint32_t side, uint32_t itsPoints) {
            if (int32_t(itsPoints) <= int32_t(bestPoints))
                return;
            best = side;
            bestPoints = itsPoints;
        };
        const uint32_t ownSide = hasTeams ? Load32(player + kTeam) : ownPlayer;
        if (hasTeams)
        {
            points = Call(ctx, base, team_get_points_of_match_or_round, ownSide, countsRounds);
            for (uint32_t team = 0; team < kTeams; ++team)
                if (team != ownSide && True(Call(ctx, base, team_is_active, team)))
                    Compare(team, Call(ctx, base, team_get_points_of_match_or_round, team, countsRounds));
        }
        else
        {
            points = Call(ctx, base, player_get_total_score, ownSide, countsRounds);
            BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
            while (NextPlayer())
                if (const uint32_t other = Load32(handleAt); other != ownSide)
                    Compare(other, Call(ctx, base, player_get_total_score, other, countsRounds));
        }
        Store8(out + 124, best != kNone ? 1 : 0);
        Store8(out + 140, best == kNone || int32_t(points) > int32_t(bestPoints) ? 1 : 0);
        if (best != kNone)
        {
            Store32(out + 132, bestPoints);
            Store32(out + 128, ColorOf(best));
        }
        Store8(out + 111, 1);
        Store32(out + 120, points);
        Store32(out + 136, best);
        Store32(out + 116, ColorOf(hasTeams ? Load32(player + kTeam) : ownSide));
    }

    // The kind of game may change something in it (function 4), for example say that it is sudden death
    if (const uint32_t engine = Call(ctx, base, multiplayer_engine_get); engine != 0)
        CallMethod(ctx, base, engine, 16, ownPlayer, out);
    if (Load8(out + 68) != 0)
    {
        // The words "sudden death" and behind them the time, if there is a limit; 20 letters at most
        const uint32_t text = frame.Address(128), globals = TagData(Load32(Load32(kGameGlobalsTag) + 416));
        Store16(text, 0);
        Call(ctx, base, text_list_find, Load32(Load32(globals + 4) + 68), matches::kSuddenDeath, text);
        if (Load8(out + 69) != 0)
        {
            Call(ctx, base, wide_text_append, text, out + 70, 256u);
            Store16(text + 510, 0);
        }
        Call(ctx, base, ustrncpy, out + 70, text, 20u);
    }
    // No number of points to win: the bar is as long as the best one
    if (int32_t(Load32(out + 144)) <= 0)
    {
        int32_t longest = 1;
        if (Load8(out + 111) != 0)
            longest = std::max(longest, int32_t(Load32(out + 120)));
        if (Load8(out + 124) != 0)
            longest = std::max(longest, int32_t(Load32(out + 132)));
        Store32(out + 144, uint32_t(longest));
    }
    return isShown ? 1 : 0;
})

// Compares two players for the table of places: who is still there, who has lives left, whose team is better, and then the points, kills,
// deaths and assists.
//   In:  r3 a: the first player
//        r4 b: the second player
//   Out: r3 = below 0 if the first one stands in front, above 0 if the second one does, or 0
H3_REPLACE_INT(8220BD88, players_compare_for_places, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const bool isMatch = EngineOfMatch(ctx) != 0;
    // 52 bytes for each player {+0 the points of this round, +2 of the match, +4 kills, +6 deaths, .., +12 assists, +14 rounds won}
    const uint32_t statistics = isMatch ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    const auto NumberOf = [&](uint32_t player, uint32_t at) { return SignedShort(statistics + (player & 0xFFFF) * 52 + at); };
    const auto Compare = [&](uint32_t at) { return NumberOf(b, at) - NumberOf(a, at); };
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const uint32_t entryA = TlsElement(ctx, kPlayers, a, 880), entryB = TlsElement(ctx, kPlayers, b, 880);
    uint32_t result = 0;
    // Who hasn't left the game (bit 1 of the marks) comes first. In a game with teams this isn't asked
    if (!hasTeams)
    {
        result = (~Load32(entryB + 4) >> 1 & 1) - (~Load32(entryA + 4) >> 1 & 1);
        if (result != 0)
            return result;
    }
    // Then who takes part (bit 0)
    result = (Load32(entryB + 4) & 1) - (Load32(entryA + 4) & 1);
    if (result != 0)
        return result;
    // Then who still has lives: who can't come back in this round stands behind the others
    const bool isOutA = True(Call(ctx, base, player_has_no_lives, a)), isOutB = True(Call(ctx, base, player_has_no_lives, b));
    if (isOutA != isOutB)
        return isOutB ? kNone : 1;
    // Then the teams, which decide nearly always
    if (hasTeams)
    {
        result = Call(ctx, base, teams_compare_standing, Load32(entryA + 312), Load32(entryB + 312));
        if (result != 0)
            return result;
    }
    // While a round is played its points count first, and at the end of the match the rounds that were won
    const bool isRoundOnly = Load8(TlsSlot(ctx, kGame) + 63528) == 0;
    result = isRoundOnly ? Compare(0) : Compare(14);
    if (result == 0)
        result = isRoundOnly ? Compare(14) : Compare(2);
    if (result == 0)
        result = Compare(4);
    // Of the deaths fewer are better, so the two are taken the other way round
    if (result == 0)
        result = 0 - Compare(6);
    return result != 0 ? result : Compare(12);
})

// Counts how many players each team has, for a note about the match. The note itself isn't written in this version of the game: only its texts are
// put together.
//   In:  r3 reason: why the note is wanted
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8220CB18, report_note_teams, {
    const uint32_t reason = ctx.r3.u32;
    constexpr uint32_t kGameName = 0x8203CD44, kEngineName = 0x8203E04C, kBoxFormat = 0x8203E054, kMostTeams = 16, kHasLeft = 2;
    GuestFrame frame(ctx, base, 224);
    // Begin with everything 0
    const uint32_t playerAt = frame.Address(48), search = frame.Address(52), text = frame.Address(80), counts = frame.Address(112);
    Store32(counts, 0);
    Call(ctx, base, memory_fill, counts + 4, 0u, 60u);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        return player;
    };
    // Go through all players {.., +4 marks, .., +26 (2 bytes) the team}
    uint32_t playerCount = 0, teamCount = 0;
    for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
    {
        const uint32_t team = SignedShort(player + 26);
        if (team == kNone || (Load32(player + 4) & kHasLeft) != 0)
            continue;
        if (team < kMostTeams)
            Store32(counts + team * 4, Load32(counts + team * 4) + 1);
        if (int32_t(team + 1) > int32_t(teamCount))
            teamCount = team + 1;
        ++playerCount;
    }
    // Without teams or players there is nothing to tell
    if (teamCount == 0 || playerCount == 0)
        return 0;
    // Here the note would be written: the counts as "box 0" to "box 15". Nothing uses these texts
    Call(ctx, base, argument_list_initialize, frame.Address(48), 0u, reason, 2u, kGameName, kEngineName);
    uint32_t leftover = 0;
    for (uint32_t i = 0; i < kMostTeams; ++i)
    {
        Store8(text, 0);
        leftover = Call(ctx, base, sprintf_32, text, kBoxFormat, i);
    }
    return leftover;
})

// Looks up the name and the place of each player at the end of a game, for a note about the match. The note itself isn't written in this version of
// the game.
//   In:  nothing
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8220CC50, report_note_places, {
    constexpr uint32_t kGameName = 0x8203CD44, kMultiplayerName = 0x8203D53C, kEngineName = 0x8203E04C, kNoteName = 0x8203E05C;
    GuestFrame frame(ctx, base, 336);
    // All players, the best one first {16 players, .., +120 (2 bytes) how many}
    const uint32_t leaders = frame.Address(128), listed = Call(ctx, base, leaders_get, leaders, 1u), count = SignedShort(leaders + 120);
    if (int32_t(count) <= 0)
        return listed;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    uint32_t leftover = hasTeams;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t player = Load32(leaders + i * 4), index = uint32_t(uint16_t(player)), players = TlsSlot(ctx, kPlayers);
        // Is this player still in the game? The table: {.., +36 the size of an entry, .., +56 how many, .., +68 the entries}
        if (player == kNone || int32_t(index) >= int32_t(Load32(players + 56)))
            continue;
        // The number is right only while its upper half is the one that stands in the entry
        const uint32_t entry = Load32(players + 36) * index + Load32(players + 68), salt = SignedShort(entry);
        if (salt == 0 || salt != uint32_t(int32_t(player) >> 16))
            continue;
        // The name, in letters of one byte
        Call(ctx, base, text_narrow_32, frame.Address(96), entry + 280);
        Call(ctx, base, argument_list_initialize, frame.Address(64), 0u, kNoteName, 3u, kGameName, kEngineName, kMultiplayerName);
        // The place of the team, or without teams the own one
        if (!True(hasTeams))
        {
            leftover = Call(ctx, base, player_get_place, player);
            continue;
        }
        const uint32_t team = Load32(entry + 312);
        leftover = team != kNone ? Call(ctx, base, team_get_place, team) : kNone;
    }
    return leftover;
})
