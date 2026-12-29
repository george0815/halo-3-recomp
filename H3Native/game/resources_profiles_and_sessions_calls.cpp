// Regular work behind the scenes, done again and again while the game runs: keeping only those pictures and sounds loaded that are needed,
// following who has signed in, looking for new maps and game types, watching the network session, and fading the sound at the end of a round.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/variables_films.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cstdint>

// H3Recomp/hooks/random_seed.cpp: the network code has a seed of its own when a saved film is compared
void NetworkRandomSeedBase(PPCRegister& reg);

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084C68, game_playback_is_active);
H3_GAME_FUNCTION(82085C20, resource_set_needed);
H3_GAME_FUNCTION(8208A238, network_player_is_talking);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208A438, user_check_privilege);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(8208FC38, path_make_short);
H3_GAME_FUNCTION(8208FE00, wanted_file_is_old);
H3_GAME_FUNCTION(8208FFC0, network_settings_get);
H3_GAME_FUNCTION(82090140, content_find_state);
H3_GAME_FUNCTION(82090238, network_file_get_sum);
H3_GAME_FUNCTION(82093218, game_variant_get_packed);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(820934A8, wanted_file_set_version);
H3_GAME_FUNCTION(82093568, map_variant_get_packed);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(820972A8, session_part_update);
H3_GAME_FUNCTION(82097580, session_keep_together);
H3_GAME_FUNCTION(82098258, simulation_is_not_in_step);  // network_session_life_cycle_is_busy
H3_GAME_FUNCTION(820982A8, session_has_other_peers);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(821A7BD0, sounds_end_of_class);
H3_GAME_FUNCTION(821B7030, user_is_present);  // sound_definition_is_looping
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);  // game_globals_option_304_active_not_3
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821C28D8, game_variant_read);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821D0388, map_variant_read);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E15F0, session_seconds_get);
H3_GAME_FUNCTION(821E2DA0, film_set_speed);
H3_GAME_FUNCTION(821E2F00, film_show_jump_message);
H3_GAME_FUNCTION(821E3138, film_begin_free_cameras);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821E4708, next_game_prepare);
H3_GAME_FUNCTION(821F9CA0, looping_sounds_delete_class);
H3_GAME_FUNCTION(821FAE50, sound_class_is_valid);
H3_GAME_FUNCTION(821FB1F0, sound_gain_set);
H3_GAME_FUNCTION(821FB270, sound_classes_set_gain);
H3_GAME_FUNCTION(821FC628, sounds_make_quiet);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(8223F818, sounds_pause_with_game);
H3_GAME_FUNCTION(82280878, film_piece_update_saving);
H3_GAME_FUNCTION(822838B8, saved_file_list_close);  // content_catalogue_dispose
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);  // session_state_flag_get
H3_GAME_FUNCTION(823A0128, saved_film_read_ticks);
H3_GAME_FUNCTION(823A0350, network_session_begin_end);
H3_GAME_FUNCTION(823A0550, game_check_end);
H3_GAME_FUNCTION(823A2CC8, network_is_idle);
H3_GAME_FUNCTION(823BD028, simulation_take_end_of_game);
H3_GAME_FUNCTION(823BD380, simulation_get_ticks_to_play);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C31D8, download_step);
H3_GAME_FUNCTION(823C3578, load_request_update);
H3_GAME_FUNCTION(823C3738, load_request_update_simple);
H3_GAME_FUNCTION(823C49A0, match_set_file_name);
H3_GAME_FUNCTION(82404EB0, network_list_has_file);
H3_GAME_FUNCTION(82404F18, web_cache_begin_reading);
H3_GAME_FUNCTION(824050B8, network_list_remove_file);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(824702C0, controller_note_detached);
H3_GAME_FUNCTION(8247BF18, profile_sign_in);
H3_GAME_FUNCTION(8247C1C8, user_forget);
H3_GAME_FUNCTION(82494920, player_message_remove);
H3_GAME_FUNCTION(8257AC90, matches_choose_list);
H3_GAME_FUNCTION(8257CF88, playlists_read);
H3_GAME_FUNCTION(8257DE48, message_read_maps);
H3_GAME_FUNCTION(8257DF38, message_read_match_files);
H3_GAME_FUNCTION(8257E478, online_files_get_game_list);
H3_GAME_FUNCTION(8257E548, matches_get_list_file);
H3_GAME_FUNCTION(8257E618, matches_get_game_set_file);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(8259F738, XEnableScreenSaver);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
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

    // What is shown at this console: the state of its session {.., +64 not 0: a film or something else sets the time, .. see below}
    constexpr uint32_t kViewTicksNow = 64248, kViewTicksShown = 0x10000 + 76, kViewVolume = 0x10000 + 508, kViewLeaving = 0x10000 + 584,
                       kViewLeaveReason = 0x10000 + 588;

    // Notes that this console should leave the game, and why. The first reason counts
    void LeaveGame(uint32_t reason)
    {
        if (Load8(kFilm + kViewLeaving) != 0)
            return;
        Store8(kFilm + kViewLeaving, 1);
        Store32(kFilm + kViewLeaveReason, reason);
    }

    // Is the session in one of the three states in which a game is played (2, 5 or 6)?
    bool IsPlaying(uint32_t state) { return state == 2 || state == 5 || state == 6; }

    // The description of a map or a game type that is wanted {text, up to 256 letters, +256 .., +260 where from, +264 how long to wait, +268 ..}
    constexpr uint32_t kWantedFrom = 260, kWaitUsual = 600;
    void ClearWanted(uint32_t wanted)
    {
        Store8(wanted, 0);
        Store32(wanted + 256, 0);
        Store32(wanted + kWantedFrom, 0);
        Store32(wanted + 264, kWaitUsual);
        Store32(wanted + 268, 0);
    }
}

// Brings the notes on resources (pictures, sounds and models that are loaded when needed) up to date: which are needed no more, which are
// needed now, and which were given up. Each question is answered for 32 resources at once: every list has one bit for each of them.
//   In:  r3 the store {+8 the table of all resources {.., +36 size of an entry, .., +56 how many, .., +68 the entries}, and lists of bits: +12
//        loaded, +20 kept anyway, +36 noted as needed, +44 to be noted again, +60 kept for longer; +95 1: ignore that last list}; r4 where "something
//        changed" is noted; r5 the user's lists {{.., +20 bits: the user has its address}}
//   Out: *r4 = 1 if something changed (it stays 1 if it was); r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820857A8, resources_update_needed, {
    constexpr uint32_t kLoaded = 12, kKept = 20, kNoted = 36, kNoteAgain = 44, kKeptLonger = 60;
    const uint32_t store = ctx.r3.u32, anyChangeAt = ctx.r4.u32, user = ctx.r5.u32;
    const uint32_t userLists = Load32(user);
    GuestFrame frame(ctx, base, 160);
    const uint32_t changedAt = frame.Address(0);
    uint32_t result = store;

    // How many words of 32 bits each list has
    const auto Words = [&] { return int32_t((Load32(Load32(store + 8) + 56) + 31) >> 5); };
    const auto IgnoresLonger = [&] { return Load8(store + 95) != 0 ? 0xFFFFFFFF : 0u; };
    // Says that a resource is needed (1) or not (0). It is named by its number, with the salt from its entry in the upper half
    const auto SetNeeded = [&](int32_t index, uint32_t isNeeded) {
        const uint32_t table = Load32(store + 8);
        Store8(changedAt, 0);
        const uint32_t salt = Load16(Load32(table + 68) + Load32(table + 36) * uint32_t(index));
        result = Call(ctx, base, resource_set_needed, store, isNeeded, salt << 16 | uint32_t(index), changedAt, user);
    };
    const auto SetNeededAndNote = [&](int32_t index, uint32_t isNeeded) {
        SetNeeded(index, isNeeded);
        Store8(anyChangeAt, Load8(anyChangeAt) != 0 || Load8(changedAt) != 0 ? 1 : 0);
    };
    // Calls `act` for every bit that `wordAt` gives, from the lowest on
    const auto ForEachBit = [](int32_t words, const auto& wordAt, const auto& act) {
        for (int32_t i = 0; i < words; ++i)
            for (uint32_t left = wordAt(uint32_t(i) * 4); left != 0; left &= left - 1)
                act(i * 32 + std::countr_zero(left));
    };

    // The user has it, but it isn't noted as needed any more (or only the list of those kept for longer is missing it)
    {
        const uint32_t noted = Load32(store + kNoted), longer = Load32(store + kKeptLonger), known = Load32(userLists + 20);
        const uint32_t loaded = Load32(store + kLoaded), ignore = IgnoresLonger();
        ForEachBit(Words(), [&](uint32_t at) {
            const uint32_t stays = (Load32(longer + at) | ignore) & Load32(noted + at);
            return Load32(loaded + at) & ~stays & Load32(known + at);
        }, [&](int32_t index) { SetNeededAndNote(index, 0); });
    }
    // The other way round: loaded and noted, but the user hasn't got it yet
    {
        const uint32_t loaded = Load32(store + kLoaded), ignore = IgnoresLonger(), known = Load32(userLists + 20);
        const uint32_t noted = Load32(store + kNoted), longer = Load32(store + kKeptLonger);
        ForEachBit(Words(), [&](uint32_t at) {
            return (Load32(longer + at) | ignore) & Load32(loaded + at) & Load32(noted + at) & ~Load32(known + at);
        }, [&](int32_t index) { SetNeededAndNote(index, 1); });
    }
    // Those that have to be noted again. This doesn't count as a change
    {
        const uint32_t kept = Load32(store + kKept), again = Load32(store + kNoteAgain), noted = Load32(store + kNoted);
        ForEachBit(Words(), [&](uint32_t at) { return Load32(again + at) & ~Load32(kept + at) & Load32(noted + at); },
                   [&](int32_t index) { SetNeeded(index, 1); });
    }
    // At the end the lists should agree. The original looks for the first place where they don't, and then does nothing with it: probably what is
    // left of a test. Only the last word it looked at stays in r3
    {
        const uint32_t noted = Load32(store + kNoted), longer = Load32(store + kKeptLonger), known = Load32(userLists + 20);
        const uint32_t loaded = Load32(store + kLoaded), ignore = IgnoresLonger();
        const int32_t words = Words();
        for (int32_t i = 0; i < words; ++i)
        {
            const uint32_t at = uint32_t(i) * 4;
            result = Load32(noted + at);
            if (((((Load32(longer + at) | ignore) & result) ^ Load32(known + at)) & Load32(loaded + at)) != 0)
                break;
        }
    }
    return result;
})

// Follows who has signed in at one controller: copies the person's name and number, starts again when it is somebody else, asks what this
// person may do online, and tells others when somebody comes or goes.
//   In:  r3 the user, one of four {+0 bits: 1 active, 2 .., 4 a guest, 32 to 2048 what is allowed, +2 which controller slot, .., +8 bits: 64 new,
//        .., +2448 name, .., +2508 since when nobody is signed in}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82089AE8, user_update_sign_in, {
    constexpr uint32_t kUserSize = 2512;
    // What the console says about each {+0 signed in, +1 to +5 details, .., +16 number, +24 and +32 numbers online, +40 name}
    constexpr uint32_t kSignedInSize = 72;
    // The controller slots {+0 state, 0 free, .., +80 the number online, +88, +89, +95 to +97 details, .., +288 how often this changed}
    constexpr uint32_t kSlotSize = 392;
    constexpr uint32_t kOptionsSize = 672, kProfileSize = 1888;
    constexpr uint32_t kSignInTask = 0x00020014;
    constexpr uint32_t kActive = 1, kIsReady = 2, kGuest = 4, kKnown = 8, kName = 2448, kNobodySince = 2508;
    constexpr int32_t kNameLetters = 16, kPatience = 1000;  // milliseconds
    const uint32_t user = ctx.r3.u32;
    const uint32_t index = uint32_t(int32_t(user - kConsoleUsers) / int32_t(kUserSize));
    const uint32_t signedIn = kSignedInPlayers + index * kSignedInSize;
    GuestFrame frame(ctx, base, 192);
    const uint32_t scratch = frame.Address(8), numberAt = frame.Address(24);
    uint32_t result = user;

    const auto Bits = [&] { return uint32_t(Load16(user)); };
    const auto SetBit = [&](uint32_t bit, bool isSet) { Store16(user, isSet ? Bits() | bit : Bits() & ~bit); };
    const auto Slot = [&] { return kOwnUsers + uint32_t(Short(user + 2)) * kSlotSize; };
    const auto Now = [&] { return result = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds); };

    const bool wasActive = (Bits() & kActive) != 0;
    const bool isSignedIn = Load8(signedIn) != 0;
    const uint32_t active = Load8(kInputIsThere + uint32_t(int32_t(int16_t(index))));
    // Its slot, if that is in use (state 1 to 10). A slot that has become free is forgotten
    const int32_t slot = Short(user + 2);
    const bool hasSlot = slot >= 0 && slot < 4 && Load32(Slot()) - 1 <= 9;
    if (!hasSlot && slot != -1 && Load32(Slot()) == 0)
        Store16(user + 2, kNone);
    bool isReady = false;
    if (active != 0)
    {
        result = Call(ctx, base, network_player_is_talking, index);
        isReady = True(result);
    }

    if (!isSignedIn && (Bits() & kGuest) == 0)
    {
        // Nobody is there. If that lasts for a second, the user is cleared: a short gap can happen while somebody changes the account
        if (hasSlot)
        {
            if (const uint32_t since = Load32(user + kNobodySince); since == 0)
                Store32(user + kNobodySince, Now());
            else if (int32_t(Now() - since) > kPatience)
            {
                result = Call(ctx, base, user_forget, user);
                Store16(user, 0);
                for (uint32_t i = 0; i < kNameLetters * 2; i += 8)
                    Store64(user + kName + i, 0);
                Store32(user + kNobodySince, 0);
            }
        }
    }
    else
    {
        Store64(scratch, 0);
        if (hasSlot)
            result = Call(ctx, base, controller_get_account_number, user, scratch);  // the number of the one who had the slot until now
        // The number online: the second one, or if there is none, the first
        uint64_t online = 0;
        uint32_t details[5] = {};
        if (isSignedIn)
        {
            online = Load64(signedIn + 32);
            if (online == 0)
                online = Load64(signedIn + 24);
            for (uint32_t i = 0; i < 3; ++i)
                details[i] = Load8(signedIn + 1 + i);
        }
        const uint64_t number = Load64(signedIn + 16);
        details[3] = Load8(signedIn + 4);
        details[4] = Load8(signedIn + 5);
        Store64(numberAt, number);

        if (!hasSlot || Load64(scratch) != number)
        {
            // Somebody else: forget the settings and the saved things of the one before
            result = Call(ctx, base, saved_file_list_close, kStoredFiles + index * kOptionsSize);
            SetBit(kKnown, false);
            if (hasSlot)
                Call(ctx, base, user_forget, user);
            Call(ctx, base, memory_fill, kUserMedals + index * kProfileSize, 0u, kProfileSize);
            if ((Bits() & kGuest) == 0)
            {
                Store32(user + 8, Load32(user + 8) | 64);
                Store8(kAchievementsAreNew + index, 1);
            }
            result = Call(ctx, base, profile_sign_in, user, numberAt, Bits() >> 2 & 1);
        }

        if ((Bits() & kGuest) == 0)
        {
            // Copy the name, up to its end (a 0) but at most 16 letters of 2 bytes. The last one is always the end
            for (uint32_t i = 0; i < kNameLetters * 2; i += 8)
                Store64(user + kName + i, 0);
            if (Load8(signedIn) != 0)
            {
                for (uint32_t i = 0; i < kNameLetters; ++i)
                {
                    const uint32_t letter = Load16(signedIn + 40 + i * 2);
                    Store16(user + kName + i * 2, letter);
                    if (letter == 0)
                        break;
                }
                Store16(user + kName + (kNameLetters - 1) * 2, 0);
            }
        }

        // The same for the slot, which counts how often this changed
        const uint32_t record = Slot();
        constexpr uint32_t kDetails[5] = {88, 89, 95, 96, 97};
        bool isSame = online == Load64(record + 80);
        for (uint32_t i = 0; i < 5; ++i)
            isSame = isSame && details[i] == Load8(record + kDetails[i]);
        if (!isSame)
        {
            const uint32_t changes = Load32(record + 288);
            Store64(record + 80, online);
            for (uint32_t i = 0; i < 5; ++i)
                Store8(record + kDetails[i], details[i]);
            Store32(record + 288, changes + 1);
        }

        // What may this person do online? The numbers are the console's own (XPRIVILEGE_...). Of each pair the second one means "only with
        // friends", and only counts if the first isn't given
        bool talkToAll = false, talkToFriends = false, seeProfiles = false, seeFriendsProfiles = false, mayBuy = false, isSeenByAll = false,
             isSeenByFriends = false;
        if (isSignedIn)
        {
            const auto May = [&](uint32_t privilege) {
                result = Call(ctx, base, user_check_privilege, index, privilege, scratch);
                return result == 0 && Load32(scratch) != 0;
            };
            talkToAll = May(252);
            talkToFriends = !talkToAll && May(251);
            seeProfiles = May(249);
            seeFriendsProfiles = !seeProfiles && May(248);
            mayBuy = May(245);
            isSeenByAll = May(244);
            isSeenByFriends = !isSeenByAll && May(243);
        }
        SetBit(kIsReady, isReady);
        SetBit(32, talkToAll);
        SetBit(64, talkToFriends);
        SetBit(128, seeProfiles);
        SetBit(256, seeFriendsProfiles);
        SetBit(512, mayBuy);
        SetBit(1024, isSeenByAll);
        SetBit(2048, isSeenByFriends);
        Store32(user + kNobodySince, 0);
    }

    SetBit(kActive, active != 0);
    if (active == (wasActive ? 1u : 0u))
        return result;
    // Somebody came or went
    result = Call(ctx, base, user_is_present, user);
    if (!True(result))
        return result;
    if (active == 0)
        return Call(ctx, base, controller_note_detached, index);
    Store8(kControllerHasGone + index, 0);
    Call(ctx, base, player_message_remove, kPlayerMessages, kSignInTask, index, 0u);
    return Call(ctx, base, user_send_looks, index);
})

// Fades the sound of the game at the end of a round and at the beginning of the next one, and leaves a round that was given up.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208EB38, round_end_update_sound, {
    constexpr uint32_t kMuted = 0x10000 + 595, kFadesOut = 0x10000 + 515, kEndsNow = 0x10000 + 536, kEnded = 0x10000 + 520,
        kEndsSilently = 0x10000 + 524, kWaitsFor = 0x10000 + 532;
    constexpr uint32_t kTwo = 0x820242D8, kFadeAhead = 0x8202A1A4;
    constexpr uint32_t kFadeNames = 0x82039540, kFadeSettings = 0x8203CEE8;  // {+0 for loud, +4 for silent}
    constexpr int32_t kSoundClasses = 54;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double silent = Real(kZero), loud = Real(kOne);
    const auto Volume = [] { return Real(kFilm + kViewVolume); };
    uint32_t result = Call(ctx, base, film_show_jump_message);

    // Only in a running game
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return result;
    result = Call(ctx, base, game_is_playback);
    if (!True(result))
        return result;

    // Tells the console when the game is silent, and when not any more (probably so that it can play the player's own music)
    const uint32_t isMuted = Volume() > silent ? 0 : 1;
    if (Load8(kFilm + kMuted) != isMuted)
    {
        Call(ctx, base, XEnableScreenSaver, isMuted);
        Store8(kFilm + kMuted, isMuted);
    }
    Call(ctx, base, film_begin_free_cameras);

    // Sounds that were being loaded {how many, 32 bytes for each from +32 on: 0 not finished}. When all are there, one less is waited for
    if (const uint32_t banks = Load32(kFilmStates); banks != 0)
    {
        bool isLoading = false;
        for (int32_t i = 0; i < int32_t(Load32(banks)) && !isLoading; ++i)
            isLoading = Load32(banks + 32 + uint32_t(i) * 32) == 0;
        if (!isLoading)
        {
            const uint32_t left = Load32(kFilmBuffers + 16) - 1;
            Store32(kFilmBuffers + 16, left);
            if (left == 0)
                Store32(kFilmBuffers + 12, 0);
            Store32(kFilmStates, 0);
        }
    }
    if (True(Call(ctx, base, film_is_watched)) && !True(Call(ctx, base, film_piece_update_saving)))
        LeaveGame(2);

    // The round has just ended: note that, and make it loud
    result = Call(ctx, base, game_is_playback_not_3);
    if (True(result))
    {
        const uint32_t end = Load32(kFilm + kEndsNow);
        if (end != kNone && int32_t(Load32(kFilmTick)) < int32_t(end) && Load32(kFilm + kEnded) == kNone)
        {
            Store32(kFilm + kEnded, end);
            Store8(kFilm + kEndsSilently, Volume() == silent ? 1 : 0);
            ctx.f1.f64 = loud;
            Call(ctx, base, film_set_speed, result, 1u);
        }
    }
    // Silent as long as the picture hasn't caught up with the game
    if (True(Call(ctx, base, game_is_playback_not_3)))
    {
        const bool isShown = Load32(kFilm + 64) != 0 || Load32(kFilm + kViewTicksNow) == Load32(kFilm + kViewTicksShown);
        if (isShown && Load32(kFilm + kEnded) == kNone && Load32(kFilm + kWaitsFor) == kNone)
            StoreFloat(kFilm + kViewVolume, silent);
    }

    // After the end of the round everything becomes silent within two seconds
    const uint32_t seconds = frame.Address(0);
    if (True(Call(ctx, base, session_seconds_get, seconds)) && Load8(kFilm + kFadesOut) == 0)
    {
        const double passed = Real(seconds), half = Single(passed * Real(kHalf));
        const double part = !(half > silent) ? silent : !(half < loud) ? loud : half;
        const double gain = Single(loud - part);
        for (uint32_t i = 0; i < kSoundClasses; ++i)
        {
            if (!True(Call(ctx, base, sound_class_is_valid, i)))
                continue;
            const uint32_t soundClass = Call(ctx, base, sound_class_get, i);
            if ((Load16(soundClass + 10) & 1) != 0)
                continue;  // is always heard, such as the menu's
            ctx.f1.f64 = gain;
            const uint32_t decibels = Call(ctx, base, gain_to_decibels);
            ctx.f1.f64 = silent;  // at once
            Call(ctx, base, sound_gain_set, i, decibels, 0u, 1u);
        }
        if (!(Single(passed + Real(kTwo)) < Real(kFadeAhead)))
        {
            Call(ctx, base, sounds_make_quiet);
            Store8(kFilm + kFadesOut, 1);
        }
    }

    // Give all sounds the volume that was chosen
    result = Call(ctx, base, game_is_playback_not_3);
    if (!True(result) || Load8(kSoundFadeWaits) == 0 || TlsSlot(ctx, tls::kSoundClasses) == 0)
        return result;
    if (Volume() == silent)
    {
        ctx.f1.f64 = silent;
        Call(ctx, base, sound_classes_set_gain, kFadeSettings, Load32(kFadeNames + 4), 0u, 1u);
        return Call(ctx, base, sounds_pause_with_game, 1u);
    }
    ctx.f1.f64 = loud;
    Call(ctx, base, sound_classes_set_gain, kFadeSettings, Load32(kFadeNames), 0u, 1u);
    result = Call(ctx, base, sounds_pause_with_game, 0u);
    if (Volume() == loud)
        return result;
    // In between: some kinds of sounds are stopped, first those that play once, then those that go on
    for (const uint32_t kind : {38u, 49u, 48u})
    {
        Call(ctx, base, sounds_end_of_class, kind);
        result = Call(ctx, base, looping_sounds_delete_class, kind);
    }
    return result;
})

// One step of getting a file that is wanted, such as a map or a game type: from this console if it is there, or else from the network. If that
// fails it tries again later, and waits twice as long each time.
//   In:  r3 the job {.., +4 the name (empty: nothing is wanted), .., +264 not 0: may be on this console, .., +276 already read, +277 what is known
//        about the file, .., +1640 state: 0 look for it, 1 read, 2 and 3 load from the network, 4 write, 5 done, 6 failed, 7 not here, .., +1648
//        the running request, +1652 where to, +1656 how much room, +1660 how large it is, +1664 what can be tried again: 1 only after a failure, 2
//        also if not here, +1668 how long to wait, +1672 when to try again or -1, +1676 how often it wasn't here}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208F7E8, wanted_file_step, {
    constexpr uint32_t kName = 4, kMayBeHere = 264, kIsRead = 276, kKnown = 277, kState = 1640, kRequest = 1648, kSizeAt = 1660, kRetryKind = 1664,
                       kWait = 1668, kRetryTime = 1672, kMisses = 1676;
    constexpr uint32_t kLook = 0, kRead = 1, kLoad = 2, kLoadMore = 3, kWrite = 4, kDone = 5, kFailed = 6, kNotHere = 7;
    constexpr uint32_t kTwoSeconds = 0x82024904;  // 2000.0
    constexpr int32_t kLongestWait = 300000;  // 5 minutes
    const uint32_t job = ctx.r3.u32;
    if (Load8(job + kName) == 0)
        return job;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t shortName = frame.Address(32);
    const auto State = [&] { return Load32(job + kState); };
    uint32_t result = Call(ctx, base, game_in_progress);
    if (!True(result) && State() == kLook)
        return result;
    const uint32_t now = Call(ctx, base, system_milliseconds);
    // Is it still too early for the next try?
    const auto MustWait = [&] {
        const uint32_t retry = Load32(job + kRetryTime);
        return retry != kNone && int32_t(now) <= int32_t(retry);
    };

    // If the name now means another file, begin again
    Call(ctx, base, path_make_short, job + kName, shortName);
    result = Call(ctx, base, wanted_file_is_old, job, shortName);
    if (True(result))
        result = Call(ctx, base, wanted_file_end, job);

    if (State() == kLook)
    {
        // What does this console know about the file?
        bool mustWait = false, isKnown = false;
        if (Load32(job + kMayBeHere) != 0)
        {
            const uint32_t list = result = Call(ctx, base, network_settings_get);
            if (list == 0)
                mustWait = true;  // the list isn't there yet
            else
            {
                constexpr uint32_t kFound = 1, kFoundOld = 2, kMissing = 3, kNotReady = 4;
                const uint32_t found = result = Call(ctx, base, content_find_state, list, shortName);
                if (found == kNotReady)
                    mustWait = true;
                else if (Load8(job + kIsRead) != 0)
                    isKnown = true;
                else if (found == kFound || found == kFoundOld)
                {
                    result = Call(ctx, base, network_file_get_sum, list, shortName, job + kKnown);
                    isKnown = True(result);
                }
                else if (found == kMissing)
                {
                    if (MustWait())
                        mustWait = true;
                    else
                    {
                        const uint32_t misses = Load32(job + kMisses);
                        Store32(job + kState, kNotHere);
                        Store32(job + kMisses, misses + 1);
                    }
                }
            }
        }
        if (!mustWait && State() == kLook)
        {
            const auto HasCopy = [&](uint32_t known) {
                result = Call(ctx, base, network_list_has_file, kWebCache, shortName, known);
                return True(result);
            };
            if (isKnown && HasCopy(job + kKnown))
            {
                // A copy from an earlier time, and it is still the right one
                result = Call(ctx, base, web_cache_begin_reading, kWebCache, shortName, job + kKnown, Load32(job + 1652),
                    Load32(job + 1656), job + kSizeAt, job + kRequest);
                if (True(result))
                    Store32(job + kState, kRead);
            }
            else
            {
                // An old copy is of no use: remove it
                if (HasCopy(0))
                    result = Call(ctx, base, network_list_remove_file, kWebCache, shortName);
                if (!MustWait())
                    Store32(job + kState, kLoad);
            }
        }
    }

    // Go on with what is running
    if (const uint32_t state = State(); state == kRead)
        result = Call(ctx, base, load_request_update, job);
    else if (state == kWrite)
        result = Call(ctx, base, load_request_update_simple, job);
    else if (state == kLoadMore || state == kLoad)
        result = Call(ctx, base, download_step, job);

    // The next number from 0 to 1 of the network's own seed, plus 1. By chance some wait longer: otherwise all consoles would ask at the same time
    const auto OneToTwo = [&] {
        constexpr uint32_t kSeedBase = 0x827E0000, kSeedOffset = 13896;
        PPCRegister seedBase;
        seedBase.u64 = kSeedBase;
        NetworkRandomSeedBase(seedBase);
        const double random = Single(double(NextRandom(seedBase.u32 + kSeedOffset) >> 16));
        return Single(random * Real(kRandomToUnit) + Real(kOne));
    };
    const uint32_t state = State(), retryKind = Load32(job + kRetryKind);
    if (state == kDone || state == kWrite)
    {
        // It worked, so the next wait is short again: 2 to 4 seconds
        Store32(job + kRetryTime, kNone);
        Store32(job + kWait, uint32_t(objects::TruncateToInt32(Single(OneToTwo() * Real(kTwoSeconds)))));
        return result;
    }
    const bool triesAgain = (retryKind == 1 && state == kFailed) || (retryKind == 2 && (state == kFailed || state == kNotHere));
    if (!triesAgain)
        return result;
    const int32_t wait = int32_t(Load32(job + kWait)), doubled = int32_t(uint32_t(wait) * 2);
    const double time = Single(OneToTwo() * Single(double(wait)) + ToReal(now));
    Store32(job + kRetryTime, uint32_t(objects::TruncateToInt32(time)));
    Store32(job + kWait, uint32_t(doubled > kLongestWait ? kLongestWait : doubled));
    Store32(job + kState, kLook);
    return result;
})

// Keeps five files from the network up to date: the list of matches, the message of the day in the player's language, the picture or list that
// belongs to the chosen match, and the game type and map that somebody wants to play. Each is loaded in the background, then unpacked, and a note
// says if it can be used.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82092B10, network_files_update, {
    // {+0 the chosen match or 0, .., the five jobs (see wanted_file_step), and for each: 1 usable, 1 not usable, which version was unpacked}
    constexpr uint32_t kMatches = 16, kMessage = 23532, kChosen = 44340, kGameType = 63608, kMap = 68124;
    constexpr uint32_t kUserBefore = 0x831DB098;
    constexpr uint32_t kMatchesName = 0x82045234, kMessageName = 0x82045250;
    constexpr uint32_t kReady = 2, kNothingNew = 1;   // what a job answers
    constexpr uint32_t kJobState = 1640, kJobIsRead = 276, kWriting = 4;  // in a job; while it writes, its file must not be touched
    constexpr uint32_t kReading = 3;
    GuestFrame frame(ctx, base, 1744);
    const uint32_t sizeAt = frame.Address(0), dataAt = frame.Address(4), stream = frame.Address(16), wanted = frame.Address(176);
    uint32_t result = 0;

    // Another user: all names have to be made again
    if (const uint32_t userNow = Load32(kNetworkFilesVersion); Load32(kUserBefore) != userNow)
    {
        Store32(kUserBefore, userNow);
        ClearWanted(wanted);
        Call(ctx, base, storage_format_path, wanted);
        Call(ctx, base, text_print_more_256, wanted, kMatchesName, 11u);
        Store32(wanted + 268, 0);
        Store32(wanted + kWantedFrom, 1);
        Call(ctx, base, wanted_file_set, kOnlineSettings + kMatches, wanted);

        // The message's name has the language in it
        Call(ctx, base, storage_format_path, wanted);
        uint32_t language = Load32(kConsoleLanguage);
        if (language == kNone)
        {
            language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
            Store32(kConsoleLanguage, language);
        }
        const uint32_t languageName = Call(ctx, base, language_get_short_name, language, 0u);
        Call(ctx, base, text_print_more_256, wanted, kMessageName, languageName, 3u);
        Store32(wanted + 268, 0);
        Store32(wanted + kWantedFrom, 2);
        Call(ctx, base, wanted_file_set, kOnlineSettings + kMessage, wanted);

        // What belongs to the chosen match isn't there any more
        Store8(kOnlineSettings + 44332, 0);
        Store8(kOnlineSettings + 44333, 0);
        Call(ctx, base, wanted_file_end, kOnlineSettings + kChosen);
        Store32(kOnlineSettings + 63592, Load32(kOnlineSettings + 46016));
        if (const uint32_t match = Load32(kOnlineSettings); match != 0)
        {
            Call(ctx, base, match_set_file_name, wanted, uint32_t(Load16(match + 52)));
            Call(ctx, base, wanted_file_set, kOnlineSettings + kChosen, wanted);
            Call(ctx, base, wanted_file_set_version, kOnlineSettings + kChosen, Load32(kOnlineSettings) + 32);
        }
        else
        {
            Store8(wanted, 0);
            Call(ctx, base, wanted_file_set, kOnlineSettings + kChosen, wanted);
            if (Load8(kOnlineSettings + 44616) == 1)
            {
                Call(ctx, base, wanted_file_end, kOnlineSettings + kChosen);
                Store8(kOnlineSettings + 44616, 0);
            }
        }
    }
    // Each job does one step
    for (const uint32_t job : {kMatches, kMessage, kChosen, kGameType, kMap})
        Call(ctx, base, wanted_file_step, kOnlineSettings + job);

    // Prepares a job's data for reading bit by bit. False if there is none
    const auto OpenData = [&](uint32_t to) {
        const uint32_t data = Load32(dataAt);
        if (data == 0)
            return false;
        Call(ctx, base, bitstream_initialize, to, data, Load32(sizeAt));
        Call(ctx, base, bitstream_reset, to, kReading);
        return true;
    };
    // Is there a version that wasn't unpacked yet?
    const auto IsNew = [&](uint32_t version, uint32_t unpackedAt) {
        return Load32(kOnlineSettings + unpackedAt) != version && True(Call(ctx, base, network_is_idle));
    };
    const auto SetUsable = [](uint32_t at, bool isUsable) {
        Store8(kOnlineSettings + at, isUsable ? 1 : 0);
        Store8(kOnlineSettings + at + 1, isUsable ? 0 : 1);
    };

    // The list of matches
    if (const uint32_t version = Load32(kOnlineSettings + 1692); IsNew(version, 12))
    {
        const uint32_t status = Call(ctx, base, online_files_get_game_list, kOnlineSettings + kMatches, dataAt, sizeAt);
        if (status == kReady)
        {
            // The chosen match is chosen again in the new list
            const uint32_t match = Load32(kOnlineSettings), chosen = match != 0 ? Load16(match + 52) : kNone;
            const bool isRead = OpenData(stream) && True(Call(ctx, base, playlists_read, stream, kOnlineSettings + 187616));
            if (isRead)
                Call(ctx, base, matches_choose_list, chosen, 0u, 0u);
            SetUsable(8, isRead);
        }
        else if (status != kNothingNew)
            Store8(kOnlineSettings + 9, 1);
        if (status != kNothingNew)
            Store32(kOnlineSettings + 12, version);
    }
    // The message of the day
    if (const uint32_t version = Load32(kOnlineSettings + 25208); IsNew(version, 23528))
    {
        const uint32_t status = Call(ctx, base, matches_get_list_file, kOnlineSettings + kMessage, dataAt, sizeAt);
        if (status == kReady)
            SetUsable(23524, OpenData(stream) && True(Call(ctx, base, message_read_maps, stream, kOnlineSettings + 207224)));
        else if (status != kNothingNew)
            Store8(kOnlineSettings + 23525, 1);
        if (status != kNothingNew)
            Store32(kOnlineSettings + 23528, version);
    }
    // What belongs to the chosen match
    if (const uint32_t version = Load32(kOnlineSettings + 46016); IsNew(version, 44336))
    {
        const uint32_t status = Call(ctx, base, matches_get_game_set_file, kOnlineSettings + kChosen, dataAt, sizeAt);
        if (status == kReady)
            SetUsable(44332, OpenData(stream) && True(Call(ctx, base, message_read_match_files, stream, kOnlineSettings + 224124)));
        else if (status != kNothingNew)
            SetUsable(44332, false);
        if (status != kNothingNew)
            Store32(kOnlineSettings + 44336, version);
    }

    // The game type and the map are only wanted once: afterwards their job gets an empty name
    const auto EndJob = [&](uint32_t job) {
        ClearWanted(wanted);
        result = Call(ctx, base, wanted_file_set, kOnlineSettings + job, wanted);
        if (Load8(kOnlineSettings + job + kJobIsRead) == 1)
        {
            result = Call(ctx, base, wanted_file_end, kOnlineSettings + job);
            Store8(kOnlineSettings + job + kJobIsRead, 0);
        }
    };
    uint32_t status = Call(ctx, base, game_variant_get_packed, kOnlineSettings + kGameType, dataAt, sizeAt);
    if (status != kNothingNew && Load32(kOnlineSettings + kGameType + kJobState) != kWriting)
    {
        if (status == kReady)
        {
            const bool isRead = OpenData(stream);
            if (isRead)
                Call(ctx, base, game_variant_read, kOnlineSettings + 129512, stream);
            SetUsable(63604, isRead);
        }
        else
            Store8(kOnlineSettings + 63605, 1);
        EndJob(kGameType);
    }
    status = result = Call(ctx, base, map_variant_get_packed, kOnlineSettings + kMap, dataAt, sizeAt);
    if (status == kNothingNew || Load32(kOnlineSettings + kMap + kJobState) == kWriting)
        return result;
    if (status == kReady)
    {
        const bool isRead = OpenData(stream);
        if (isRead)
        {
            Call(ctx, base, map_variant_begin, kOnlineSettings + 130128, kNone);
            Call(ctx, base, map_variant_read, kOnlineSettings + 130128, stream);
        }
        SetUsable(68120, isRead);
    }
    else
        Store8(kOnlineSettings + 68121, 1);
    EndJob(kMap);
    return result;
})

// Watches the network session from tick to tick: leaves the game when the connection is lost or the other consoles don't keep up, and tells
// the players about it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82096D90, network_game_update, {
    // {+0 there is a network game, +1 it must end, +2 a film is played, +3 it is over, .., +14 others take part, +16 and +17 save, +20 the
    // session, +24 the connections, .., +36 a text of 256 letters}
    constexpr uint32_t kIsThere = kSimulation, kMustEnd = kSimulation + 1, kIsFilm = kSimulation + 2, kIsOver = kSimulation + 3;
    constexpr uint32_t kEndedByHost = 5, kLostConnection = 6, kLeftGame = 9;  // reasons
    constexpr uint32_t kQuarter = 0x82033BC0, kNoText = 0x820009C0;
    GuestFrame frame(ctx, base, 64);
    const uint32_t ticksAt = frame.Address(0);
    uint32_t result = ctx.r3.u32;
    // Calls a function and notes what it leaves in r3
    const auto Run = [&](h3::native::GuestFunction function, auto... values) { return result = Call(ctx, base, function, values...); };
    const auto Is = [](uint32_t flag) { return Load8(flag) != 0; };
    const auto Session = [] { return Load32(kSimulation + 20); };  // {.., +8 state, .., +24 how far connected, .., +36 set up}
    const auto State = [&] { return Load32(Session() + 8); };
    const auto IsConnected = [&] { return Load8(Session() + 36) != 0 && Load32(Session() + 24) == 4; };

    if (Is(kIsThere) && Is(kIsOver) && True(Run(game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == 3)
        Run(next_game_prepare);
    const bool isThere = Is(kIsThere);
    if (isThere && Is(kIsFilm))
        Store8(kIsFilm, Run(game_playback_is_active));

    if (isThere && !Is(kIsOver) && True(Run(game_in_progress)))
    {
        // Reasons to end the game. Each one that applies sets kIsOver, so that the first counts
        if (Is(kMustEnd))
            Run(network_session_begin_end, kEndedByHost);
        if (!Is(kIsOver) && !True(Run(session_part_update, Load32(kSimulation + 24))))
            Run(network_session_begin_end, kLostConnection);
        if (!Is(kIsOver) && IsPlaying(State()) && Is(kFilm + kViewLeaving))
            Run(network_session_begin_end, kLeftGame);

        if (!Is(kIsOver) && !Is(kIsFilm))
            Run(session_keep_together, Session());
        Run(game_check_end);
        // Playing or about to: send what this console did
        if (!Is(kIsOver) && !Is(kIsFilm))
        {
            const uint32_t state = State();
            if ((state == 2 || (state >= 4 && state <= 6)) && IsConnected() && !True(Run(simulation_world_flag_get, Session())))
                Run(simulation_take_end_of_game, Session());
        }

        // Does this console, which follows another one, keep up with it?
        const auto FollowsHost = [&] {
            if (Is(kIsOver) || Is(kIsFilm))
                return false;
            const uint32_t state = State();
            return IsPlaying(state) && state != 6 && IsConnected() && !True(Run(simulation_world_flag_get, Session()));
        };
        const auto HasProblem = [&] {
            const uint32_t kind = Load16(TlsSlot(ctx, kGame) + 320);
            // Only these two kinds of game can catch up at all
            if (kind != 1 && kind != 2)
                return true;
            bool isProblem = false;
            // The ticks that have to be made up for now: all of them must be there
            int32_t behind = 0;
            if (Load32(kFilm + 64) == 0)
            {
                behind = int32_t(Load32(kFilm + kViewTicksNow) - Load32(kFilm + kViewTicksShown));
                if (behind > 0)
                {
                    Store32(ticksAt, 0);
                    if (!True(Run(saved_film_read_ticks, uint32_t(behind), ticksAt)) && int32_t(Load32(ticksAt)) != behind)
                        isProblem = true;
                }
            }
            // At most a quarter of a second's worth, rounded, may be waiting
            ppc::FlushModeOff flushModeOff(ctx);
            const uint32_t time = TlsSlot(ctx, kGameTime);
            const double perSecond = Single(Single(double(Short(time + 4))) * Real(time + 16));
            const int32_t most = objects::TruncateToInt32(Single(perSecond * Real(kQuarter) + Real(kHalf)));
            Store32(ticksAt, uint32_t(most));
            if (most > 0)
            {
                Run(simulation_get_ticks_to_play, Session(), 0u, ticksAt);
                if (behind != 0 && Load32(ticksAt) == 0)
                    isProblem = true;
            }
            return isProblem;
        };
        if (FollowsHost() && HasProblem())
        {
            LeaveGame(1);
            // Tell the player, unless a menu says something already
            if (!Is(kLifeCycle) || Load32(kLifeCycle + life_cycle::kState) == life_cycle::kNone)
                Run(main_request_menu);
        }
        if (True(Run(simulation_is_not_in_step)))
        {
            Run(csstrncpy, kSimulation + 36, kNoText, 256u);
            Store8(kSimulation + 291, 0);
        }
    }

    // Save once when the game is over, or when it was asked for
    const auto SaveIfAsked = [&](uint32_t askedAt) {
        if (!Is(askedAt))
            return;
        Run(film_file_close);
        Store8(askedAt, 0);
    };
    if (Is(kIsThere) && Is(kIsOver))
        SaveIfAsked(kSimulation + 16);
    if (Is(kIsThere) && Is(kIsOver) && IsPlaying(State()) && Load32(kFilm + 64) == 0)
        Run(film_file_close);
    if (Is(kIsThere))
        SaveIfAsked(kSimulation + 17);
    const bool hasOthers = Is(kIsThere) && True(Run(session_has_other_peers, Load32(kSimulation + 24)));
    Store8(kSimulation + 14, hasOthers ? 1 : 0);
    return result;
})
