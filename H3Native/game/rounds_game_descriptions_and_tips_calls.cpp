// Functions for the rules of a game: when a round ends, whether a description of a game is right, traits of players, and tips.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208BFE0, game_is_begun);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(8212A4A0, camera_set_director);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821C2B68, game_rules_set_kind);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D6118, saved_game_write_step);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821DDD78, reference_object_is_type);
H3_GAME_FUNCTION(821F7410, user_next_active_get);
H3_GAME_FUNCTION(822012B8, cameras_begin_level);
H3_GAME_FUNCTION(82201398, cameras_set_free);
H3_GAME_FUNCTION(82206E50, player_get_score_for_limit);
H3_GAME_FUNCTION(82206F90, team_get_points);
H3_GAME_FUNCTION(822075A8, engine_round_has_winner);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(822086C8, game_engine_get_leader);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(8220C330, round_get_time_left);
H3_GAME_FUNCTION(8220F130, film_stop);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82223C78, mask_merge_256);
H3_GAME_FUNCTION(82223E98, training_update_users);
H3_GAME_FUNCTION(822240A0, training_tips_update_and_save);
H3_GAME_FUNCTION(82240C08, cinematic_object_get);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(8224D940, script_thread_wake);
H3_GAME_FUNCTION(8224DC70, script_find_thread);
H3_GAME_FUNCTION(82264D40, game_settings_set_usual);
H3_GAME_FUNCTION(822655F0, game_settings_copy);
H3_GAME_FUNCTION(822669C0, player_traits_set_defaults);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82267048, player_get_power_up_traits);
H3_GAME_FUNCTION(822671C8, player_add_respawn_traits);
H3_GAME_FUNCTION(82267298, player_change_traits);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278490, team_get_next_active);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8247DF40, user_settings_set_tips_seen);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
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
}

// Tells whether the game is of another kind than kind 4. Kind 4 is the one where another machine decides what happens, so this asks:
// does this machine decide?
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A7940, game_is_not_kind_four, {
    const uint32_t yes = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient ? 1u : 0u;
    return (yes == 0 ? 1u : 0u);
})

// Gets the changed map ("map variant") of the current game ready. If it is damaged or not there, a new, empty one is made for the level.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B77C8, map_variant_make_ready, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, rules_make_valid, TlsSlot(ctx, kGame) + 568);
    const uint32_t place = TlsSlot(ctx, kGame) + 1184;
    // Can the one that came with the game be used?
    const uint32_t isValid = Call(ctx, base, map_variant_is_valid, place);
    if (True(isValid))
        return isValid;
    // No: begin a new one for this level
    return Call(ctx, base, map_variant_begin, place, Load32(TlsSlot(ctx, kGame) + 1440));
})

// (name unconfirmed)
H3_REPLACE_INT(821B7880, game_options_are_valid, {
    constexpr uint32_t kZeros = 0x8203AB90;  // 8 bytes of 0
    constexpr uint32_t kCampaign = 1, kMultiplayer = 2, kMostKinds = 5;
    constexpr uint32_t kMachines = 16, kMachineBytes = 6, kPlayersInAll = 16, kPlayerBytes = 296, kNumberBytes = 8;
    const uint32_t options = ctx.r3.u32, kind = Load32(options);
    const auto IsBelow = [](int32_t number, int32_t end) { return number >= 0 && number < end; };
    // The kind of game, how it is run together with other machines, the ticks in a second, and the path of the level, which must not be empty
    const int32_t ticksPerSecond = Short(options + 6);
    if (kind >= kMostKinds || !IsBelow(Byte(options + 4), 6) || ticksPerSecond <= 0 || ticksPerSecond > 300 || Load8(options + 36) == 0)
        return 0;
    // Which parts of the level are loaded first, and whether a film is played (0 no, 1 to 3 kinds of films). What +306 means isn't known, but
    // it doesn't go with a film
    if (!IsBelow(Short(options + 296), 48) || !IsBelow(Short(options + 304), 4) || (Load8(options + 306) != 0 && Load16(options + 304) != 0))
        return 0;
    // The changed map must belong to the level
    if (Load32(options + 1424) != kNone && Load32(options + 32) != Load32(options + 1424))
        return 0;
    // How points are counted in the campaign, and where the level begins
    if (!IsBelow(Short(options + 320), 3) || !IsBelow(Short(options + 318), 4))
        return 0;

    // The machines that take part: one bit for each of 16. No two of them may have the same address
    const uint32_t machines = Load32(options + 58656);
    const auto TakesPart = [&](uint32_t machine) { return (machines & ShiftBit(machine)) != 0; };
    const auto AddressOf = [&](uint32_t machine) { return options + 58660 + machine * kMachineBytes; };
    const auto IsSame = [](uint32_t one, uint32_t two, uint32_t bytes) { return CompareBytes(one, two, bytes) == 0; };
    if (machines >= (1u << kMachines))
        return 0;
    for (uint32_t i = 0; i < kMachines; ++i)
        for (uint32_t k = i + 1; TakesPart(i) && k < kMachines; ++k)
            if (TakesPart(k) && IsSame(AddressOf(i), AddressOf(k), kMachineBytes))
                return 0;

    // The players {(byte) 1: is there, +1 (byte) 1: isn't there any more, +2 (2 bytes) which user of the machine, +8 the machine, +14 the
    // number}. Each needs a number of their own
    const auto PlayerAt = [&](uint32_t player) { return options + 58768 + player * kPlayerBytes; };
    uint32_t players = 0;
    for (uint32_t i = 0; i < kPlayersInAll; ++i)
    {
        const uint32_t player = PlayerAt(i);
        if (Load8(player) == 0)
            continue;
        ++players;
        if (IsSame(player + 14, kZeros, kNumberBytes))
            return 0;
        for (uint32_t k = i + 1; k < kPlayersInAll; ++k)
            if (Load8(PlayerAt(k)) != 0 && IsSame(player + 14, PlayerAt(k) + 14, kNumberBytes))
                return 0;
        if (Load8(player + 1) != 0)
        {
            // Players who aren't at a machine any more must not name one
            if (!IsSame(player + 8, kZeros, kMachineBytes))
                return 0;
            continue;
        }
        // The machine of a player has to be one of those that take part
        uint32_t machine = 0;
        while (machine < kMachines && !(TakesPart(machine) && IsSame(player + 8, AddressOf(machine), kMachineBytes)))
            ++machine;
        if (!IsBelow(Short(player + 2), 4) || machine == kMachines)
            return 0;
    }

    // How many players there may be depends on the kind of game: up to 4 in the campaign, up to 16 in others. Kind 3 is the menu
    if (kind == kCampaign && !IsBelow(Short(options + 316), 4))
        return 0;
    const bool needsPlayers = kind == kCampaign || kind == kMultiplayer || kind == 3;
    if (needsPlayers && (players == 0 || players > (kind == kCampaign ? 4u : 16u) || Load8(options + 58756) == 0))
        return 0;
    return 1;
})

// Tells how many points win a round of Oddball and King of the Hill (function 7 of the rules; the other kinds of games give 0).
//   In:  r3 the rules
//   Out: r3 = the points
// (name unconfirmed)
H3_REPLACE_INT(821C2520, oddball_rules_get_points_to_win, {
    const uint32_t rules = ctx.r3.u32;
    return SignedShort(rules + 436);
})

namespace
{
    // Kinds of games in a match
    enum GameKind : uint32_t
    {
        kFlags = 1,
        kSlayer = 2,
        kOddball = 3,
        kHill = 4,
        kForge = 5,
        kVip = 6,
        kJuggernaut = 7,
        kTerritories = 8,
        kAssault = 9,
        kInfection = 10
    };

}

// Makes a set of rules one for a certain kind of game, by giving it the functions of that kind.
//   In:  r3 rules: where the rules are {the kind, +4 its functions, .., +428 (2 bytes) bits}
//        r4 kind: 0 to 10; anything else counts as 0
H3_REPLACE_INT(821C2B68, game_rules_set_kind, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32;
    // The functions of each kind are in the image, 40 bytes for each, but in another order: this is the place of each kind in it
    static constexpr uint32_t kPlaceOf[] = {0, 6, 1, 2, 3, 10, 9, 8, 5, 7, 4};
    constexpr uint32_t kFunctions = 0x8203C9A4, kFunctionsBytes = 40;
    const uint32_t known = kind <= kInfection ? kind : 0;
    Store32(rules, known);
    Store16(rules + 428, 0);
    Store32(rules + 4, kFunctions + kPlaceOf[known] * kFunctionsBytes);
    return ctx.r3.u32;
})

// Tells how many bytes the rules of a game take. Each kind of game has other rules, so the size depends on the kind.
//   In:  r3 rules: the rules {the kind, ..}
//   Out: r3 = the size
H3_REPLACE_INT(821C2D28, game_rules_get_size, {
    const uint32_t rules = ctx.r3.u32;
    static constexpr uint32_t kBytes[] = {432, 472, 480, 480, 472, 464, 536, 480, 496, 512, 560};
    const uint32_t kind = Load32(rules);
    return kBytes[kind <= kInfection ? kind : kInfection];
})

// Makes new rules for a kind of game, with the usual values.
//   In:  r3 rules: where to put them
//        r4 kind: the kind of game
//   Out: r3 = what the kind's own function leaves
// (name unconfirmed)
H3_REPLACE_INT(821C2DB0, game_rules_begin, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t ownRules = rules + 4;
    // Empty first, then the functions of the kind, then its usual values
    Call(ctx, base, memory_fill, ownRules, 0u, 608u);
    Call(ctx, base, game_rules_set_kind, rules, kind);
    Store16(rules + 428, uint32_t(Load16(rules + 428)) & ~1u);
    return CallIndirect(ctx, base, Load32(Load32(rules + 4) + 8), ownRules, kind);
})

// Do all teams (or players) have the same task by these rules? In a match for one flag, for example, one side attacks and the other one defends.
// Things in the level can be there only for one of both.
//   In:  r3 rules: the rules {the kind, ..}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C2E10, game_rules_are_symmetric, {
    const uint32_t rules = ctx.r3.u32;
    constexpr uint32_t kOneThing = 1;  // only one flag, or only one bomb
    switch (Load32(rules))
    {
    case kFlags:
        return Byte(rules + 438) != int32_t(kOneThing) ? 1 : 0;
    case kAssault:
        return SignedShort(rules + 440) != kOneThing ? 1 : 0;
    // A bit says that the sides take turns
    case kVip:
        return ~SignedShort(rules + 438) & 1;
    case kTerritories:
        return ~SignedShort(rules + 436) & 1;
    // One player against all, or zombies against humans
    case kJuggernaut:
    case kInfection:
        return 0;
    default:
        return 1;
    }
})

// Checks whether a changed map fits to the game: its version, the level that it belongs to, and that the numbers of its kinds of objects
// are the same as in the loaded level.
//   In:  r3 variant: the changed map
//   Out: r3 = 1 if it can be used
H3_REPLACE_INT(821CEE08, map_variant_is_valid, {
    const uint32_t variant = ctx.r3.u32;
    constexpr uint32_t kVersion = 12, kTypes = 14;
    GuestFrame frame(ctx, base, 32);
    if (Load16(variant + 248) != kVersion)
        return 0;
    if (Load32(variant + 256) == kNone)
        return 1;
    // It must have been made for exactly this level file. (+297: a map that comes with the game isn't checked)
    bool isValid = true;
    if (Load8(variant + 297) == 0 && True(Call(ctx, base, game_is_begun)) && Load32(TlsSlot(ctx, kGame) + 16) != 3)
        isValid = Call(ctx, base, crc_checksum_buffer, kNone, kLevelUserFiles, 256u) == Load32(variant + 300);
    const uint32_t scenario = Load32(kScenario);
    if (scenario == 0 || Load32(scenario + 8) != Load32(variant + 256))
        return isValid ? 1 : 0;
    // For the loaded level: the kinds of objects are numbered one type after the other. Where each type begins (+0xD330) and how many there are
    // in all (+250) has to be as in the level
    uint32_t kindCount = 0;
    for (uint32_t type = 0; type < kTypes; ++type)
    {
        const uint32_t typeInfo = Load32(kObjectTypes + type * 4), firstOfType = SignedShort(variant + 0xD330 + type * 2);
        if (Load16(typeInfo + 10) == 0xFFFF || Load16(typeInfo + 12) == 0xFFFF || firstOfType == kNone)
            continue;
        const uint32_t countOfType = Load32(scenario + SignedShort(typeInfo + 10));
        if (int32_t(countOfType) <= 0)
            continue;
        if (firstOfType != kindCount)
            return 0;
        kindCount = Signed16(kindCount + countOfType);
    }
    return isValid && kindCount == SignedShort(variant + 250) ? 1 : 0;
})

// Only calls another function.
//   Out: r3 = what that leaves
// (name unconfirmed)
H3_REPLACE_INT(821D6028, forward_821d6118, {
    return Call(ctx, base, saved_game_write_step);
})

// A player uses something in reach that is of a certain type. A machine that doesn't decide itself asks the one that does; otherwise the
// object is told about it right away.
//   In:  r3 the player
//        r4 choice: what is in reach; +4 is the object
//   Out: r3 = 1 if this was something for this function, else 0
// (name unconfirmed)
H3_REPLACE_INT(821DE270, player_take_over_vehicle_or_object, {
    constexpr uint32_t kPlace = 0x82808DB0;
    const uint32_t player = ctx.r3.u32, choice = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // Only this kind of choice
    if (Load16(choice) != 10)
        return 0;
    const uint32_t isType = Call(ctx, base, reference_object_is_type, player, 2u, choice);
    if (!True(isType))
        return 0;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        // Another machine decides: check here whether it is possible, then send the wish
        const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
        const uint32_t character = Load32(playerData + 40);
        const uint32_t isOnLeadingConsole = Call(ctx, base, object_player_is_here_on_client, character, 0u);
        if (!True(isOnLeadingConsole))
            return 1;
        Store32(frame.Address(4), character);
        const uint32_t table = Load32(kPlace);
        Store32(frame.Address(0), Load32(choice + 4));
        Call(ctx, base, simulation_event_send, 20u, 2u, frame.Address(0), kNone, 0u, 0u, table);
        return 1;
    }
    // This machine decides: build a message for the object with the player's character in it
    SetToZero(frame.Address(16), 52);
    const uint32_t object = Load32(choice + 4);
    Store32(frame.Address(16), 21);
    const uint32_t playerEntry = TlsElement(ctx, kPlayers, player, 880);
    Store32(frame.Address(20), Load32(playerEntry + 40));
    Call(ctx, base, object_submit_action, object, frame.Address(16));
    return 1;
})

// Tells how large a map file of a certain kind may be at most.
//   In:  r3 kind: the kind of map {0 a level of the campaign, 1 one for matches, 2 the menu, 3 what the maps for matches share, 4 what the
//          levels of the campaign share}. The names are taken from the sizes
//   Out: r3 = the size in bytes; almost no limit in special versions of the game
// (name unconfirmed)
H3_REPLACE_INT(821F5DE0, map_file_get_size_limit, {
    const uint32_t kind = ctx.r3.u32;
    constexpr uint32_t kMegabyte = 1024 * 1024, kNoLimit = 0x7FFFFFFF;
    static constexpr uint32_t kMegabytes[] = {500, 150, 65, 190, 550};
    // Two switches of the game's makers turn the limit off
    if (Load8(kLevelsAreNotCopied) != 0 || (Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0))
        return kNoLimit;
    return kind < std::size(kMegabytes) ? kMegabytes[kind] * kMegabyte : 0;
})

// Clears the fields of a map file's header that are filled in only after the file was signed. The signature is then worked out for the
// rest.
//   In:  r3 the header
H3_REPLACE_INT(821F5E98, map_header_clear_late_fields, {
    const uint32_t header = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The signature and what belongs to it
    Store32(header + 800, 0);
    Store64(header + 808, 0);
    SetToZero(header + 816, 60);
    // The hash and the name
    Call(ctx, base, memory_fill, header + 876, 0u, 256u);
    const uint32_t texts = header + 28;
    Call(ctx, base, memory_fill, texts, 0u, 256u);
    Store32(header + 324, 0);
    Store32(header + 328, 0);
    Store32(header + 364, 0);
    Store32(header + 368, 0);
    SetToZero(header + 372, 24);
    Store32(header + 1180, 0);
    Store32(header + 1184, 0);
    Store32(header + 1188, 0);
    Store32(header + 1192, 0);
    return texts;
})

// Prepares a line about a sound for the game's makers, but only in the campaign and when there is a sound. In this version of the game nobody gets
// to see it.
//   In:  r3 first: handed on
//        r4 the sound, or kNone
//        r9 text: a part of the line
// (name unconfirmed)
H3_REPLACE_INT(82200A28, sound_print_debug_line, {
    const uint32_t first = ctx.r3.u32, sound = ctx.r4.u32;
    constexpr uint32_t kSoundWord = 0x8203B1C0, kCampaignWord = 0x8203D190;  // "sound", "campaign"
    constexpr uint32_t kIsCampaign = 1;
    GuestFrame frame(ctx, base, 80);
    // {.., +16 which kind of game}
    if (Load32(TlsSlot(ctx, kGame) + 16) != kIsCampaign || sound == kNone)
        return first;
    // Whoever printed the line has been taken out, only this preparation is left
    const uint32_t arguments = frame.Address(48);
    Call(ctx, base, argument_list_initialize, arguments, 0u, 0u, 2u, kSoundWord, kCampaignWord);
    return arguments;
})

// Sets the cameras up after a game state was loaded. In a saved film the cameras stay free, and each looks at the player it was with; in a normal
// game they begin as at the start of a level.
// (name unconfirmed)
H3_REPLACE_INT(822010D8, cameras_begin_after_load, {
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kCameras = 4, kCameraBytes = 352, kIsFree = 1, kHasLeft = 2;
    if (!True(Call(ctx, base, game_is_playback)))
        return Call(ctx, base, cameras_begin_level);
    // A film: first take all cameras back, then free them if the film wants that
    Call(ctx, base, cameras_set_free, 0u);
    Call(ctx, base, cameras_set_free, uint32_t(Load8(TlsSlot(ctx, tls::kDirectorScripting))));
    for (uint32_t i = 0; i < kCameras; ++i)
    {
        const uint32_t watched = Load32(kWatchedPlayers + i * 4), camera = TlsSlot(ctx, tls::kDirectors) + i * kCameraBytes;
        if (CallMethod(ctx, base, camera, 0) != kIsFree)
            Call(ctx, base, camera_set_director, i, 1u);
        // Does the player that it looked at still exist?
        const uint32_t players = TlsSlot(ctx, kPlayers), index = watched & 0xFFFF;
        if (watched == kNone || int32_t(index) >= int32_t(Load32(players + 56)))
            continue;
        const uint32_t player = Load32(players + 68) + Load32(players + 36) * index, mark = SignedShort(player);
        if (mark != 0 && mark == uint32_t(int32_t(watched) >> 16) && (Load32(player + 4) & kHasLeft) == 0)
            Call(ctx, base, observer_set_player, camera, watched);
    }
    return ctx.r3.u32;
})

// Tells a player's score.
//   In:  r3 the player
//        r4 withOldRounds: 1: together with the rounds before this one
//   Out: r3 = the score, 0 when there is no multiplayer game
// (name unconfirmed)
H3_REPLACE_INT(82206D98, player_get_total_score, {
    const uint32_t player = ctx.r3.u32, withOldRounds = ctx.r4.u32;
        // Is there a multiplayer game at all?
if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t scores = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8;
    if (scores == 0)
        return 0;
    if (True(withOldRounds))
    {
        const uint32_t offset = uint32_t(uint16_t(player)) * 52;
        const uint32_t entry = offset + scores;
        // The sum may be fixed already
        if (Load8(entry + 46) != 0)
            return SignedShort(entry + 2);
        return Signed16(SignedShort(entry + 2) + SignedShort(entry));
    }
    const uint32_t entryOffset = uint32_t(uint16_t(player)) * 52;
    return SignedShort(entryOffset + scores);
})

// Gives the score of a player that counts for ending the round.
//   In:  r3 the player
//   Out: r3 = the score, 0 when there is no multiplayer game
// (name unconfirmed)
H3_REPLACE_INT(82206E50, player_get_score_for_limit, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kPlayerBytes = 52;
    // {.., +81228 which kind of game is played}
    if (EngineOfMatch(ctx) == 0)
        return 0;
    // The points of the match, 52 bytes for each player {(2 bytes) of this round, +2 (2 bytes) of the whole match, ..}. Once the round is over
    // (+63528), the sum counts
    const uint32_t points = Call(ctx, base, game_engine_get_state) + (player & 0xFFFF) * kPlayerBytes;
    return SignedShort(points + (Load8(TlsSlot(ctx, kGame) + 63528) != 0 ? 2 : 0));
})

// Asks the kind of multiplayer game that runs through the first of its functions.
//   In:  nothing
//   Out: r3 = the answer; 0 when there is no multiplayer game
// (name unconfirmed)
H3_REPLACE_INT(822084A0, match_get_kind_of_game, {
    GuestFrame frame(ctx, base, 16);
    if (!True(Call(ctx, base, game_engine_is_running)))
        return 0;
    // {.., +81228 which kind of game is played}. (Without one the original would read the functions at address 0; that can't happen while a match
    // runs)
    const uint32_t engine = EngineOfMatch(ctx);
    return CallMethod(ctx, base, engine, 0, 0u, 0u, 0u, 0u, 0u);
})

// Checks each tick whether the round of a multiplayer game is over: because the time is up, because the kind of game says so, or because a team or a
// player has the points that are needed.
// (name unconfirmed)
H3_REPLACE_INT(8220AA68, round_check_end, {
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsMultiplayer = 2, kRules = 568, kTeams = 8;
    enum Why : uint32_t
    {
        kTeamHasPoints = 5,
        kPlayerHasPoints = 6,
        kTimeIsUp = 11
    };
    // Another machine decides, or the round doesn't count
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || !True(Call(ctx, base, engine_round_counts)))
        return ctx.r3.u32;
    // The time limit and the points that win, from the rules {.., +4 its functions, .., +261 (byte) how many minutes}
    const auto Rules = [&] { return Load32(TlsSlot(ctx, kGame) + 16) != kIsMultiplayer ? 0 : TlsSlot(ctx, kGame) + kRules; };
    const int32_t seconds = int32_t(Load8(Rules() + 261)) * 60, pointsToWin = int32_t(CallMethod(ctx, base, Rules() + 4, 28));
    if (int32_t(Call(ctx, base, round_get_time_left, 0u)) <= 0 && seconds > 0)
        return Call(ctx, base, round_end, Call(ctx, base, game_engine_get_leader), 0u, kTimeIsUp);
    // The kind of game has its own reasons to end, for example when only one team is left
    const uint32_t isTeamAt = frame.Address(0), whyAt = frame.Address(4), winnerAt = frame.Address(8);
    Store32(winnerAt, kNone);
    Store8(isTeamAt, 0);
    Store32(whyAt, 0);
    if (True(Call(ctx, base, engine_round_has_winner, winnerAt, isTeamAt, whyAt)))
        return Call(ctx, base, round_end, Load32(winnerAt), uint32_t(Load8(isTeamAt)), Load32(whyAt));
    // Without such a limit it goes on
    if (pointsToWin <= 0)
        return ctx.r3.u32;
    // Has a team enough points?
    if (True(Call(ctx, base, engine_has_teams)))
    {
        const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12);
        uint32_t team = 0;
        while (team < kTeams && (ShiftBit(team) & teams) == 0)
            ++team;
        if (team == kTeams)
            return ctx.r3.u32;
        for (; team != kNone; team = Call(ctx, base, team_get_next_active, team))
            if (int32_t(Call(ctx, base, team_get_points, team)) >= pointsToWin)
                return Call(ctx, base, round_end, team, 0u, kTeamHasPoints);
        return ctx.r3.u32;
    }
    // Without teams: has a player enough points? {the player's data, +4 the table, +8 their handle, ..}
    const uint32_t search = frame.Address(16);
    BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, search)))
    {
        const uint32_t player = Load32(search + 8);
        if (int32_t(Call(ctx, base, player_get_score_for_limit, player)) >= pointsToWin)
            return Call(ctx, base, round_end, player, 0u, kPlayerHasPoints);
    }
    return ctx.r3.u32;
})

// Tells whether any player walks towards an object at the moment. Such an object isn't cleaned up, because somebody might want to pick it up.
//   In:  r3 the object
//   Out: r3 = 1 if a player comes closer
H3_REPLACE_INT(8220BBF8, object_is_walked_to, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kLeastSpeed = 0x82000A10, kMostAway = 0x82022BA4, kMostAside = 0x82058800;  // 2.25 = 1.5 squared; 100 = 10 squared; 15 degrees
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t speed = frame.Address(0), away = frame.Address(16), place = frame.Address(32), search = frame.Address(48);
    Call(ctx, base, object_get_origin, object, speed);
    const double x = Real(speed), y = Real(speed + 4), zero = Real(kZero), mostAside = Real(kMostAside), mostAway = Real(kMostAway),
                 leastSpeed = Real(kLeastSpeed);
    BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
    // How high both are doesn't matter
    StoreFloat(away + 8, zero);
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        // Each player's character: how it moves {data: .., +120 the speed} and where it is
        const uint32_t body = Load32(Load32(search) + 40);
        Copy(speed, Data(ctx, body) + 120, 12);
        Call(ctx, base, object_get_origin, body, place);
        const double awayX = Single(x - Real(place)), awayY = Single(y - Real(place + 4));
        StoreFloat(away, awayX);
        StoreFloat(away + 4, awayY);
        StoreFloat(speed + 8, zero);
        // Near enough, fast enough, and in the right direction?
        if (!(Single(awayY * awayY + Single(awayX * awayX)) < mostAway))
            continue;
        const double speedX = Real(speed), speedY = Real(speed + 4);
        if (!(Single(speedY * speedY + Single(speedX * speedX)) > leastSpeed))
            continue;
        Call(ctx, base, vector3d_angle_between_any, speed, away);
        if (ctx.f1.f64 < mostAside)
            return 1;
    }
    return 0;
})

// Ends the playing of a saved film.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8220F320, film_stop_now, {
    return Call(ctx, base, film_stop);
})

// Looks which tips the players at this console have seen, without writing them down for good.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82223E90, training_tips_update, {
    return Call(ctx, base, training_tips_update_and_save, 0u);
})

// Brings together which tips (how to jump, how to throw a grenade and so on) a player has seen in this game with those that their profile
// knows, so that nobody is told the same thing over and over.
//   In:  r3 save: 1 to write them into the profile in any case
// (name unconfirmed)
H3_REPLACE_INT(822240A0, training_tips_update_and_save, {
    constexpr uint32_t kTipsSeen = 0x83140310;  // in the settings of the first controller: a bit for each tip
    constexpr uint32_t kTipBytes = 32, kSettingsBytes = 2512, kTrainingBytes = 532;
    const uint32_t save = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t account = frame.Address(0), nobody = frame.Address(8), tips = frame.Address(16);
    // {.., +4 the player of each of the four users, .., +52 the controller of each player}
    const auto Users = [&ctx] { return TlsSlot(ctx, tls::kPlayerMappingGlobals); };
    // {+0 the account, .., +444 the tips seen in this game, .., +488 (byte) 1 = there are new ones to write}
    const auto Training = [&ctx](uint32_t user) { return TlsSlot(ctx, tls::kPlayerTraining) + user * kTrainingBytes; };

    const uint32_t updated = Call(ctx, base, training_update_users);
    // The first user who plays
    uint32_t user = 0;
    while (user < 4 && Load32(Users() + 4 + user * 4) == kNone)
        ++user;
    if (user == 4)
        return updated;
    do
    {
        const uint32_t player = Load32(Users() + 4 + user * 4);
        const uint32_t controller = Load32(Users() + 52 + uint32_t(uint16_t(player)) * 4);
        if (controller <= 3)
        {
            const uint32_t settings = controller * kSettingsBytes;
            Store64(nobody, 0);
            Copy(tips, kTipsSeen + settings, kTipBytes);
            // Is it still the same person who sits there? Then add what was seen in this game to what the profile knows
            Call(ctx, base, controller_get_account_number, kConsoleUsers + settings, account);
            bool hasNew = false;
            if (CompareBytes(nobody, account, 8) != 0)
            {
                const uint32_t training = Training(user);
                if (CompareBytes(account, training, 8) == 0 && True(Call(ctx, base, mask_merge_256, tips, training + 444)))
                {
                    Store8(training + 488, 1);
                    hasNew = true;
                }
            }
            // Write it into the profile, if there is something new
            if (save == 0)
            {
                if (hasNew)
                    Call(ctx, base, user_settings_set_tips_seen, kUserSettingsKept + settings, tips, 1u);
            }
            else if (Load8(Training(user) + 488) != 0)
            {
                Call(ctx, base, user_settings_set_tips_seen, kUserSettingsKept + settings, tips, 1u);
                Store8(Training(user) + 488, 0);
            }
        }
        user = Call(ctx, base, user_next_active_get, user);
    } while (user != kNone);
    return kNone;
})

// Finds the character or vehicle that a name in a cinematic stands for.
//   In:  r3 objectName: the name
//   Out: r3 = the object, or kNone
H3_REPLACE_INT(82240CF8, cinematic_object_get_unit, {
    const uint32_t objectName = ctx.r3.u32;
    const uint32_t count = Load32(TlsSlot(ctx, tls::kCinematicNow) + 16);
    uint32_t found = kNone;
    if (int32_t(count) > 0)
    {
        for (uint32_t index = 0, at = TlsSlot(ctx, tls::kCinematicNow) + 52; int32_t(index) < int32_t(count); ++index, at += 40)
        {
            if (found != kNone)
                break;
            // The cinematic's own list: a name of up to 32 letters, then the object
            const uint32_t difference = CompareTexts(objectName, at - 32);
            if (difference == 0)
            {
                const uint32_t object = Load32(at);
                // Only characters, vehicles and creatures count
                if (object != kNone && (ShiftBit(Signed8(Load8(Data(ctx, object) + 154))) & 0x1003) != 0)
                    found = object;
            }
        }
    }
    return found;
})

// Forgets all clips of the running cinematic. A clip says which objects are cut off at a plane, for example a wall that a camera looks through. The
// objects are then drawn whole again.
// (name unconfirmed)
H3_REPLACE_INT(822411E8, cinematic_clips_destroy, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kClips = 32, kClipBytes = 132, kObjectsOfClip = 24, kIsCut = 0x8000;
    // {.., +4 the tag of the cinematic, .., +4020 how many clips, .., +4056 the clips {bits, +4 the objects, ..}}
    const uint32_t cinematic = TlsSlot(ctx, tls::kCinematicNow);
    Store32(cinematic + 4020, 0);
    for (uint32_t i = 0; i < kClips; ++i)
    {
        const uint32_t clip = cinematic + 4056 + i * kClipBytes;
        Store32(clip, 0);
        FillWords(clip + 4, kNone, kObjectsOfClip);
    }
    const uint32_t tag = Load32(TlsSlot(ctx, tls::kCinematicNow) + 4);
    if (tag == kNone)
        return ctx.r3.u32;
    const uint32_t definition = TagData(tag);
    if (definition == 0)
        return ctx.r3.u32;
    // Take the mark from every object of the cinematic
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 60)); ++i)
        if (const uint32_t object = Call(ctx, base, cinematic_object_get, i); object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            Store32(data + 4, Load32(data + 4) & ~kIsCut);
        }
    return ctx.r3.u32;
})

// The script command "wake": starts a script that is waiting to be started.
//   In:  r4 thread: the script thread that runs the command
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224C7F8, hs_wake, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t parts = Load32(Load32(kScriptNodes) + 68);
    const uint32_t threadData = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    // The script is named by the command's argument; find its thread
    const uint32_t sleeper = Call(ctx, base, script_find_thread,
        uint32_t(Load16((uint32_t(uint16_t(Load32((uint32_t(uint16_t(Load32((uint32_t(uint16_t(Load32(SignedShort(threadData
        + 16) + threadData + 36)))) * 24 + parts + 16)))) * 24 + parts + 8)))) * 24 + parts + 16)));
    if (sleeper != kNone)
        Call(ctx, base, script_thread_wake, sleeper);
    // The command itself gives no result
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Sets a group of game settings to the usual values, but keeps those of the old ones that may be kept.
//   In:  r3 the settings
//   Out: r3 = what the copying leaves
// (name unconfirmed)
H3_REPLACE_INT(82264DC8, game_settings_make_valid, {
    constexpr uint32_t kPlace = 0x8203C9A4;
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 448);
    // The usual values
    Store32(frame.Address(0), kPlace);
    Store16(frame.Address(424), 0);
    Call(ctx, base, game_settings_set_usual, frame.Address(0));
    // Copying checks each value; so once there and once back
    Call(ctx, base, game_settings_copy, frame.Address(0), settings);
    return Call(ctx, base, game_settings_copy, settings, frame.Address(0));
})

// Turns a player's trait into the factor for how fast their shield comes back. Below 0 it gets weaker by itself.
//   In:  r3 traits: the player's traits {.., +1 (byte) which step was chosen}
//   Out: f1 = the factor; 1 for the usual
// (name unconfirmed)
H3_REPLACE_DOUBLE(82265E08, player_traits_get_shield_regeneration, {
    const uint32_t traits = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The steps 1 to 9: -25%, -10%, -5%, 0, 50%, 90%, 100%, 110%, 200%
    static constexpr uint32_t kSteps[] = {0x820009E0, 0x8273A1C0, 0x8205871C, kZero, kHalf, 0x820265BC, kOne, 0x820224F4, 0x820242D8};
    const uint32_t step = Load8(traits + 1);
    // 0 = as it is anyway
    return Real(step >= 1 && step <= std::size(kSteps) ? kSteps[step - 1] : kOne);
})

// Works out the traits of a player for this moment (speed, damage, weapons and so on). They begin with the usual ones; then the kind of
// game, the map, what they have picked up and so on change them.
//   In:  r3 the player
H3_REPLACE_INT(82266F10, player_work_out_traits, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t game = TlsSlot(ctx, kGame);
    if (Load32(game + 16) != 2 || Load8(game + 20) == simulation::kClient)
        return player;
    const uint32_t mode = Call(ctx, base, multiplayer_engine_get);
    if (mode == 0 || Load32(game + 16) != 2)
        return mode;
    // The usual traits, and what the kind of game changes, in two steps
    const uint32_t traits = frame.Address(0);
    Call(ctx, base, player_traits_set_defaults, traits);
    CallMethod(ctx, base, EngineOfMatch(ctx), 108, player, traits);
    CallMethod(ctx, base, EngineOfMatch(ctx), 112, player, traits);
    // What the round and the player's own state change
    Call(ctx, base, player_get_power_up_traits, player, traits);
    Call(ctx, base, player_add_respawn_traits, player, traits);
    return Call(ctx, base, player_change_traits, player, traits);
})

// Adds the traits that a player has for a short time after they came back to life, if the rules give them some.
//   In:  r3 the player
//        r4 traits: the traits to change
//   Out: r3 = the traits, or what the copying leaves
// (name unconfirmed)
H3_REPLACE_INT(822671C8, player_add_respawn_traits, {
    const uint32_t player = ctx.r3.u32, traits = ctx.r4.u32;
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        const uint32_t rules = RulesOfMatch(ctx);
        // For how long, by the rules
        if (int32_t(uint32_t(Load8(rules + 271))) <= 0)
            return traits;
    }
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
    // Is their time over?
    if (Short(playerData + 684) <= 0)
        return traits;
    if (Load8(playerData + 686) != 0)
        return traits;
    if ((Load32(playerData + 4) & 8) != 0)
        return traits;
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return traits;
    const uint32_t rulesAgain = RulesOfMatch(ctx);
    return Call(ctx, base, player_traits_copy, traits, rulesAgain + 272, 0u);
})
