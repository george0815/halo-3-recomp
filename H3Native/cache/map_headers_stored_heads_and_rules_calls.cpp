// More functions for files: the head of a map file, stored files of players, saved games, rules of a game, and numbers that are packed
// bit by bit.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82142210, resource_holder_get_data);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(8219BBC0, saved_state_header_is_usable);
H3_GAME_FUNCTION(821A10B0, cache_file_header_verify_signature);
H3_GAME_FUNCTION(821A7410, sound_channel_advance);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821AD6D0, file_delete);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821C27C0, game_variant_make_check_sum);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C2B68, game_rules_set_kind);
H3_GAME_FUNCTION(821C2D28, game_rules_get_size);
H3_GAME_FUNCTION(821C2DB0, game_rules_begin);
H3_GAME_FUNCTION(821D2180, forge_move_object_with_another);
H3_GAME_FUNCTION(821D2878, map_variant_placement_to_scenario);
H3_GAME_FUNCTION(821D53B8, scenario_get_multiplayer_settings);
H3_GAME_FUNCTION(821D5CF0, listeners_call_all);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E5500, campaign_get_index_of_level);
H3_GAME_FUNCTION(821E82E8, stored_file_read_head);
H3_GAME_FUNCTION(821E8370, stored_file_write_head_to);
H3_GAME_FUNCTION(821E84A8, list_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8578, rules_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8750, stored_kind_get_text);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821E9D80, controller_get_storage);
H3_GAME_FUNCTION(821E9E28, controller_make_storage_path);
H3_GAME_FUNCTION(821EA1C0, stored_file_work_note_end);
H3_GAME_FUNCTION(821EBA38, stored_file_let_go);
H3_GAME_FUNCTION(821F0998, loading_progress_note);
H3_GAME_FUNCTION(821F19F0, font_letter_find);
H3_GAME_FUNCTION(821F2C60, font_letter_is_valid);
H3_GAME_FUNCTION(821F3228, copy_writer_check);
H3_GAME_FUNCTION(821F5DE0, map_file_get_size_limit);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(822179D8, level_award_achievement);
H3_GAME_FUNCTION(82217BD0, profile_get_campaign_finished_difficulty);
H3_GAME_FUNCTION(82219FE8, stopwatch_get_running);
H3_GAME_FUNCTION(8221A188, data_turn_bytes);
H3_GAME_FUNCTION(822209D0, bits_read_text_16);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(82228138, stored_work_open_file);
H3_GAME_FUNCTION(82228908, stored_file_make_new_path);
H3_GAME_FUNCTION(82228E68, stored_rules_file_make);
H3_GAME_FUNCTION(82228F08, stored_files_list);
H3_GAME_FUNCTION(8222EFD8, cluster_make_decals);
H3_GAME_FUNCTION(8222F148, cluster_decals_delete);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(8223CC18, queue_for_each_complete);
H3_GAME_FUNCTION(82265878, game_names_copy);
H3_GAME_FUNCTION(82284598, content_file_flush);
H3_GAME_FUNCTION(82284630, content_file_open);
H3_GAME_FUNCTION(822846D0, content_file_create_or_open);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284858, content_file_get_kind);
H3_GAME_FUNCTION(82284BF0, content_file_set_description);
H3_GAME_FUNCTION(82284CC0, content_file_get_path);
H3_GAME_FUNCTION(82284D70, content_file_get_place);
H3_GAME_FUNCTION(822870A0, keyed_table_find);
H3_GAME_FUNCTION(822A6618, user_unlock_achievement);
H3_GAME_FUNCTION(82320760, object_do_request);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);
H3_GAME_FUNCTION(823C8850, bitstream_read_player_properties);
H3_GAME_FUNCTION(823C8DA8, bitstream_read_player_choices);
H3_GAME_FUNCTION(8246D740, lobby_get_difficulty);
H3_GAME_FUNCTION(8246D7F8, lobby_get_gold_skulls);
H3_GAME_FUNCTION(8246D8B0, lobby_get_silver_skulls);
H3_GAME_FUNCTION(8246DA20, lobby_get_start_place);
H3_GAME_FUNCTION(8247A948, hint_show_to_all);
H3_GAME_FUNCTION(8247CDE0, user_settings_set_last_level);
H3_GAME_FUNCTION(8247CED0, user_settings_set_level_finished);
H3_GAME_FUNCTION(8247CF80, user_settings_set_insertion_point);
H3_GAME_FUNCTION(8247D0E8, user_settings_set_level_flag);
H3_GAME_FUNCTION(8247E4F8, user_settings_note_change);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(82582228, GetDiskFreeSpaceExA);
H3_GAME_FUNCTION(82582740, XMemFree);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8259F7A0, SetFileInformationByHandle);
H3_GAME_FUNCTION(8259F968, WriteFileEx);
H3_GAME_FUNCTION(8259FA48, QueryPerformanceCounter);
H3_GAME_FUNCTION(826099D8, XNetRandom);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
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
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kHundredth = 0x820334A8;  // 0.01
    constexpr uint32_t kThreadFunctions = 0x8203A950;  // for each thread: its function, and what it gets, 24 bytes from one to the next
    constexpr uint32_t kStateHeadName = 0x8203D23C;  // "gamestate.hdr"
    constexpr uint32_t kStateName = 0x8203D24C;  // "mmiof.bmf"
    constexpr uint32_t kPackageLayout = 0x8274607C;  // how the numbers in the head of a font lie in the file
    constexpr uint32_t kPackageLayoutCodes = 0x82746084;  // one part of that
    constexpr uint32_t kLetterEntryLayout = 0x82746090;  // the same for an entry in the list of letters
    constexpr uint32_t kLetterEntryCodes = 0x82746098;  // one part of that
    constexpr uint32_t kLetterLayout = 0x827460A4;  // the same for a letter
    constexpr uint32_t kLetterCodes = 0x827460AC;  // one part of that
    constexpr uint32_t kSettings = 0x8274B3EC;  // 16 bytes each: +0 whether all threads count together
    constexpr uint32_t kTagMemoryBegin = 0x8274B868;  // where the level's tags lie in memory
    constexpr uint32_t kTagMemoryEnd = 0x8274B86C;  // the end of that memory
    constexpr uint32_t kLocationUpdateCount = 0x828C4034;  // how many places of effects have changed
    constexpr uint32_t kHintWasShown = 0x82948FC9;  // 1 when the hint about the flashlight was shown
    constexpr uint32_t kGameMode = 0x82949AD4;  // which part of the program runs
    constexpr uint32_t kWaitLists = 0x8294A398;  // 48 bytes each {.., +8 what to wait for, +12 how many hold it, for each kind of thread}
    constexpr uint32_t kStoredFilesOwner = 0x82F03268;  // the same, from +656 on: what the list belongs to

    constexpr uint32_t kUserSize = 2512, kCatalogueSize = 672;  // what is known about a user; the list of their stored files

    // How many letters a text has, up to a limit
    uint32_t TextLength(uint32_t text, uint32_t most)
    {
        uint32_t length = 0;
        while (length < most && Load8(text + length) != 0)
            ++length;
        return length;
    }

    // Makes a file and writes it in one go. True if it worked
    bool WriteNewFile(PPCContext& ctx, uint8_t* base, uint32_t path, uint32_t errorAt, uint32_t size, uint32_t from)
    {
        constexpr uint32_t kForWriting = 2;
        if (!True(Call(ctx, base, file_create, path)) || !True(Call(ctx, base, file_open, path, kForWriting, errorAt)))
            return false;
        const uint32_t isWritten = Call(ctx, base, file_write, path, size, from);
        Call(ctx, base, file_close, path);
        return True(isWritten);
    }
}

// Gives memory back that the system's own parts have asked for, unless it comes from the memory that the game has set apart: that is
// never given back piece by piece.
//   In:  r3 the memory
//        r4 attributes: bits: what kind of memory it is; bits 16 to 23: who has asked for it
//        r6 fourth: only handed on
//        r7 fifth: only handed on
//        r8 sixth: only handed on
//   Out: r3 = what the system's function leaves, or the memory
// (name unconfirmed)
H3_REPLACE_INT(82198970, memory_free_for_system, {
    const uint32_t memory = ctx.r3.u32, attributes = ctx.r4.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    Store32(home + 28, attributes);
    const uint32_t owner = Load8(home + 29);
    // 130: the graphics
    if (owner != 130)
    {
        const uint32_t isSetApart = Load8(kSetApartIsOn);
        if (isSetApart == 0)
            return Call(ctx, base, XMemFree, memory, attributes, 0u, fourth, fifth, sixth, owner, isSetApart);
        if (Load32(kSetApartKind) == owner)
            return memory;
        return Call(ctx, base, XMemFree, memory, attributes, 0u, fourth, fifth, sixth, owner, isSetApart);
    }
    // Memory of one piece for the graphics, but not for writing in groups: it stays
    if ((attributes & 0x80000000) == 0x80000000 && (attributes & 0x30000000) == 0x20000000)
        return memory;
    return Call(ctx, base, XMemFree, memory, attributes, 0u, fourth, fifth, sixth, owner);
})

// Does a saved game belong to what is chosen in the lobby now: the level, the difficulty, the place to begin, and the skulls?
//   In:  r3 header: the header of the saved game {.., +332 campaign, +336 level, .., +620 difficulty, +622 where to begin, .., +628 and
//          +632 the skulls}
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8219C240, saved_game_matches_lobby, {
    const uint32_t header = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t campaignAt = frame.Address(0), levelAt = frame.Address(4);
    // Nothing is chosen yet
    if (!True(Call(ctx, base, network_session_get_map_ids, campaignAt, levelAt)))
        return 0;
    const uint32_t difficulty = Call(ctx, base, lobby_get_difficulty), startPlace = Call(ctx, base, lobby_get_start_place);
    const uint32_t goldSkulls = Call(ctx, base, lobby_get_gold_skulls), silverSkulls = Call(ctx, base, lobby_get_silver_skulls);
    return Load32(campaignAt) == Load32(header + 332) && Load32(levelAt) == Load32(header + 336)
        && difficulty == SignedShort(header + 620) && Signed16(startPlace) == SignedShort(header + 622)
        && goldSkulls == Load32(header + 628) && silverSkulls == Load32(header + 632) ? 1 : 0;
})

// Makes the state that all threads share ready for reading. A thread without a copy of its own takes the lock and reads the state
// itself.
//   In:  r3 isLocked: gets 1 (byte) if the lock must be given back afterwards
//   Out: r3 = the same address
H3_REPLACE_INT(8219F3B0, shared_state_begin_reading, {
    const uint32_t isLocked = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store8(isLocked, 0);
    if (TlsSlot(ctx, tls::kPreferences) == 0)
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, 57u);
        Store8(isLocked, 1);
        Store32(tls::kPreferences + Load32(ctx.r13.u32), kSharedGameState);
    }
    return isLocked;
})

// Checks the head of a map file: the version, the words at the beginning and the end, the sizes, the name, and the signature. If something
// is wrong it writes a text that says what; in this version of the game nobody reads it.
//   In:  r3 header: the head, 0x3000 bytes {"head", version, size of the file, .., +24 size of the tags, .., +316 kind of level, ..,
//          +396 its name, .., +744 where the tags belong, +748 version of the tools, .., +12284 "foot"}
//   Out: r3 = 1 if all is right
H3_REPLACE_INT(821A0E60, cache_file_header_verify, {
    const uint32_t header = ctx.r3.u32;
    GuestFrame frame(ctx, base, 304);
    enum Text : uint32_t
    {
        kOldVersion = 0x8203AF50,   // "is an old version (%d, should be %d)"
        kBadFirst = 0x8203AF78,     // "does not have a valid header signature (is %08x, should be %08x)"
        kBadLast = 0x8203AFC0,      // "does not have a valid footer signature (is %08x, should be %08x)"
        kOtherTools = 0x8203B004,   // "mismatch in xdk versions (cache file is %d, code is %d)"
        kBadTagSize = 0x8203B03C,   // "tag memory size invalid (%d, should be within [0, %d]"
        kBadTagPlace = 0x8203B078,  // "tag memory address invalid (cache file is %p-%p, code is %p-%p)"
        kBadSize = 0x8203B0B8,      // "had a size out of range for any cache file (%d, should be within [0, %d])"
        kBadKind = 0x8203B104,      // "had an invalid scenario type (%d, should be within [0, %d))"
        kTooLarge = 0x8203B140,     // "was too large for its scenario type (%d, should be within [0, %d])"
        kBadName = 0x8203B184,      // "had a corrupt name"
        kNotSigned = 0x8203B198,    // "failed actual validation"
    };
    constexpr uint32_t kVersion = 11, kHead = 0x68656164, kFoot = 0x666F6F74, kTools = 6132, kKinds = 5, kNameSize = 32;
    const uint32_t report = frame.Address(16);
    Store8(report, 0);
    Call(ctx, base, system_get_date, frame.Address(0));
    const auto Bad = [&](uint32_t text, auto... numbers) {
        Call(ctx, base, text_print_256, report, text, numbers...);
        return 0u;
    };
    if (const uint32_t version = Load32(header + 4); version != kVersion)
        return Bad(kOldVersion, version, kVersion);
    if (const uint32_t first = Load32(header); first != kHead)
        return Bad(kBadFirst, first, kHead);
    if (const uint32_t last = Load32(header + 12284); last != kFoot)
        return Bad(kBadLast, last, kFoot);
    if (const uint32_t tools = Load32(header + 748); tools != kTools)
        return Bad(kOtherTools, tools, kTools);
    // Do the tags fit into their memory? They lie at its end
    const uint32_t tagSize = Load32(header + 24), tagsAt = Load32(header + 744), begin = Load32(kTagMemoryBegin), end = Load32(kTagMemoryEnd);
    if (tagSize > end - begin)
        return Bad(kBadTagSize, tagSize, end - begin, begin, end);
    if (tagSize != 0 && tagsAt + tagSize != end)
        return Bad(kBadTagPlace, tagsAt, tagsAt + tagSize, begin, end);
    // Is the file larger than one of its kind may be?
    const uint32_t fileSize = Load32(header + 8), kind = SignedShort(header + 316);
    if (int32_t(fileSize) < 0)
        return Bad(kBadSize, fileSize, 0x7FFFFFFFu, begin, end);
    if (kind >= kKinds)
        return Bad(kBadKind, kind, kKinds, begin, end);
    const uint32_t largest = Call(ctx, base, map_file_get_size_limit, kind);
    if (int32_t(fileSize) > int32_t(largest))
        return Bad(kTooLarge, fileSize, largest, begin, end);
    // The name must have an end within 32 letters
    if (TextLength(header + 396, kNone) >= kNameSize)
        return Bad(kBadName, fileSize, largest, begin, end);
    if (!True(Call(ctx, base, cache_file_header_verify_signature, header)))
        return Bad(kNotSigned);
    return 1;
})

// Moves all channels on, on which sounds are played.
//   Out: r3 = how many there are
// (name unconfirmed)
H3_REPLACE_INT(821A5B28, sound_channels_advance_all, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kChannelCount = 656;
    uint32_t channel = 0;
    for (; int32_t(channel) < Short(Load32(kSoundSystem) + kChannelCount); channel = Signed16(channel + 1))
        Call(ctx, base, sound_channel_advance, channel);
    return channel;
})

// The beginning of each of the program's threads: notes which one it is, and calls the function that does its work.
//   In:  r3 thread: which one
//        r4 to r7: only handed on
//   Out: r3 = what that function gives
// (name unconfirmed)
H3_REPLACE_INT(821B61B0, thread_run, {
    const uint32_t fifth = ctx.r7.u32, fourth = ctx.r6.u32, third = ctx.r5.u32, second = ctx.r4.u32, thread = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, thread);
    // From now on each function can ask on which thread it runs
    Store32(tls::kThreadIndex + Load32(ctx.r13.u32), thread);
    // {its function, +4 what that gets, ..}
    const uint32_t entry = kThreadFunctions + thread * 24;
    return CallIndirect(ctx, base, Load32(entry), Load32(entry + 4), second, third, fourth, fifth, 1u, 116u);
})

// The players have finished a level of the campaign: notes that in their profiles, opens the next level for them, and gives them the
// prizes ("achievements") for it.
//   In:  r3 leftover: comes back if no campaign is played
//   Out: r3 = a leftover
H3_REPLACE_INT(821B8D38, game_award_level_complete_achievements, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    // In the state of the game: {(byte) .., +1 (byte) .., +16 what is played, .., +44 the campaign, +48 the level, .., +332 the difficulty,
    // +334 where they began, .., +63520 (byte) it is there}
    constexpr uint32_t kPlays = 16, kCampaignPlayed = 1, kItsCampaign = 44, kItsLevel = 48, kDifficulty = 332, kStartPlace = 334, kIsThere = 63520;
    constexpr uint32_t kLevelCount = 32, kPlaysAsGuest = 4, kTimes = 128;
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + kIsThere) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return leftover;
    // Not in a film, and only in the campaign
    if (const uint32_t isFilm = Call(ctx, base, game_is_playback); True(isFilm) || Load32(TlsSlot(ctx, kGame) + kPlays) != kCampaignPlayed)
        return isFilm;
    if (Load32(TlsSlot(ctx, kGame) + kItsLevel) == kNone)
        return 0;
    const uint32_t number = Signed16(Call(ctx, base, campaign_get_index_of_level, Load32(TlsSlot(ctx, kGame) + kItsCampaign),
        Load32(TlsSlot(ctx, kGame) + kItsLevel)));
    const uint32_t isTogether = True(Call(ctx, base, game_has_several_coop_players)) ? 1u : 0u;
    const uint32_t difficulty = SignedShort(TlsSlot(ctx, kGame) + kDifficulty);
    Call(ctx, base, time_get_seconds, 0u);
    const uint64_t now = ctx.r3.u64;
    const uint32_t startPlace = SignedShort(TlsSlot(ctx, kGame) + kStartPlace);
    // Each of the four users of this console
    for (uint32_t controller = 0; controller != kNone; controller = NextUser(controller))
    {
        const uint32_t user = kConsoleUsers + controller * kUserSize, settings = kUserSettingsKept + controller * kUserSize;
        if (!True(Call(ctx, base, user_is_present, user)))
            continue;
        // Only those who have begun at the beginning have finished the whole level
        if (startPlace == 0)
        {
            if (int32_t(difficulty) > 0)
                Call(ctx, base, level_award_achievement, controller, Load32(TlsSlot(ctx, kGame) + kItsLevel));
            Call(ctx, base, user_settings_set_level_finished, settings, isTogether, number, difficulty, 1u, 1u);
            if (True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & kPlaysAsGuest) != 0)
            {
                // One prize for each difficulty with which the whole campaign was finished; there is none for the easy one
                const uint32_t prizes = frame.Address(0);
                Store32(prizes, kNone);
                for (uint32_t i = 1; i < 4; ++i)
                    Store32(prizes + i * 4, 8 + i);
                const uint32_t finished = Call(ctx, base, profile_get_campaign_finished_difficulty, controller);
                for (uint32_t i = 0; i < 4; ++i)
                    if (const uint32_t prize = Load32(prizes + i * 4); prize != kNone && int32_t(finished) >= int32_t(i))
                        Call(ctx, base, user_unlock_achievement, controller, prize, 0u);
            }
        }
        // When was it, alone or with others?
        Call(ctx, base, user_settings_note_change, settings, 0u);
        Store64(settings + kTimes + isTogether * 8, now);
        Call(ctx, base, user_settings_set_last_level, settings, number, 1u);
        // This level and the next one may be chosen in the menu from now on
        if (number < kLevelCount)
        {
            Call(ctx, base, user_settings_set_level_flag, settings, number, 1u, 1u);
            if (number + 1 < kLevelCount)
            {
                Call(ctx, base, user_settings_set_level_flag, settings, number + 1, 1u, 1u);
                Call(ctx, base, user_settings_set_insertion_point, settings, number + 1, 0u, 1u, 1u);
            }
        }
    }
    // Once: how to turn the flashlight on
    if (Load8(kHintWasShown) != 0)
        return 0;
    Store8(kHintWasShown, 1);
    return True(Call(ctx, base, game_in_progress)) ? Call(ctx, base, hint_show_to_all, 1u) : 0;
})

// Waits until something may be used that several threads share, and counts who uses it.
//   In:  r3 list: which one, 48 bytes each {.., +8 what to wait for, +12 how many times each thread has it now}
//   Out: r3 = what the waiting has given: 0 it is free
// (name unconfirmed)
H3_REPLACE_INT(821C1DD8, wait_list_enter, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsFree = 0, kOwnerIsGone = 128, kCounts = 12;
    const uint32_t shared = kWaitLists + list * 48, object = Load32(kCounterObjects + list * 48);
    const uint32_t reason = object != 0 ? Call(ctx, base, wait_for_object, object, kNone, 0u) : kIsFree;
    // If the thread that had it is gone, that is good enough
    if (reason != kIsFree && reason != kOwnerIsGone)
        return reason;
    // Some are counted for each thread, others for all together
    const uint32_t counter = shared + kCounts + (Load8(kSettings + list * 16) != 0 ? 0 : TlsSlot(ctx, tls::kThreadIndex)) * 4;
    Store32(counter, Load32(counter) + 1);
    return reason;
})

// Copies the rules of a game. The copy gets the functions for its kind, and what the kind doesn't use is filled with zeros.
//   In:  r3 to: where to put them, 612 bytes
//        r4 from: the rules
//   Out: r3 = a leftover
H3_REPLACE_INT(821C2950, game_rules_copy_as_kind, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kRules = 608;  // behind the first word
    Call(ctx, base, game_rules_set_kind, to, Load32(from));
    const uint32_t size = Call(ctx, base, game_rules_get_size, to), copied = Call(ctx, base, memory_copy, to + 8, from + 8, size - 4);
    if (size >= kRules)
        return copied;
    // This kind of game has fewer rules than others: nothing old may stay behind them
    Call(ctx, base, memory_fill, to + 4 + size, 0u, kRules - size);
    return to + 4 + size;
})

// Are two sets of rules the same: the kind of game, and every byte of the rest?
//   In:  r3 first: the one {which kind, +4 the address of its functions, +8 the rules}
//        r4 second: the other
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821C2AC0, game_rules_are_same, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(first) != Load32(second))
        return 0;
    // The functions are the same for each kind, so they aren't compared
    return CompareBytes(first + 8, second + 8, Call(ctx, base, game_rules_get_size, first) - 4) == 0 ? 1 : 0;
})

// A thing that was moved in a changed map may belong to another one, such as a switch to its door. Then it gets the same movement.
//   In:  r3 variant: the changed map {.., +304 for each thing 84 bytes: bits, +308 the object}
//        r4 placement: the number of the thing
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(821D23F0, map_variant_move_with_parent, {
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kThings = 304, kThingSize = 84, kWasMoved = 8, kWasDeleted = 0x100, kOriginalMap = 120, kBelongsTo = 22, kMostNames = 2048;
    const uint32_t thing = variant + kThings + placement * kThingSize, bits = Load16(thing), object = Load32(thing + 4);
    if ((bits & kWasMoved) == 0 || (bits & kWasDeleted) != 0 || object == kNone)
        return variant;
    // Which thing of the level was it at first, and to which other one does it belong?
    const uint32_t index = frame.Address(0), type = frame.Address(4);
    const uint32_t isFromLevel = Call(ctx, base, map_variant_placement_to_scenario, TlsSlot(ctx, tls::kGameEngineGlobals) + kOriginalMap, placement,
        type, index);
    if (!True(isFromLevel))
        return isFromLevel;
    const uint32_t settings = Call(ctx, base, scenario_get_multiplayer_settings, Load32(type), Load32(index));
    if (settings == 0)
        return settings;
    // The other one is known by its name in the level
    const int32_t name = Short(settings + kBelongsTo);
    if (name < 0 || name >= int32_t(kMostNames))
        return settings;
    const uint32_t parent = Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4);
    return parent != kNone ? Call(ctx, base, forge_move_object_with_another, object, parent) : settings;
})

// Makes the memory ready that one of the threads works with, and tells everybody who has asked for that.
//   In:  r3 which: which memory
//   Out: r3 = 1 if it is there
H3_REPLACE_INT(821D6CE0, thread_heap_prepare, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSize = 3208;
    const uint32_t data = Call(ctx, base, resource_holder_get_data, Load32(kHeldStateData + which * kSize));
    if (data != 0)
        Call(ctx, base, listeners_call_all, kHeldStates + which * kSize, data);
    // Each thread has its own list of these places
    Store32(Load32(ctx.r13.u32) + tls::kHeapBases + which * 4, data);
    return data != 0 ? 1 : 0;
})

// Finds a level by its number, and copies what is known about it. The table is locked meanwhile, since new levels can come at any time.
//   In:  r3 levels: the table
//        r4 mapId: the level's number
//        r5 out: gets the facts, 864 bytes
//   Out: r3 = 1 if there is such a level
H3_REPLACE_INT(821E7238, level_table_find, {
    const uint32_t levels = ctx.r3.u32, mapId = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    if (Load8(kLevelsAreReady) != 0 && mapId != kNone)
    {
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, 22u);
        Store32(frame.Address(4), levels);
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        // Go through all entries of the table that are in use
        const uint32_t first = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), first);
        if (first != 0)
        {
            uint32_t answer = 0;
            uint32_t level = first;
            while (true)
            {
                // Not this one
                if (Load32(level + 4) != mapId)
                {
                    const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
                    Store32(frame.Address(0), next);
                    if (next == 0)
                        break;
                    level = next;
                    continue;
                }
                Call(ctx, base, memory_copy, out, level, 864u);
                // Now the other threads may use it again
                Call(ctx, base, lock_release, 22u);
                return 1;
            }
            Call(ctx, base, lock_release, 22u);
            return answer;
        }
        Call(ctx, base, lock_release, 22u);
    }
    return 0;
})

// Writes a saved game into the profiles of all players on this console who take part in it: one file for its header, and one for the
// whole state.
//   In:  r3 header: the header {.., +0xE6C0 the 16 players, 296 bytes each}
//        r5 state: the state of the game, 0x7E0000 bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(821E7820, saved_game_write_for_all, {
    const uint32_t header = ctx.r3.u32, state = ctx.r5.u32;
    GuestFrame frame(ctx, base, 688);
    constexpr uint32_t kPlayersAt = 0xE6C0, kPlayerSize = 296, kPlayerCount = 16, kAccount = 14, kHeadSize = 0xF998, kStateSize = 0x7E0000;
    constexpr uint32_t kTimes = 128;
    const uint32_t isGood = Call(ctx, base, saved_state_header_is_usable, header);
    if (!True(isGood))
        return isGood;
    // How many of the users have an account?
    int32_t userCount = 0;
    for (uint32_t user = 0; user != kNone; user = NextUser(user))
        if (True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * kUserSize)))
            ++userCount;
    const uint32_t errorAt = frame.Address(0), account = frame.Address(8), headFile = frame.Address(16), stateFile = frame.Address(288);
    for (uint32_t controller = 0; controller != kNone; controller = NextUser(controller))
    {
        const uint32_t user = kConsoleUsers + controller * kUserSize, settings = kUserSettingsKept + controller * kUserSize;
        if (!True(Call(ctx, base, user_is_signed_in, user)))
            continue;
        // Are they one of the players of this saved game?
        const uint32_t own = Call(ctx, base, controller_get_account_number, user, account);
        bool takesPart = false;
        for (uint32_t i = 0; i < kPlayerCount && !takesPart; ++i)
            if (const uint32_t player = header + kPlayersAt + i * kPlayerSize; Load8(player) != 0)
                takesPart = CompareBytes(player + kAccount, own, 8) == 0;
        if (!takesPart)
            continue;
        // The place where they store their things
        const uint32_t files = kStoredFiles + controller * kCatalogueSize, device = kUserName + controller * kUserSize;
        const uint32_t storage = Call(ctx, base, controller_get_storage, controller, 1u);
        if (storage != kNone && True(Call(ctx, base, content_file_open, files, storage, 1u)))
        {
            bool worked = false;
            if (True(Call(ctx, base, controller_make_storage_path, controller, device, kStateHeadName, headFile))
                && True(Call(ctx, base, controller_make_storage_path, controller, device, kStateName, stateFile)))
            {
                // The old files go first
                Call(ctx, base, file_delete, headFile);
                Call(ctx, base, file_delete, stateFile);
                Call(ctx, base, content_file_flush, files, storage);
                worked = WriteNewFile(ctx, base, headFile, errorAt, kHeadSize, header)
                    && WriteNewFile(ctx, base, stateFile, errorAt, kStateSize, state);
            }
            // It didn't work: no half files
            if (!worked)
                Call(ctx, base, stored_file_let_go, controller, storage);
        }
        // Note in their profile when it was, alone or with others
        Call(ctx, base, time_get_seconds, 0u);
        const uint64_t now = ctx.r3.u64;
        Call(ctx, base, user_settings_note_change, settings, 0u);
        Store64(settings + kTimes + (userCount > 1 ? 8 : 0), now);
    }
    return 0;
})

// Opens a stored file of a user for writing, or makes it, and gives the path of the file that belongs into it.
//   In:  r3 user: 0 to 3
//        r4 listKind: what kind of file
//        r5 the name
//        r6 fileName: the name of the file inside
//        r7 file: gets the description of the file
//        r8 handleAt: gets the handle, or 0
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(821E7FC0, content_file_begin_writing, {
    const uint32_t user = ctx.r3.u32, listKind = ctx.r4.u32, name = ctx.r5.u32, fileName = ctx.r6.u32, file = ctx.r7.u32, handleAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 608);
    constexpr uint32_t kFilm = 2, kRoomForFilm = 0xA00000, kFileThread = 3, kPathSize = 256;
    const uint32_t path = frame.Address(0), text = frame.Address(256), files = kStoredFiles + user * kCatalogueSize;
    Call(ctx, base, stored_kind_get_text, Call(ctx, base, list_kind_to_stored_kind, listKind), text);
    // On the thread for files only if nothing else is done with this list
    const uint32_t isOnFileThread = Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kFileThread;
    uint32_t worked = 0, handle = kNone;
    if (!isOnFileThread || Load32(kStoredFilesOwner + user * kCatalogueSize) == kNone)
    {
        // Films may be large, so there must be room for them
        const bool isFilm = listKind == kFilm;
        handle = Call(ctx, base, content_file_create_or_open, files, name, text, listKind, isFilm ? 1u : 0u, isFilm ? kRoomForFilm : 0u);
        if (handle != kNone && True(Call(ctx, base, content_file_get_path, files, handle, path)))
        {
            // The file's name comes behind the path
            const uint32_t length = TextLength(path, kPathSize);
            Call(ctx, base, csstrncpy, path + length, fileName, kPathSize - length);
            Store8(path + kPathSize - 1, 0);
            Call(ctx, base, file_reference_make, file, path, 0u);
            worked = 1;
        }
    }
    if (handleAt != 0)
        Store32(handleAt, handle);
    return worked;
})

// Gives the number of the picture or text that stands for a stored file: for one of the four places in a line of the list, such as the
// kind of game or the level.
//   In:  r3 head: the head of the file {.., +184 its kind, .., +220 campaign, +224 level, +228 kind of game, +232 difficulty}
//        r4 textName: for which place; text names
//        r5 numberAt: gets the number, or kNone
//   Out: r3 = 1 if that place is known
// (name unconfirmed)
H3_REPLACE_INT(821E9350, stored_file_get_number_for_text, {
    const uint32_t head = ctx.r3.u32, textName = ctx.r4.u32, numberAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(numberAt, kNone);
    if (int32_t(textName) <= 65577)
    {
        if (textName != menu::kMapId)
        {
            if (textName != 626)
            {
                if (textName != menu::kGameEngineIndex)
                    return 0;
                // The kind of game: for rules, and for films and pictures that aren't from the campaign
                const uint32_t kind = Load32(head + 184);
                if (int32_t(kind) < 1 || int32_t(kind) > 9)
                {
                    if (kind != 11 && kind != 12)
                        return 1;
                    if (Load32(head + 220) != kNone)
                        return 1;
                }
                Store32(numberAt, Load32(head + 228));
                return 1;
            }
            // The difficulty: only for films and pictures from the campaign
            const uint32_t kind2 = Load32(head + 184);
            if ((kind2 == 11 || kind2 == 12) && Load32(head + 220) != kNone)
                Store32(numberAt, Load32(head + 232));
            return 1;
        }
        // The level: for changed maps, films and pictures
        const uint32_t kind3 = Load32(head + 184);
        if (kind3 == 10 || kind3 == 11 || kind3 == 12)
            Store32(numberAt, Load32(head + 224));
        return 1;
    }
    if (textName == menu::kType)
    {
        const uint32_t group = Call(ctx, base, stored_kind_get_group, Load32(head + 184));
        if (group != kNone)
        {
            Store32(numberAt, group);
            return 1;
        }
    }
    return 0;
})

// Reads the head of a stored file from a stream of bits: its name, what it is, who made it, and when.
//   In:  r3 head: gets it {+0 number (64 bits), +8 name (16 letters), +40 description, +168 author, +184 kind, +188 (byte) the author is
//          online, +192 the author's number, +200 size, +208 when, +216 how long, +220 campaign, +224 level, +228 kind of game, +232
//          difficulty, +236 which list of games, +240 which game}
//        r4 stream: the stream {.., +20 (byte) something was wrong}
//   Out: r3 = a leftover
H3_REPLACE_INT(821E97E0, bitstream_read_stored_head, {
    constexpr uint32_t kIsBroken = 20;  // of a stream
    const uint32_t head = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Read it from the message, each number with as many bits as it was written with
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto Bits64 = [&]
    {
        Call(ctx, base, bitstream_read_bits_64, stream, 64u);
        return ctx.r3.u64;
    };
    // A text with 8 bits for each letter, up to the 0 at its end. Without an end something is wrong: it is cut off
    const auto Text = [&](uint32_t to, uint32_t room)
    {
        for (uint32_t i = 0; i < room; ++i)
        {
            const uint32_t letter = Bits(8);
            Store8(to + i, letter);
            if (uint8_t(letter) == 0)
                return;
        }
        Store8(to + room - 1, 0);
        Store8(stream + kIsBroken, 1);
    };
    Store64(head, Bits64());
    Call(ctx, base, bits_read_text_16, stream, 0u, head + 8, 16u);
    Text(head + 40, 128);
    Text(head + 168, 16);
    // Numbers that can be "none" are stored one higher, so that 0 means none
    Store32(head + 184, Bits(5) - 1);
    Store8(head + 188, Call(ctx, base, bitstream_read_bool, stream));
    Store64(head + 192, Bits64());
    Store64(head + 200, Bits64());
    Store64(head + 208, Bits64());
    // Where the game was played
    Store32(head + 216, Bits(32));
    Store32(head + 220, Bits(32));
    Store32(head + 224, Bits(32));
    Store32(head + 228, Bits(4));
    Store32(head + 232, Bits(3) - 1);
    Store16(head + 236, Bits(16));
    const uint64_t game = Bits64();
    Store64(head + 240, game);
    return uint32_t(game);
})

// Gives a stored file a new name and a new description, in the list and in the head of the file. That takes a while, so another thread
// does it.
//   In:  r3 work: {which user, +4 the file, +8 the new name or 0, +12 the new description or 0, +16 and +20 where the answer goes}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821EA490, stored_file_rename_now, {
    const uint32_t work = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 592);
    // In the head of a stored file: {its own number (8 bytes), +8 the name, 16 letters, +40 the description, 128 bytes, .., +208 when it was made}
    constexpr uint32_t kName = 8, kLetters = 16, kDescription = 40, kDescriptionSize = 128, kTime = 208, kHeadSize = 248, kLastKind = 13;
    const uint32_t newNumber = frame.Address(0), head = frame.Address(16), place = frame.Address(272);
    const uint32_t files = kStoredFiles + Load32(work) * kCatalogueSize;
    const auto Rename = [&]() -> uint32_t {
        if (!True(Call(ctx, base, allocation_is_live, files)))
            return 0;
        const uint32_t kind = Call(ctx, base, content_file_get_kind, files, Load32(work + 4));
        if (Call(ctx, base, list_kind_to_stored_kind, kind) > kLastKind
            || !True(Call(ctx, base, content_file_get_place, files, Load32(work + 4), place))
            || !True(Call(ctx, base, content_file_open, files, Load32(work + 4), 1u)))
            return 0;
        // The head as it is now
        uint32_t worked = 0;
        Call(ctx, base, memory_fill, head, 0u, kHeadSize);
        if (True(Call(ctx, base, stored_file_read_head, place, head)))
        {
            // The new name, 15 letters at most
            if (const uint32_t name = Load32(work + 8); name != 0)
            {
                SetToZero(head + kName, kLetters * 2);
                for (uint32_t i = 0; i < kLetters && Load16(name + i * 2) != 0; ++i)
                    Store16(head + kName + i * 2, Load16(name + i * 2));
                Store16(head + kName + (kLetters - 1) * 2, 0);
            }
            // The new description
            if (const uint32_t description = Load32(work + 12); description != 0)
            {
                Call(ctx, base, memory_fill, head + kDescription, 0u, kDescriptionSize);
                Call(ctx, base, string16_to_utf8, description, head + kDescription, kDescriptionSize);
            }
            // A new number, and the present time
            Call(ctx, base, XNetRandom, newNumber, 8u);
            Store64(head, Load64(newNumber));
            Call(ctx, base, time_get_seconds, 0u);
            Store64(head + kTime, ctx.r3.u64);
            // First in the list, then in the file itself
            if (True(Call(ctx, base, content_file_set_description, files, Load32(work + 4), head)))
                worked = Call(ctx, base, stored_file_write_head_to, place, head, kind);
        }
        Call(ctx, base, content_file_let_go, files, Load32(work + 4), 1u);
        return worked;
    };
    const uint32_t worked = Rename();
    return Call(ctx, base, stored_file_work_note_end, worked, 0u, Load32(work + 16), Load32(work + 20));
})

// Sets aside room on the disc for a file, so that it lies there in one piece. If there isn't enough, files that are kept only for a
// while are thrown away.
//   In:  r3 folder: where the file is
//        r4 the file, 0 or kNone: none
//        r5 size: how large it will be
//        r6 usedAt: gets how much less room the disc has afterwards (8 bytes)
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821ED188, file_reserve_space, {
    const uint32_t folder = ctx.r3.u32, file = ctx.r4.u32, size = ctx.r5.u32, usedAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kRoomOnDisc = 5;  // of what the system knows about a file: how much room it has
    const uint32_t sizeAt = frame.Address(0), freeBefore = frame.Address(8), freeAfter = frame.Address(16);
    Call(ctx, base, GetDiskFreeSpaceExA, folder, freeBefore, 0u, 0u);
    bool worked = false;
    if (file != 0 && file != kNone)
    {
        Store64(sizeAt, uint64_t(size));
        worked = Call(ctx, base, SetFileInformationByHandle, file, kRoomOnDisc, sizeAt, 8u) != 0;
        // It doesn't fit: throw away what isn't needed any more, and try again
        if (!worked)
        {
            if (Load8(kHasStorage) != 0)
                Call(ctx, base, XFlushUtilityDrive);
            worked = Call(ctx, base, SetFileInformationByHandle, file, kRoomOnDisc, sizeAt, 8u) != 0;
        }
    }
    if (!worked)
        Store32(kLastFileError, Call(ctx, base, get_last_error_thunk));
    Call(ctx, base, GetDiskFreeSpaceExA, folder, freeAfter, 0u, 0u);
    Store64(usedAt, Load64(freeBefore) - Load64(freeAfter));
    return worked ? 1 : 0;
})

// Called again and again while a level is copied: notes how far the present stage is.
//   In:  r5 percent: how many hundredths of it are done
//   Out: r3 = what the main loop's pause leaves
// (name unconfirmed)
H3_REPLACE_INT(821F0630, loading_progress_step, {
    const uint32_t percent = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kStages = 3;
    if (const uint32_t stage = Load32(kLoadingStage); Load8(kLoadingIsShown) != 0 && stage < kStages)
    {
        // From hundredths that are done to bytes that are left
        const double left = -Single(ToReal(percent) * Real(kHundredth) - Real(kOne));
        Call(ctx, base, loading_progress_note, uint32_t(ppc::Fctidz(Single(left * Real(kLoadingSizes + stage * 4)))));
    }
    return Call(ctx, base, main_idle);
})

// Is a letter there for drawing? If it is still on its way from the disc, it is noted in the list of those that are needed.
//   In:  r3 who: who asks
//        r4 font: which font
//        r5 the letter
//   Out: r3 = 1, or 0 while it is on its way
// (name unconfirmed)
H3_REPLACE_INT(821F14E0, font_letter_is_ready, {
    const uint32_t who = ctx.r3.u32, font = ctx.r4.u32, letter = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t answer = Call(ctx, base, font_letter_find, who, font, letter, 2u, 0u, 0u, 0u);
    // Is it in the list already?
    if (answer == 1)
    {
        Store32(frame.Address(12), kNone);
        Store32(frame.Address(8), kNone);
        Store32(frame.Address(4), Load32(TlsSlot(ctx, tls::kFontCache) + 4));
        // Go through all entries of the table that are in use
        const uint32_t first = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), first);
        uint32_t isNoted = 0;
        if (first != 0)
        {
            uint32_t entry = first;
            do
            {
                const uint32_t fontPart = font << 16;
                if (Load32(entry + 4) == (uint32_t(uint16_t(letter)) | (fontPart & 0xFFFF0000)))
                {
                    isNoted = 1;
                    break;
                }
                const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
                Store32(frame.Address(0), next);
                entry = next;
            } while (entry != 0);
        }
        // Add it
        if (!True(isNoted))
        {
            const uint32_t newEntry = Call(ctx, base, datum_new, Load32(TlsSlot(ctx, tls::kFontCache) + 4));
            if (newEntry != kNone)
            {
                const uint32_t fontPart2 = font << 16;
                Store32(((newEntry << 3) & 0x7FFF8) + Load32(Load32(TlsSlot(ctx, tls::kFontCache) + 4) + 68) + 4,
                    uint32_t(uint16_t(letter)) | (fontPart2 & 0xFFFF0000));
            }
        }
    }
    return ((answer - 1) != 0 ? 1u : 0u);
})

// Finds where a letter is kept in memory.
//   In:  r3 key: the letter with its font
//   Out: r3 = its place, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821F16F8, font_cache_find_letter, {
    const uint32_t key = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, key);
    Store32(frame.Address(0), kNone);
    const uint32_t table = Load32(TlsSlot(ctx, tls::kFontCache) + 8);
    const uint32_t entry = Call(ctx, base, keyed_table_find, table, home + 20);
    if (entry != 0 && frame.Address(0) != 0)
    {
        Call(ctx, base, memory_copy, frame.Address(0), entry + 12, Load32(table + 40));
        return Load32(frame.Address(0));
    }
    return kNone;
})

// Checks a package of letters that was read from the file of the fonts, and turns its numbers into the console's order of bytes.
//   In:  r3 package: {(2 bytes each) where the list begins, +2 how many letters, +4 where the letters begin, +6 how many bytes they have}
//   Out: r3 = 1 if all numbers are in the allowed range
// (name unconfirmed)
H3_REPLACE_INT(821F2428, font_package_is_valid, {
    const uint32_t package = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHeadSize = 8, kEntrySize = 8, kPackageSize = 0x8000, kMostFonts = 16, kLeast = 12;
    const auto TurnBytes = [&](uint32_t layout, uint32_t data, uint32_t codes) {
        Call(ctx, base, data_turn_bytes, layout, data, Load32(codes), 0u, 0u);
    };
    if (package != 0)
        TurnBytes(kPackageLayout, package, kPackageLayoutCodes);
    {
        // Do the list and the letters lie inside, one behind the other, and is there something in them?
        const uint32_t listAt = Load16(package), listEnd = listAt + Load16(package + 2) * kEntrySize, lettersAt = Load16(package + 4);
        const uint32_t lettersEnd = lettersAt + Load16(package + 6);
        if (listAt < kHeadSize || listEnd > kPackageSize || lettersAt < kHeadSize || lettersEnd > kPackageSize || lettersAt < listEnd
            || Load16(package + 2) == 0 || Load16(package + 6) == 0)
            return 0;
    }
    for (uint32_t i = 0; i < Load16(package + 2); ++i)
    {
        // The entry in the list: {(2 bytes) which font, +2 (2 bytes) which letter, +4 (2 bytes) where it lies}
        const uint32_t entry = package + Load16(package) + i * kEntrySize;
        TurnBytes(kLetterEntryLayout, entry, kLetterEntryCodes);
        const uint32_t letterAt = Load16(entry + 4), begin = Load16(package + 4), end = begin + Load16(package + 6);
        if (Load16(entry) >= kMostFonts || letterAt < begin || letterAt + kLeast > end)
            return 0;
        // The letter itself: {.., +2 (2 bytes) how many bytes, ..}. It must not reach beyond the end
        const uint32_t letter = package + letterAt;
        TurnBytes(kLetterLayout, letter, kLetterCodes);
        if (!True(Call(ctx, base, font_letter_is_valid, letter)))
            return 0;
        if (const uint32_t size = Load16(letter + 2); size == 0 || letterAt + size > uint32_t(Load16(package + 4)) + Load16(package + 6))
            return 0;
    }
    return 1;
})

// Writes the next piece of a file while the game goes on. If the piece before isn't written yet, it waits for it. The second argument
// has 8 bytes: where the piece is, and how many bytes.
//   In:  r3 writer: {.., +4 the file, +8 how much is written, +12 a piece is on its way, +16 check sum, +20 (byte) all is well, +24 to
//          +56 the order for the system, +60 the own memory}
//        r5 pieceAt: gets the same 8 bytes when all is done
//   Out: r3 = 1 while all is well
H3_REPLACE_INT(821F3018, copy_writer_write, {
    constexpr uint32_t kFileReadDone = 0x822865A8;
    const uint32_t writer = ctx.r3.u32, pieceAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t piece = ctx.r4.u64;
    GuestFrame frame(ctx, base, 80);
    Store64(home + 24, piece);
    // Wait for the piece before
    while (!True(Call(ctx, base, copy_writer_check, writer)))
    {
    }
    if (Load8(writer + 20) != 0)
    {
        const uint32_t written = Load32(writer + 8);
        Barrier();
        const uint32_t size = Load32(home + 28);
        // The order for the system: where in the file, and who is told
        Store32(writer + 48, written);
        const uint32_t done = writer + 24;
        Store32(writer + 56, done);
        Store32(writer + 52, 0);
        Store32(writer + 36, size);
        Barrier();
        Exchange(base, done, 0u);
        const uint32_t data = Load32(home + 24);
        Store64(frame.Address(0), Load64(writer + 60));
        const uint32_t ownMemory = Load32(frame.Address(0));
        // The caller may use its memory again at once
        Call(ctx, base, memory_copy, ownMemory, data, size);
        const uint32_t isSent = Call(ctx, base, WriteFileEx, Load32(writer + 4), ownMemory, size, writer + 40, kFileReadDone);
        if (isSent != 0)
        {
            Barrier();
            Exchange(base, writer + 12, 1u);
        }
        else
        {
            const uint32_t error = Call(ctx, base, get_last_error_thunk);
            Store8(writer + 20, 0);
            Store32(kLastFileError, error);
        }
        while (!True(Call(ctx, base, copy_writer_check, writer)))
        {
        }
        if (Load8(writer + 20) != 0)
        {
            // The check sum: all words with "exclusive or"
            Store32(frame.Address(0), 0);
            Store32(frame.Address(4), 0);
            Store64(pieceAt, piece);
            const uint32_t wordCount = size >> 3;
            if (wordCount != 0)
            {
                uint32_t wordAt = data;
                uint32_t wordsLeft = wordCount;
                uint64_t sum = 0;
                do
                {
                    wordsLeft = wordsLeft - 1;
                    sum = Load64(wordAt) ^ sum;
                    wordAt = wordAt + 8;
                } while (wordsLeft != 0);
                Store64(frame.Address(0), sum);
            }
            Store32(writer + 16, (Load32(writer + 16) ^ Load32(frame.Address(4))) ^ Load32(frame.Address(0)));
        }
    }
    return uint32_t(Load8(writer + 20));
})

// Sets how long a player has to wait until they come back to life, and tells the other consoles.
//   In:  r3 the player
//        r4 ticks: how many ticks
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82207248, player_set_wait, {
    const uint32_t player_ = ctx.r3.u32, ticks = ctx.r4.u32;
    constexpr uint32_t kTicksLeft = 632, kSecondsLeft = 644, kWaitHasChanged = 0x800;
    constexpr int32_t kMostSeconds = 1023;  // the seconds have ten bits in the message
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    Store32(player + kTicksLeft, ticks);
    const int32_t seconds = int32_t(Divide(ticks, SignedShort(TlsSlot(ctx, kGameTime) + 4)));
    Store32(player + kSecondsLeft, uint32_t(std::clamp(seconds, 0, kMostSeconds)));
    return Call(ctx, base, player_rules_changed, Signed16(player_), kWaitHasChanged);
})

// At the end of each tick: does what other threads have asked for about objects, effects and decals (pictures on surfaces), and empties the
// lists.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220D0E0, threads_carry_out_requests, {
    constexpr uint32_t kEffectMessageCarryOut = 0x8223BF78, kStandsStill = 1, kRequestSize = 8, kDeleteDecals = 1;
    GuestFrame frame(ctx, base, 64);
    const uint32_t objects = TlsSlot(ctx, tls::kObjectMessages), effects = TlsSlot(ctx, tls::kEffectMessages),
        decals = TlsSlot(ctx, tls::kDecalMessages);
    // A list: {how many requests, +4 one bit for each: it is written completely, then the requests}. Other threads write into it, so the numbers are
    // read in this order
    const auto ForEach = [&](uint32_t list, uint32_t mostRequests, auto&& carryOut) {
        const uint32_t count = Load32(list);
        Barrier();
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            const uint32_t bits = Load32(list + 4 + (i >> 5) * 4);
            Barrier();
            if ((bits & ShiftBit(i & 31)) != 0)
                carryOut(list + 4 + mostRequests / 8 + i * kRequestSize);
        }
    };
    if (Load32(kGameMode) != kStandsStill)
    {
        ForEach(objects, 2048, [&](uint32_t request) { Call(ctx, base, object_do_request, request); });
        Store32(kLocationUpdateCount, 0);
        Call(ctx, base, queue_for_each_complete, effects, kEffectMessageCarryOut);
        // {what to do, +4 the room}: the room gets its decals, or loses them
        ForEach(decals, 256, [&](uint32_t request) {
            Call(ctx, base, Load32(request) >= kDeleteDecals ? cluster_decals_delete : cluster_make_decals, request + 4);
        });
    }
    // All lists are empty again
    Call(ctx, base, shared_list_clear_2048, objects);
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, decals);
    return decals;
})

// Tells how much time a stopwatch has measured. One that stood still begins again with the present time.
//   In:  r3 watch: {+0 how long (8 bytes), +8 when it began (8 bytes), +16 (byte) 1 = stopped}
//   Out: r3 = the time (64 bits)
// (name unconfirmed)
H3_REPLACE_INT64(82219F60, stopwatch_take, {
    constexpr uint32_t kBegin = 8, kIsStopped = 16;
    const uint32_t watch = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint64_t measured = Load64(watch);
    // It runs: what has passed since it began comes on top
    if (Load8(watch + kIsStopped) == 0)
    {
        Call(ctx, base, stopwatch_get_running, watch);
        measured += ctx.r3.u64;
    }
    if (Load8(watch + kIsStopped) != 0)
    {
        // It stood still: from now on it runs again
        Store8(watch + kIsStopped, 0);
        const uint32_t hasExactClock = Call(ctx, base, QueryPerformanceCounter, frame.Address(0));
        Store64(watch + kBegin, hasExactClock != 0 ? Load64(frame.Address(0)) : uint64_t(Call(ctx, base, system_milliseconds)));
    }
    return measured;
})

// Tells how long a stopwatch runs already since it was started.
//   In:  r3 watch: the stopwatch
//   Out: r3 = the time (64 bits), never less than 0
// (name unconfirmed)
H3_REPLACE_INT64(82219FE8, stopwatch_get_running, {
    constexpr uint32_t kBegin = 8;
    const uint32_t watch = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t hasExactClock = Call(ctx, base, QueryPerformanceCounter, frame.Address(0));
    const uint64_t now = hasExactClock != 0 ? Load64(frame.Address(0)) : uint64_t(Call(ctx, base, system_milliseconds));
    const uint64_t passed = now - Load64(watch + kBegin);
    return int64_t(passed) >= 0 ? passed : 0;
})

// Turns the order of the bytes in all numbers of several equal records, for files that were written by another kind of computer.
//   In:  r3 layout: {.., +4 how large a record is, +8 which numbers are in it}
//        r4 data: the records
//        r5 count: how many
//   Out: r3 = a leftover
H3_REPLACE_INT(8221A128, byte_swap_records, {
    const uint32_t layout = ctx.r3.u32, data = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (data == 0 || int32_t(count) <= 0)
        return layout;
    // One after the other; the list of codes says which numbers each one has
    for (uint32_t i = 0; i < count; ++i)
        Call(ctx, base, data_turn_bytes, layout, data + Load32(layout + 4) * i, Load32(layout + 8), 0u, 0u);
    return ctx.r3.u32;
})

// Adds up to 64 bits to a stream: the second argument. They are collected in a word of 64 bits; when that is full it goes into the
// memory.
//   In:  r3 stream: {.., +4 the end of the memory, .., +24 bits in memory, +28 bits in all, +32 the word, +40 how many bits are in it,
//          +44 where the next goes}
//        r5 count: how many
//   Out: r3 = a leftover
H3_REPLACE_INT(82221560, bitstream_write_bits_64, {
    const uint32_t stream = ctx.r3.u32, count = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEnd = 4, kBitsStored = 24, kBitsInAll = 28, kWord = 32, kUsed = 40, kNext = 44;
    const uint64_t bits = ctx.r4.u64, word = Load64(stream + kWord);
    const uint32_t used = Load32(stream + kUsed), free = 64 - used, rest = count - free;
    Store32(stream + kBitsInAll, Load32(stream + kBitsInAll) + count);
    // They fit into the word
    if (int32_t(count) <= int32_t(free))
    {
        Store32(stream + kUsed, used + count);
        Store64(stream + kWord, ppc::Sld(word, count) | bits);
        return ctx.r3.u32;
    }
    // The word is full: its free bits get the first of the new ones, and it goes into the memory. If less than 8 bytes are left there, only
    // its beginning
    uint64_t full = ppc::Sld(word, free) | ppc::Srd(bits, rest);
    const uint32_t at = Load32(stream + kNext), end = Load32(stream + kEnd);
    if (at + 8 <= end)
    {
        Store64(at, full);
        Store32(stream + kNext, at + 8);
    }
    else if (at < end)
    {
        for (uint32_t to = at; to < end; ++to, full <<= 8)
            Store8(to, uint32_t(full >> 56));
        Store32(stream + kNext, end);
    }
    // The new word begins with all of the new bits. Those that are stored already are pushed out by the next ones
    Store64(stream + kWord, bits);
    Store32(stream + kUsed, rest);
    Store32(stream + kBitsStored, Load32(stream + kBitsStored) + 64);
    return ctx.r3.u32;
})

// Reads up to 64 bits from a stream. They come from a word of 64 bits; when that is empty the next one is taken from the memory.
//   In:  r3 stream: {.., +4 the end of the memory, .., +24 bits taken, +28 bits read, +32 the word, +40 how many of its bits are used,
//          +44 where the next is}
//        r4 count: how many
//   Out: r3 = the bits (64 bits)
H3_REPLACE_INT64(82221888, bitstream_read_bits_64, {
    const uint32_t stream = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kEnd = 4, kBitsTaken = 24, kBitsRead = 28, kWord = 32, kUsed = 40, kNext = 44;
    const uint32_t used = Load32(stream + kUsed);
    const uint64_t word = Load64(stream + kWord);
    Store32(stream + kBitsRead, Load32(stream + kBitsRead) + count);
    // The word has enough of them
    if (int32_t(count) <= int32_t(64 - used))
    {
        Store32(stream + kUsed, used + count);
        Store64(stream + kWord, ppc::Sld(word, count));
        return ppc::Srd(word, 64 - count);
    }
    // Take the next word
    const uint32_t at = Load32(stream + kNext), end = Load32(stream + kEnd);
    uint64_t nextWord = 0;
    uint32_t taken = 0;
    if (at + 8 <= end)
    {
        nextWord = Load64(at);
        taken = 64;
        Store32(stream + kNext, at + 8);
    }
    else if (at < end)
    {
        // Less than 8 bytes are left: byte by byte
        for (uint32_t from = at; from < end; ++from, taken += 8)
            nextWord = nextWord << 8 | Load8(from);
        nextWord = ppc::Sld(nextWord, 64 - taken);
        Store32(stream + kNext, end);
    }
    else
        taken = Load32(frame.Address(0));  // nothing is left. The original adds a number here to which it never gave a value
    Store32(stream + kBitsTaken, Load32(stream + kBitsTaken) + taken);
    const uint32_t usedOfNext = used + count - 64;
    Store32(stream + kUsed, usedOfNext);
    Store64(stream + kWord, ppc::Sld(nextWord, usedOfNext));
    // The last bits of the old word, and the first of the new one
    return ppc::Srd(nextWord, 64 - usedOfNext) | ppc::Srd(word, 64 - count);
})

// Makes the usual rules for a kind of game, with its name in the player's language.
//   In:  r3 rules: gets the rules
//        r4 kind: which kind of game
//   Out: r3 = the same address
H3_REPLACE_INT(82243A08, game_rules_make_default, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 2960);
    Store32(frame.Address(0), 0);
    // Empty rules, then the usual ones for this kind
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    Call(ctx, base, game_rules_begin, frame.Address(0), kind);
    const uint32_t functions = Load32(frame.Address(4));
    // The name
    Store16(frame.Address(880), 0);
    const uint32_t nameNumber = CallIndirect(ctx, base, Load32(functions), frame.Address(4));
    Call(ctx, base, game_kind_get_text, nameNumber, frame.Address(880));
    const uint32_t storedKind = Call(ctx, base, rules_kind_to_stored_kind, kind);
    Call(ctx, base, saved_file_make_head, frame.Address(624), kNone, storedKind, frame.Address(880), kNoText, 0u, 956u);
    // Nobody has changed them
    const uint32_t bits = Load16(frame.Address(428));
    Store32(frame.Address(852), kind);
    Store16(frame.Address(428), bits & ~1u);
    Call(ctx, base, game_names_copy, frame.Address(4), frame.Address(624));
    Call(ctx, base, game_rules_copy_as_kind, rules, frame.Address(0));
    return rules;
})

// Reads what a film or another console says about a player: whether they are there, their number, their looks and their choices.
//   In:  r3 stream: the message
//        r4 record: gets it {(byte) is there, +1 (byte) which controller, +2 their number, .., +16 what is known about them, +216 what they
//          have chosen, +288 (byte) .., +300 two bytes}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82247448, player_record_read, {
    const uint32_t stream = ctx.r3.u32, record = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    Store8(record, Call(ctx, base, bitstream_read_bool, stream));
    // None is -1, so these numbers are sent one larger
    Store8(record + 1, Call(ctx, base, bitstream_read_bits, stream, 5u) - 1);
    Call(ctx, base, bitstream_read_raw, stream, record + 2, 64u);
    Call(ctx, base, bitstream_read_player_properties, stream, record + 16, 0u);
    Call(ctx, base, bitstream_read_player_choices, stream, record + 216, 0u);
    Store8(record + 288, Call(ctx, base, bitstream_read_bits, stream, 5u) - 1);
    Call(ctx, base, bitstream_read_bits_64, stream, 16u);
    const uint32_t last = ctx.r3.u32;
    Store16(record + 300, last);
    return last;
})

// Stores the rules of the present game with the films that are kept by themselves, unless the newest stored rules are the same.
//   Out: r3 = a leftover
H3_REPLACE_INT(82228CC0, autosaved_rules_store, {
    // The list {for each stored file 536 bytes: .., +280 the check sum of its rules, .., +528 when it was made}
    constexpr uint32_t kEntrySize = 536, kCheckSum = 280, kWhen = 528;
    constexpr uint32_t kFileSize = 956, kNumber = 64, kRulesInFile = 324, kLastWord = 948;
    constexpr uint32_t kRulesOfGame = 568, kIsOpen = 272, kStoreSize = 4096;
    GuestFrame frame(ctx, base, 19104);
    const uint32_t countAt = frame.Address(0), entries = frame.Address(5632);
    Store32(countAt, 0);
    const uint32_t hasList = Call(ctx, base, stored_files_list, 0u, entries, 0u, 25u, countAt, 0u);
    if (!True(hasList))
        return hasList;

    // Which rules were stored last?
    const int32_t count = int32_t(Load32(countAt));
    uint32_t newest = kNone;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = entries + uint32_t(i) * kEntrySize;
        if (newest == kNone || int32_t(Call(ctx, base, CompareFileTime, entries + newest * kEntrySize + kWhen, entry + kWhen)) < 0)
            newest = uint32_t(i);
    }
    const uint32_t rules = TlsSlot(ctx, kGame) + kRulesOfGame;
    if (newest != kNone)
    {
        // Are they the same?
        Call(ctx, base, game_variant_make_check_sum, rules);
        const uint64_t checkSum = ctx.r3.u64;
        if (Load64(entries + newest * kEntrySize + kCheckSum) == checkSum)
            return uint32_t(checkSum);
    }

    // Put the file together
    const uint32_t file = frame.Address(560), path = frame.Address(304), work = frame.Address(16);
    Call(ctx, base, stored_rules_file_make, file);
    Store8(path, 0);
    const uint32_t kind = Load32(rules);
    Call(ctx, base, memory_copy, file + kNumber, rules + 12, 248u);
    Call(ctx, base, game_variant_make_check_sum, rules);
    Store64(file + kNumber, ctx.r3.u64);
    Call(ctx, base, game_rules_copy_as_kind, file + kRulesInFile, rules);
    Store32(file + kLastWord, 936);
    const uint32_t storedKind = Call(ctx, base, rules_kind_to_stored_kind, kind);
    Call(ctx, base, stored_file_make_new_path, storedKind, path);

    // Write it through a store in memory {file, store, size, used}
    const uint32_t writer = frame.Address(1520);
    Call(ctx, base, stored_work_open_file, work, path);
    Store32(writer + 12, 0);
    Store32(writer, work);
    Store32(writer + 4, frame.Address(1536));
    Store32(writer + 8, kStoreSize);
    uint32_t answer = Call(ctx, base, file_writer_write, writer, file, kFileSize);
    if (int32_t(Load32(writer + 12)) > 0)
    {
        answer = Call(ctx, base, file_write, Load32(writer), Load32(writer + 8), Load32(writer + 4));
        Store32(writer + 12, 0);
    }
    if (Load8(work + kIsOpen) != 0)
        answer = Call(ctx, base, file_close, work);
    return answer;
})
