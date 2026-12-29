// Functions that check, copy, send and receive the rules of each kind of multiplayer game: what a player can do, points, times. Numbers
// outside of the allowed range are replaced by the usual ones.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_matches.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches

H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E9518, stored_file_head_write);
H3_GAME_FUNCTION(821E97E0, bitstream_read_stored_head);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(8224FCE0, multiplayer_weapon_selection_find);
H3_GAME_FUNCTION(82263118, damage_part_add_parts_below);
H3_GAME_FUNCTION(82264C58, map_variant_set_weapon_set);
H3_GAME_FUNCTION(82264CD0, map_variant_set_vehicle_set);
H3_GAME_FUNCTION(82264D40, game_settings_set_usual);
H3_GAME_FUNCTION(82264E28, game_settings_write);
H3_GAME_FUNCTION(82265048, game_settings_read);
H3_GAME_FUNCTION(822655F0, game_settings_copy);
H3_GAME_FUNCTION(82265748, rules_read_general_part);
H3_GAME_FUNCTION(82265A98, vitality_traits_copy);
H3_GAME_FUNCTION(82265BC8, vitality_traits_write);
H3_GAME_FUNCTION(82265C30, vitality_traits_read);
H3_GAME_FUNCTION(82265ED8, weapon_traits_copy);
H3_GAME_FUNCTION(82266038, weapon_traits_from_set);
H3_GAME_FUNCTION(82266110, weapon_traits_write);
H3_GAME_FUNCTION(82266198, weapon_traits_read);
H3_GAME_FUNCTION(82266410, weapon_traits_set_first_weapon);
H3_GAME_FUNCTION(822664D8, weapon_traits_set_second_weapon);
H3_GAME_FUNCTION(82266558, movement_traits_copy);
H3_GAME_FUNCTION(82266610, movement_traits_read);
H3_GAME_FUNCTION(82266698, appearance_traits_copy);
H3_GAME_FUNCTION(82266780, appearance_traits_read);
H3_GAME_FUNCTION(82266828, sensor_traits_copy);
H3_GAME_FUNCTION(822668A0, sensor_traits_read);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82266B48, player_traits_from_set);
H3_GAME_FUNCTION(82266DF0, player_traits_write);
H3_GAME_FUNCTION(82266EA8, player_traits_read);
H3_GAME_FUNCTION(82267A58, slayer_rules_copy_valid);
H3_GAME_FUNCTION(822685A8, oddball_rules_copy_valid);
H3_GAME_FUNCTION(82268DF8, ctf_rules_copy_valid);
H3_GAME_FUNCTION(822696B8, infection_rules_copy_valid);
H3_GAME_FUNCTION(8226A000, king_rules_copy_valid);
H3_GAME_FUNCTION(8226A820, territories_rules_copy_valid);
H3_GAME_FUNCTION(822BC148, game_engine_settings_find);
H3_GAME_FUNCTION(822E08B8, multiplayer_globals_get_universal);
H3_GAME_FUNCTION(822E0BF0, multiplayer_weapon_set_find);
H3_GAME_FUNCTION(822E0D18, multiplayer_vehicle_set_find);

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
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
}

// Adds up which regions and marks belong to a part of a thing that can be damaged, together with all parts below it.
//   In:  r3 tag: the tag of the model
//        r4 part: the number of the part
//        r5 out: two groups of 32 marks; the new ones are added
//   Out: r3 = what the last step leaves
// (name unconfirmed)
H3_REPLACE_INT(82263118, damage_part_add_parts_below, {
    const uint32_t tag = ctx.r3.u32, part = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // +112 of the model's tag: the parts that can be damaged, 24 bytes each {.., +8 how many parts below, +12 where they are}
    const uint32_t thisPart = Load32(TagData(tag) + 116) + part * 24;
    uint32_t leftover = tag;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(thisPart + 8)); ++i)
    {
        // 20 bytes for each part below {+0 its number, .., +12 and +16 two groups of 32 marks}
        const uint32_t below = Load32(thisPart + 12) + i * 20, belowPart = Load32(below);
        // First the parts below that one
        if (belowPart != kNone)
            leftover = Call(ctx, base, damage_part_add_parts_below, tag, belowPart, out);
        Store32(out, Load32(out) | Load32(below + 12));
        Store32(out + 4, Load32(out + 4) | Load32(below + 16));
    }
    return leftover;
})

// Takes a piece of the game state for the table of lists of objects, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82263E38, object_list_headers_take_state, {
    constexpr uint32_t kGameStateConnectObjectListHeader = 0x82263C48;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kObjectLists, kGameStateConnectObjectListHeader);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82263ED8, object_list_headers_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kObjectLists + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of entries in lists of objects, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82263EF8, object_list_references_take_state, {
    constexpr uint32_t kGameStateConnectListObjectReference = 0x82263C60;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kObjectListEntries, kGameStateConnectListObjectReference);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82263F98, object_list_references_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kObjectListEntries + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Fills in the general rules from a set in a tag: teams, how long a round is, how many rounds, when it ends early.
//   In:  r3 out: gets the rules
//        r4 the set
// (name unconfirmed)
H3_REPLACE_INT(82263FB8, game_general_settings_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    // Bit 1: teams play against each other
    const uint32_t flagsWithTeams = (Load32(set) & 1) != 0 ? uint32_t(Load8(out)) | 1 : uint32_t(Load8(out)) & ~1u;
    Store8(out, flagsWithTeams);
    // What begins anew after a round: 0 nothing, 1 the players (bit 2), 2 everything (bits 2 and 4)
    const uint32_t roundReset = Load8(set + 7);
    const uint32_t playersBeginAnew = Signed8(roundReset) == 1 || Signed8(roundReset) == 2 ? 1u : 0u;
    const uint32_t flagsWithPlayers = True(playersBeginAnew) ? uint32_t(Load8(out)) | 2 : uint32_t(Load8(out)) & 0xFD;
    Store8(out, flagsWithPlayers);
    const uint32_t flagsWithAll = Load8(set + 7) == 2 ? uint32_t(Load8(out)) | 4 : uint32_t(Load8(out)) & 0xFB;
    Store8(out, flagsWithAll);
    // At most 60 minutes for a round (else 8), 10 rounds (else 1), and 5 won rounds that end the game early (else 2)
    const uint32_t minutesGiven = Load8(set + 4);
    const uint32_t minutes = minutesGiven > 60 ? 8 : minutesGiven;
    Store8(out + 1, minutes);
    const uint32_t roundsGiven = Load8(set + 5);
    const uint32_t rounds = roundsGiven > 10 ? 1 : roundsGiven;
    Store8(out + 2, rounds);
    const uint32_t earlyWinsGiven = Load8(set + 6);
    const uint32_t earlyWins = earlyWinsGiven > 5 ? 2 : earlyWinsGiven;
    Store8(out + 3, earlyWins);
    return ctx.r3.u32;
})

// Fills in the rules for coming back to life from a set in a tag: marks, lives, times.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82264280, game_respawn_settings_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Coming back: 1 the time goes on from the last life, 2 with someone of the same team, 4 at the place of death, 8 at once
    // when
    // somebody is killed
    const uint32_t flagsWithTime = (uint32_t(Load16(set)) & 1) != 0 ? uint32_t(Load8(out)) | 1 : uint32_t(Load8(out)) & ~1u;
    Store8(out, flagsWithTime);
    const uint32_t flagsWithFriend = ((uint32_t(Load16(set)) >> 1) & 1) != 0 ? uint32_t(Load8(out)) | 2 : uint32_t(Load8(out)) & 0xFD;
    Store8(out, flagsWithFriend);
    const uint32_t flagsWithPlace = ((uint32_t(Load16(set)) >> 2) & 1) != 0 ? uint32_t(Load8(out)) | 4 : uint32_t(Load8(out)) & 0xFB;
    Store8(out, flagsWithPlace);
    const uint32_t flagsWithKill = ((uint32_t(Load16(set)) >> 3) & 1) != 0 ? uint32_t(Load8(out)) | 8 : uint32_t(Load8(out)) & 0xF7;
    Store8(out, flagsWithKill);
    // Lives in a round, of each player and of the whole team; 0 means that there is no limit
    const uint32_t lives = Load8(set + 2);
    if (lives <= 50)
        Store8(out + 1, lives);
    else
        Store8(out + 1, 0);
    const uint32_t teamLives = Load8(set + 3);
    if (teamLives <= 100)
        Store8(out + 2, teamLives);
    else
        Store8(out + 2, 0);
    // Seconds until a player comes back, and how many more after killing themself or one of their own team
    const uint32_t comeBackTime = Load8(set + 4);
    if (comeBackTime <= 240)
        Store8(out + 3, comeBackTime);
    else
        Store8(out + 3, 5);
    const uint32_t suicideTime = Load8(set + 5);
    if (suicideTime <= 240)
        Store8(out + 4, suicideTime);
    else
        Store8(out + 4, 5);
    const uint32_t betrayalTime = Load8(set + 6);
    if (betrayalTime <= 240)
        Store8(out + 5, betrayalTime);
    else
        Store8(out + 5, 5);
    // How many seconds more after each death
    const uint32_t growingTime = Load8(set + 7);
    if (growingTime <= 15)
        Store8(out + 6, growingTime);
    else
        Store8(out + 6, 0);
    // How long the abilities after coming back last, and which these are
    const uint32_t abilitiesTime = Load8(set + 12);
    if (abilitiesTime <= 60)
        Store8(out + 7, abilitiesTime);
    else
        Store8(out + 7, 5);
    const uint32_t playerSet = Call(ctx, base, game_engine_settings_find, Load32(set + 8));
    return Call(ctx, base, player_traits_from_set, out + 8, playerSet);
})

// Fills in the rules for teams from a set in a tag: who may change the team, who may hurt friends, who hears whom.
//   In:  r3 out: gets the rules
//        r4 the set
// (name unconfirmed)
H3_REPLACE_INT(82264500, game_social_settings_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    // Bits 3 to 7 of the set are bits 0 to 4 of the rules: 1 players of the same team can hurt each other, 2 traitors can be sent away, 4 all can
    // hear each other when they are near, 8 all can always hear each other, 16 the dead can be heard
    for (uint32_t i = 0; i < 5; ++i)
    {
        const uint32_t bit = 1u << i, flags = Load16(out);
        Store16(out, (Load32(set) >> (3 + i) & 1) != 0 ? flags | bit : flags & ~bit);
    }
    // May players change the team: 0 no, 1 yes, 2 only when it makes the teams more even
    const uint32_t setFlags = Load32(set);
    Store16(out + 2, (setFlags & 4) != 0 ? 2 : setFlags >> 1 & 1);
    return out;
})

// Fills in the rules for the things on the map from a set in a tag: grenades, weapons, vehicles, and the red, blue and yellow gifts with
// their times.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82264A40, game_map_settings_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Bit 0: the map has grenades, bit 1: vehicles can't be destroyed
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t bit = 1u << i, flags = Load32(out);
        Store32(out, (Load32(set) >> i & 1) != 0 ? flags | bit : flags & ~bit);
    }
    const auto TraitsFromSet = [&](uint32_t at, uint32_t nameAt) {
        const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + nameAt));
        return Call(ctx, base, player_traits_from_set, out + at, traitSet);
    };
    // The abilities of all players
    TraitsFromSet(4, 4);
    // Which weapons and vehicles the map has
    const uint32_t weaponSet = Call(ctx, base, multiplayer_weapon_set_find, Load32(set + 8));
    Call(ctx, base, map_variant_set_weapon_set, out, weaponSet);
    const uint32_t vehicleSet = Call(ctx, base, multiplayer_vehicle_set_find, Load32(set + 12));
    Call(ctx, base, map_variant_set_vehicle_set, out, vehicleSet);
    // The abilities with the red, the blue and the yellow power-up
    TraitsFromSet(36, 16);
    TraitsFromSet(64, 20);
    const uint32_t left = TraitsFromSet(92, 24);
    // How many seconds these last: at most 120
    const auto KeepTime = [](uint32_t seconds, uint32_t usual) { return seconds > 120 ? usual : seconds; };
    Store8(out + 120, KeepTime(Load8(set + 28), 5));
    Store8(out + 121, KeepTime(Load8(set + 29), 30));
    Store8(out + 122, KeepTime(Load8(set + 30), 30));
    Store8(out + 123, 0);
    return left;
})

// Gives the name of the set of weapons that the rules choose for the map.
//   In:  r3 mapSettings: the rules for the things on the map
//   Out: r3 = the name
// (name unconfirmed)
H3_REPLACE_INT(82264BC0, map_weapon_set_name, {
    const uint32_t mapSettings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t which = SignedShort(mapSettings + 32);
    // "As the map has it"
    if (which == 0xFFFFFFFE)
        return matches::kRandom;
    const uint32_t globals = Call(ctx, base, multiplayer_globals_get_universal);
    // +136 the sets of weapons, 16 bytes each, that begin with the name
    if (globals == 0 || int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(globals + 140)))
        return 1;
    const uint32_t sets = Load32(globals + 144);
    const uint32_t offset = which << 4;
    const uint32_t entry = offset + sets;
    if (entry != 0)
        return Load32(entry);
    return 1;
})

// Writes the rules that all kinds of games have into a message, each number with as few bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = the message
H3_REPLACE_INT(82264E28, game_settings_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, stored_file_head_write, rules + 8, stream);
    // Write it into the message, each number with as many bits as it needs
    // Are they the game's own rules, unchanged? Do teams play, and what begins anew after a round
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(rules + 424)) & 1);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 256)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 256)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 256)) >> 2) & 1);
    // How many minutes a round has, how many rounds, and how many won ones end the game early
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 257)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 258)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 259)), 4u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 260)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 260)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 260)) >> 2) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 260)) >> 3) & 1);
    // Coming back: lives, times, and the abilities after it
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 261)), 6u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 262)), 7u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 263)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 264)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 265)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 266)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 267)), 6u);
    Call(ctx, base, player_traits_write, rules + 268, stream);
    // May others watch? Always no. Then: who may change the team, who can be hurt, and who hears whom
    Call(ctx, base, bitstream_write_bool, stream, 0u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 298), 2u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(rules + 296)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 296)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 296)) >> 2) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 296)) >> 3) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 296)) >> 4) & 1);
    // The things on the map
    Call(ctx, base, bitstream_write_bool, stream, Load32(rules + 300) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(rules + 300) >> 1) & 1);
    Call(ctx, base, player_traits_write, rules + 304, stream);
    // The set of weapons and the set of vehicles
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(uint8_t(uint32_t(Load16(rules + 332)))), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(uint8_t(uint32_t(Load16(rules + 334)))), 8u);
    // What the red, the blue and the yellow power-up give, and how long
    Call(ctx, base, player_traits_write, rules + 336, stream);
    Call(ctx, base, player_traits_write, rules + 364, stream);
    Call(ctx, base, player_traits_write, rules + 392, stream);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 420)), 7u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 421)), 7u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 422)), 7u);
    // How the points of a team are counted
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 426), 3u);
    return stream;
})

// Reads the rules that all kinds of games have from a message; numbers that are too large are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82265048, game_settings_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Change = [](uint32_t flags, uint32_t bit, bool isSet) { return isSet ? flags | bit : flags & ~bit; };
    const auto ReadBool = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    // One bit of the message sets or clears one bit of the rules, in one, two or four bytes
    const auto ReadBit8 = [&](uint32_t at, uint32_t bit) {
        const bool isSet = ReadBool();
        Store8(rules + at, Change(Load8(rules + at), bit, isSet));
    };
    const auto ReadBit16 = [&](uint32_t at, uint32_t bit) {
        const bool isSet = ReadBool();
        Store16(rules + at, Change(Load16(rules + at), bit, isSet));
    };
    const auto ReadBit32 = [&](uint32_t at, uint32_t bit) {
        const bool isSet = ReadBool();
        Store32(rules + at, Change(Load32(rules + at), bit, isSet));
    };
    // A number from the message; the usual one if it is too large
    const auto ReadNumber = [&](uint32_t at, uint32_t bits, uint32_t most, uint32_t usual) {
        const uint32_t number = Call(ctx, base, bitstream_read_bits, stream, bits) & 0xFF;
        Store8(rules + at, number > most ? usual : number);
    };
    // A number of 8 bits that may be below 0
    const auto ReadSigned = [&] {
        const uint32_t number = Call(ctx, base, bitstream_read_bits, stream, 8u);
        return Signed16((number & 0x80) != 0 ? number | 0xFFFFFF00 : number);
    };

    // Begin with the usual settings
    CallMethod(ctx, base, rules, 8);
    // The name and the description
    Call(ctx, base, bitstream_read_stored_head, rules + 8, stream);
    // Are they the game's own rules, unchanged?
    ReadBit16(424, 1);
    // 1: teams play against each other. What begins anew after a round: 2 the players, 4 everything
    ReadBit8(256, 1);
    ReadBit8(256, 2);
    ReadBit8(256, 4);
    // How many minutes a round has, how many rounds there are, and how many won rounds end the game early
    ReadNumber(257, 8, 60, 8);
    ReadNumber(258, 4, 10, 1);
    ReadNumber(259, 4, 5, 2);
    // Coming back to life: 1 the time goes on from the last life, 2 with someone of the same team, 4 at the place of death, 8 at once when
    // somebody is killed
    ReadBit8(260, 1);
    ReadBit8(260, 2);
    ReadBit8(260, 4);
    ReadBit8(260, 8);
    // How many lives a player has in a round, and the whole team
    ReadNumber(261, 6, 50, 0);
    ReadNumber(262, 7, 100, 0);
    // Seconds until a player comes back, how many more after killing themself or one of their own team, and more after each death
    ReadNumber(263, 8, 240, 5);
    ReadNumber(264, 8, 240, 5);
    ReadNumber(265, 8, 240, 5);
    ReadNumber(266, 4, 15, 0);
    // How long the abilities after coming back last, and what they are
    ReadNumber(267, 6, 60, 5);
    Call(ctx, base, player_traits_read, rules + 268, stream);
    // May others watch? The answer isn't used
    Call(ctx, base, bitstream_read_bool, stream);
    // Who may change the team: 0 nobody, 1 all, 2 only when it makes the teams more even
    const uint32_t teamChange = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (teamChange <= 2)
        Store16(rules + 298, teamChange);
    // 1 players of the same team can be hurt, 2 traitors can be sent away. Whom one hears: 4 all who are near, 8 all, 16 the dead
    for (uint32_t bit = 1; bit <= 16; bit <<= 1)
        ReadBit16(296, bit);
    // The map: 1 it has grenades, 2 its vehicles can't be destroyed
    const uint32_t mapSettings = rules + 300;
    ReadBit32(300, 1);
    ReadBit32(300, 2);
    // The abilities of all players
    Call(ctx, base, player_traits_read, rules + 304, stream);
    // The set of weapons and the set of vehicles
    Call(ctx, base, map_variant_set_weapon_set, mapSettings, ReadSigned());
    Call(ctx, base, map_variant_set_vehicle_set, mapSettings, ReadSigned());
    // What the red, the blue and the yellow power-up give, and for how many seconds
    Call(ctx, base, player_traits_read, rules + 336, stream);
    Call(ctx, base, player_traits_read, rules + 364, stream);
    Call(ctx, base, player_traits_read, rules + 392, stream);
    ReadNumber(420, 7, 120, 5);
    ReadNumber(421, 7, 120, 30);
    ReadNumber(422, 7, 120, 30);
    // How the points of a team are counted: 0 all together, 1 the lowest, 2 the highest of its players, 3 of the team itself
    const uint32_t countingKind = Call(ctx, base, bitstream_read_bits, stream, 3u);
    Store16(rules + 426, countingKind > 3 ? 0 : countingKind);
    return countingKind;
})

// Gives 0: these rules are not of the wished kind.
//   In:  r5 out: gets 0
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822655E0, game_settings_give_nothing, {
    const uint32_t out = ctx.r5.u32;
    Store32(out, 0);
    return 0;
})

// Writes into a message how much a player can take: health and shield.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(82265BC8, vitality_traits_write, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 1)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 2)), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 3)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 4)), 3u);
    return stream;
})

// Reads from a message how much a player can take: health and shield.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82265C30, vitality_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // How much damage they take (see vitality_traits_damage_factor). In all of these 0 means "unchanged", also for numbers that
    // aren't allowed
    const uint32_t damageTaken = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (damageTaken <= 12)
        Store8(traits, damageTaken);
    else
        Store8(traits, 0);
    // Read it from the message, each number with as many bits as it was written with
    // How fast the shield comes back: 1 to 9 for -25, -10, -5, 0, 50, 90, 100, 110 and 200 percent
    const uint32_t shieldReturn = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (shieldReturn <= 9)
        Store8(traits + 1, shieldReturn);
    else
        Store8(traits + 1, 0);
    // Damage that they do heals them: 1 to 5 for 0, 10, 25, 50 and 100 percent of it
    const uint32_t healing = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (healing <= 5)
        Store8(traits + 2, healing);
    else
        Store8(traits + 2, 0);
    // Shots in the head: 1 do no more than others, 2 do
    const uint32_t headshots = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (headshots <= 2)
        Store8(traits + 3, headshots);
    else
        Store8(traits + 3, 0);
    // How strong the shield is: 1 to 5 for none, the usual one, and 2, 3 and 4 times that
    const uint32_t shieldStrength = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (shieldStrength > 5)
    {
        Store8(traits + 4, 0);
        return shieldStrength;
    }
    Store8(traits + 4, shieldStrength);
    return shieldStrength;
})

// Gives the number that belongs to the setting for how much damage a player bears: from a tenth of the usual to 1000 times as much.
//   In:  r3 traits: what a player can do
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_DOUBLE(82265CF8, vitality_traits_damage_factor, {
    constexpr uint32_t k110Percent = 0x820224F4, k1000Percent = 0x82022850, k10Percent = 0x82022DBC, k500Percent = 0x82024264,
        k300Percent = 0x820242D4,
        k200Percent = 0x820242D8, k150Percent = 0x82026484, k90Percent = 0x820265BC, k2000Percent = 0x82032900, kInvulnerable = 0x820336F0;
    const uint32_t traits = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t setting = Load8(traits);
    const uint32_t index = setting - 1;
    // 0 means "unchanged", and that is 100 percent
    if (index <= 11)
    {
        // 1 to 3: a tenth, half or nine tenths
        if (index == 0)
            return Real(k10Percent);
        if (index == 1)
            return Real(kHalf);
        if (index == 2)
            return Real(k90Percent);
        // 4 is 100 percent, and from 5 on it is 110, 150, 200, 300, 500, 1000 and 2000
        if (index != 3)
        {
            if (index == 4)
                return Real(k110Percent);
            if (index == 5)
                return Real(k150Percent);
            if (index == 6)
                return Real(k200Percent);
            if (index == 7)
                return Real(k300Percent);
            if (index == 8)
                return Real(k500Percent);
            if (index == 9)
                return Real(k1000Percent);
            if (index == 10)
                return Real(k2000Percent);
            // 12: nothing hurts them, in practice
            return Real(kInvulnerable);
        }
    }
    return Real(kOne);
})

// Fills in with which weapons and grenades a player begins from a set in a tag.
//   In:  r3 out: gets the settings
//        r4 the set
// (name unconfirmed)
H3_REPLACE_INT(82266038, weapon_traits_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // How much damage they do: 1 to 12 for 0, 25, 50, 75, 90, 100, 110, 125, 150, 200 and 300 percent, and deadly.
    // In all of these 0 means "unchanged", also for numbers that aren't allowed
    const uint32_t damageDone = Load8(set);
    if (damageDone <= 12)
        Store8(out + 4, damageDone);
    else
        Store8(out + 4, 0);
    // The two weapons that they begin with, by name
    const uint32_t firstWeapon = Call(ctx, base, multiplayer_weapon_selection_find, Load32(set + 4));
    Call(ctx, base, weapon_traits_set_first_weapon, out, Signed8(firstWeapon), 1u);
    const uint32_t secondWeapon = Call(ctx, base, multiplayer_weapon_selection_find, Load32(set + 8));
    Call(ctx, base, weapon_traits_set_second_weapon, out, Signed8(secondWeapon), 1u);
    // Grenades at the beginning: 1 as the map has it, 2 none
    const uint32_t grenades = SignedShort(set + 12);
    if (grenades <= 2)
        Store16(out, grenades);
    else
        Store16(out, 0);
    // Ammunition: 1 it runs out, 2 it never does
    const uint32_t ammunition = Load8(set + 3);
    if (ammunition <= 2)
        Store8(out + 6, ammunition);
    else
        Store8(out + 6, 0);
    // Do used grenades come back: 1 yes, 2 no
    const uint32_t grenadesReturn = Load8(set + 1);
    if (grenadesReturn <= 2)
        Store8(out + 5, grenadesReturn);
    else
        Store8(out + 5, 0);
    // May they pick up weapons: 1 yes, 2 no
    const uint32_t pickup = Load8(set + 2);
    if (pickup > 2)
    {
        Store8(out + 7, 0);
        return out;
    }
    Store8(out + 7, pickup);
    return out;
})

// Writes into a message what a player can do with weapons, and with which ones they begin.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = the message
// (name unconfirmed)
H3_REPLACE_INT(82266110, weapon_traits_write, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // How much damage they do
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 4)), 4u);
    // The two weapons, then grenades, ammunition, whether grenades come back, and picking up weapons
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 2)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 3)), 8u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(traits), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 6)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 5)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 7)), 2u);
    return stream;
})

// Reads with which weapons and grenades a player begins from a message.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82266198, weapon_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // How much damage they do (see weapon_traits_from_set for all of these)
    const uint32_t damageDone = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (damageDone <= 12)
        Store8(traits + 4, damageDone);
    else
        Store8(traits + 4, 0);
    // Read it from the message, each number with as many bits as it was written with
    // The two weapons that they begin with, 8 bits with a sign: -1 what the map gives, -2 "unchanged"
    const uint32_t firstWeaponSent = Call(ctx, base, bitstream_read_bits, stream, 8u);
    const uint32_t firstWeapon = (firstWeaponSent & 0x80) != 0 ? firstWeaponSent | 0xFFFFFF00 : firstWeaponSent;
    Call(ctx, base, weapon_traits_set_first_weapon, traits, Signed8(firstWeapon), 1u);
    const uint32_t secondWeaponSent = Call(ctx, base, bitstream_read_bits, stream, 8u);
    const uint32_t secondWeapon = (secondWeaponSent & 0x80) != 0 ? secondWeaponSent | 0xFFFFFF00 : secondWeaponSent;
    Call(ctx, base, weapon_traits_set_second_weapon, traits, Signed8(secondWeapon), 1u);
    // How many grenades they begin with, and if they run out of ammunition
    const uint32_t grenades = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (grenades <= 2)
        Store16(traits, grenades);
    else
        Store16(traits, 0);
    const uint32_t ammunition = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (ammunition <= 2)
        Store8(traits + 6, ammunition);
    else
        Store8(traits + 6, 0);
    // Do used grenades come back, and may they pick up weapons
    const uint32_t grenadesReturn = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (grenadesReturn <= 2)
        Store8(traits + 5, grenadesReturn);
    else
        Store8(traits + 5, 0);
    const uint32_t pickup = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (pickup > 2)
    {
        Store8(traits + 7, 0);
        return pickup;
    }
    Store8(traits + 7, pickup);
    return pickup;
})

// Sets the first weapon that a player begins with, by its name.
//   In:  r3 traits: what a player can do
//        r4 the name
// (name unconfirmed)
H3_REPLACE_INT(822663C8, weapon_traits_set_first_weapon_by_name, {
    const uint32_t traits = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t index = Call(ctx, base, multiplayer_weapon_selection_find, name);
    Call(ctx, base, weapon_traits_set_first_weapon, traits, Signed8(index), 1u);
    return traits;
})

// Sets the second weapon that a player begins with, by its name.
//   In:  r3 traits: what a player can do
//        r4 the name
// (name unconfirmed)
H3_REPLACE_INT(82266490, weapon_traits_set_second_weapon_by_name, {
    const uint32_t traits = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t index = Call(ctx, base, multiplayer_weapon_selection_find, name);
    Call(ctx, base, weapon_traits_set_second_weapon, traits, Signed8(index), 1u);
    return traits;
})

// Reads from a message how a player moves.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82266610, movement_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The speed: 1 to 10 for 25, 50, 75, 90, 100, 110, 125, 150, 200 and 300 percent
    const uint32_t speed = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (speed <= 10)
    {
        Store8(traits, speed);
        // How heavy they are: 1 to 5 for 50, 75, 100, 150 and 200 percent
        const uint32_t weight = Call(ctx, base, bitstream_read_bits, stream, 3u);
        if (weight <= 5)
        {
            Store8(traits + 1, weight);
            // Vehicles: 1 none, 2 only as a passenger, 3 every seat
            const uint32_t vehicles = Call(ctx, base, bitstream_read_bits, stream, 2u);
            if (vehicles <= 3)
            {
                Store8(traits + 2, vehicles);
                return vehicles;
            }
            Store8(traits + 2, 0);
            return vehicles;
        }
        // A number that doesn't exist becomes 0, "as usual"; the next ones are read all the same
        Store8(traits + 1, 0);
        const uint32_t vehiclesToo = Call(ctx, base, bitstream_read_bits, stream, 2u);
        if (vehiclesToo <= 3)
        {
            Store8(traits + 2, vehiclesToo);
            return vehiclesToo;
        }
        Store8(traits + 2, 0);
        return vehiclesToo;
    }
    Store8(traits, 0);
    const uint32_t weightToo = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (weightToo <= 5)
    {
        Store8(traits + 1, weightToo);
        const uint32_t vehicles = Call(ctx, base, bitstream_read_bits, stream, 2u);
        if (vehicles <= 3)
        {
            Store8(traits + 2, vehicles);
            return vehicles;
        }
        Store8(traits + 2, 0);
        return vehicles;
    }
    Store8(traits + 1, 0);
    const uint32_t vehicles = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (vehicles <= 3)
    {
        Store8(traits + 2, vehicles);
        return vehicles;
    }
    Store8(traits + 2, 0);
    return vehicles;
})

// Reads from a message how others see a player.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82266780, appearance_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // How invisible they are: 1 not, 2 a little, 3 well, 4 altogether
    const uint32_t invisible = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (invisible <= 4)
        Store8(traits, invisible);
    else
        Store8(traits, 0);
    // Read it from the message, each number with as many bits as it was written with
    // Who sees the mark over their head: 1 nobody, 2 friends, 3 all
    const uint32_t headMark = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (headMark <= 3)
        Store8(traits + 1, headMark);
    else
        Store8(traits + 1, 0);
    // Which glow they have: 1 none, 2 in the color of the team, 3 black, 4 white
    const uint32_t glow = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (glow <= 4)
        Store8(traits + 2, glow);
    else
        Store8(traits + 2, 0);
    // Which color they get: 1 their own, 2 to 9 that of a team, 10 to 13 four more
    const uint32_t color = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (color > 13)
    {
        Store8(traits + 3, 0);
        return color;
    }
    Store8(traits + 3, color);
    return color;
})

// Reads from a message what the motion sensor shows a player.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822668A0, sensor_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Which things it shows: 1 nothing, 2 friends that move, 3 all that move, 4 all characters and vehicles that move
    const uint32_t shows = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (shows <= 4)
    {
        Store16(traits, shows);
        // Read it from the message, each number with as many bits as it was written with
        // How far it reaches: 1 to 7 for 10, 15, 25, 50, 75, 100 and 150 meters
        const uint32_t reach = Call(ctx, base, bitstream_read_bits, stream, 3u);
        if (reach <= 7)
        {
            Store16(traits + 2, reach);
            return reach;
        }
        Store16(traits + 2, 0);
        return reach;
    }
    Store16(traits, 0);
    const uint32_t reachToo = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (reachToo <= 7)
    {
        Store16(traits + 2, reachToo);
        return reachToo;
    }
    Store16(traits + 2, 0);
    return reachToo;
})

// Fills in what a player can do from a set in a tag. The set has five parts; one that is missing means "as usual".
//   In:  r3 out: gets the settings
//        r4 the set, or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82266B48, player_traits_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    constexpr uint32_t kVitality = 4, kWeapons = 16, kMovement = 28, kAppearance = 40, kSensor = 52;                     // in the set
    constexpr uint32_t kWeaponsOut = 8, kMovementOut = 16, kAppearanceOut = 20, kSensorOut = 24, kUnchanged = uint32_t(-2);  // in the settings
    GuestFrame frame(ctx, base, 48);
    // Each part is a block of the tag {how many entries, +4 the entries}, which has one entry or none. What the numbers of all five parts mean is
    // described in game_options_writers.cpp. A number that isn't allowed becomes 0, "unchanged"
    const uint32_t part = frame.Address(0);
    uint32_t answer = out;
    const auto Has = [&](uint32_t block) { return set != 0 && Load32(set + block) == 1; };
    const auto Allowed = [](uint32_t value, uint32_t most) { return value <= most ? value : 0; };
    // Health and shield. (The last three bytes have no meaning)
    if (Has(kVitality))
    {
        const uint32_t given = Load32(set + kVitality + 4);
        Store8(part, Allowed(Load8(given), 12));         // how much damage they take
        Store8(part + 1, Allowed(Load8(given + 2), 9));  // how fast the shield comes back
        Store8(part + 2, Allowed(Load8(given + 4), 5));  // do they heal by hurting others?
        Store8(part + 3, Allowed(Load8(given + 3), 2));  // does a shot into the head kill at once?
        Store8(part + 4, Allowed(Load8(given + 1), 5));  // how strong the shield is
        SetToZero(part + 5, 3);
        Call(ctx, base, vitality_traits_copy, out, part, 1u);
    }
    else
    {
        SetToZero(out, 8);
    }
    // The weapons that they begin with, and how much damage they do
    if (Has(kWeapons))
    {
        Call(ctx, base, weapon_traits_from_set, part, Load32(set + kWeapons + 4));
        answer = out + kWeaponsOut;
        Call(ctx, base, weapon_traits_copy, answer, part, 1u);
    }
    else
    {
        SetToZero(out + kWeaponsOut, 8);
        Store8(out + kWeaponsOut + 2, kUnchanged);
        Store8(out + kWeaponsOut + 3, kUnchanged);
    }
    // How they move: speed, weight, and which seats of vehicles they may take
    if (Has(kMovement))
    {
        const uint32_t given = Load32(set + kMovement + 4);
        Store8(part, Allowed(Load8(given), 10));
        Store8(part + 1, Allowed(Load8(given + 1), 5));
        Store8(part + 2, Allowed(Load8(given + 2), 3));
        Store8(part + 3, 0);
        answer = out + kMovementOut;
        Call(ctx, base, movement_traits_copy, answer, part, 1u);
    }
    else
    {
        SetToZero(out + kMovementOut, 4);
    }
    // How others see them: how invisible they are, the mark over their head, the glow and the color
    if (Has(kAppearance))
    {
        const uint32_t given = Load32(set + kAppearance + 4);
        Store8(part, Allowed(Load8(given), 4));
        Store8(part + 1, Allowed(Load8(given + 1), 3));
        Store8(part + 2, Allowed(Load8(given + 2), 4));
        Store8(part + 3, Allowed(Load8(given + 3), 13));
        answer = out + kAppearanceOut;
        Call(ctx, base, appearance_traits_copy, answer, part, 1u);
    }
    else
    {
        SetToZero(out + kAppearanceOut, 4);
    }
    // What the motion sensor shows, and how far it reaches
    if (Has(kSensor))
    {
        const uint32_t given = Load32(set + kSensor + 4);
        Store16(part, Allowed(Load32(given), 4));
        Store16(part + 2, Allowed(Load32(given + 4), 7));
        answer = out + kSensorOut;
        Call(ctx, base, sensor_traits_copy, answer, part, 1u);
    }
    else
    {
        SetToZero(out + kSensorOut, 4);
    }
    return answer;
})

// Writes what a player can do into a message.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = the message
H3_REPLACE_INT(82266DF0, player_traits_write, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, vitality_traits_write, traits, stream);
    Call(ctx, base, weapon_traits_write, traits + 8, stream);
    // How they move: speed, weight, seats of vehicles
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 16)), 4u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 17)), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 18)), 2u);
    // How others see them, and what the motion sensor shows
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 20)), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 21)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 22)), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(traits + 23)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(traits + 24)), 3u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(traits + 26)), 3u);
    return stream;
})

// Reads what a player can do from a message: health and shield, weapons, movement, how others see them, and the motion sensor.
//   In:  r3 traits: what a player can do
//        r4 stream: the message
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82266EA8, player_traits_read, {
    const uint32_t traits = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, vitality_traits_read, traits, stream);
    // 8 bytes for each of the first two groups, 4 for each of the others
    Call(ctx, base, weapon_traits_read, traits + 8, stream);
    Call(ctx, base, movement_traits_read, traits + 16, stream);
    Call(ctx, base, appearance_traits_read, traits + 20, stream);
    return Call(ctx, base, sensor_traits_read, traits + 24, stream);
})

// Does nothing.
H3_REPLACE_INT(82267294, do_nothing_82267294, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82267480, do_nothing_82267480, {
    return ctx.r3.u32;
})

// Sets the rules of Slayer (points for kills) to the usual ones: 25 points, 1 for each kill, -1 for killing a friend or oneself.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82267920, slayer_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t done = Call(ctx, base, game_settings_set_usual, rules);
    // Points for a kill, for help, for one's own death (-1 for a suicide or a betrayal), and 25 to win
    Store8(rules + 436, 0);
    Store8(rules + 438, kNone);
    Store8(rules + 439, kNone);
    Store16(rules + 432, 25);
    Store16(rules + 434, 1);
    Store8(rules + 437, 0);
    // No extra points
    Store8(rules + 440, 0);
    Store8(rules + 441, 0);
    Store8(rules + 442, 0);
    Store8(rules + 443, 0);
    Store8(rules + 444, 0);
    Store8(rules + 445, 0);
    Store8(rules + 446, 0);
    Store8(rules + 447, 0);
    // The abilities of the leader are "unchanged"; 0xFFFFFFFE (-2) is that for the two weapons
    Store8(rules + 448, 0);
    Store8(rules + 449, 0);
    Store8(rules + 450, 0);
    Store8(rules + 451, 0);
    Store8(rules + 452, 0);
    Store8(rules + 453, 0);
    Store8(rules + 454, 0);
    Store8(rules + 455, 0);
    // Damage, the two weapons and the grenades
    Store8(rules + 460, 0);
    Store8(rules + 458, 0xFFFFFFFE);
    Store8(rules + 459, 0xFFFFFFFE);
    Store16(rules + 456, 0);
    Store8(rules + 461, 0);
    Store8(rules + 462, 0);
    Store8(rules + 463, 0);
    // Movement, how others see them (+468), and the motion sensor (+472)
    Store8(rules + 464, 0);
    Store8(rules + 465, 0);
    Store8(rules + 466, 0);
    Store8(rules + 467, 0);
    Store8(rules + 468, 0);
    Store8(rules + 469, 0);
    Store8(rules + 470, 0);
    Store8(rules + 471, 0);
    Store16(rules + 472, 0);
    Store16(rules + 474, 0);
    return done;
})

// Replaces what isn't allowed in the rules of Slayer (points for kills): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82267A00, slayer_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203C9CC;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 496);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, slayer_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, slayer_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Slayer (points for kills); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82267A58, slayer_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(rules + 432);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < -1 || int32_t(pointsToWinGiven) > 250 ? 25 : uint32_t(Load16(rules + 432));
    Store16(out + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPointsGiven = SignedShort(rules + 434);
    const uint32_t killPoints = int32_t(killPointsGiven) < -10 || int32_t(killPointsGiven) > 10 ? 1 : uint32_t(Load16(rules + 434));
    Store16(out + 434, killPoints);
    // Points for helping
    const uint32_t helpPoints = Load8(rules + 436);
    if (int8_t(helpPoints) >= -10 && int8_t(helpPoints) <= 10)
        Store8(out + 436, helpPoints);
    else
        Store8(out + 436, 0);
    // Points for dying
    const uint32_t deathPoints = Load8(rules + 437);
    if (int8_t(deathPoints) >= -10 && int8_t(deathPoints) <= 10)
        Store8(out + 437, deathPoints);
    else
        Store8(out + 437, 0);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(rules + 438);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 438, suicidePoints);
    else
        Store8(out + 438, kNone);
    // Points for killing one of their own team
    const uint32_t betrayalPoints = Load8(rules + 439);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 439, betrayalPoints);
    else
        Store8(out + 439, kNone);
    // Points for killing the leader
    const uint32_t leaderKillPoints = Load8(rules + 440);
    if (int8_t(leaderKillPoints) >= -10 && int8_t(leaderKillPoints) <= 10)
        Store8(out + 440, leaderKillPoints);
    else
        Store8(out + 440, 0);
    // Points for throwing somebody out of the game
    const uint32_t bootPoints = Load8(rules + 441);
    if (int8_t(bootPoints) >= -10 && int8_t(bootPoints) <= 10)
        Store8(out + 441, bootPoints);
    else
        Store8(out + 441, 0);
    // Points for killing from behind
    const uint32_t behindPoints = Load8(rules + 442);
    if (int8_t(behindPoints) >= -10 && int8_t(behindPoints) <= 10)
        Store8(out + 442, behindPoints);
    else
        Store8(out + 442, 0);
    // Points for a shot in the head
    const uint32_t headshotPoints = Load8(rules + 443);
    if (int8_t(headshotPoints) >= -10 && int8_t(headshotPoints) <= 10)
        Store8(out + 443, headshotPoints);
    else
        Store8(out + 443, 0);
    // Points for a blow
    const uint32_t blowPoints = Load8(rules + 444);
    if (int8_t(blowPoints) >= -10 && int8_t(blowPoints) <= 10)
        Store8(out + 444, blowPoints);
    else
        Store8(out + 444, 0);
    // Points for a grenade that sticks
    const uint32_t stickyPoints = Load8(rules + 445);
    if (int8_t(stickyPoints) >= -10 && int8_t(stickyPoints) <= 10)
        Store8(out + 445, stickyPoints);
    else
        Store8(out + 445, 0);
    // Points for running somebody over
    const uint32_t runOverPoints = Load8(rules + 446);
    if (int8_t(runOverPoints) >= -10 && int8_t(runOverPoints) <= 10)
        Store8(out + 446, runOverPoints);
    else
        Store8(out + 446, 0);
    // Points for killing several without dying
    const uint32_t spreePoints = Load8(rules + 447);
    if (int8_t(spreePoints) >= -10 && int8_t(spreePoints) <= 10)
        Store8(out + 447, spreePoints);
    else
        Store8(out + 447, 0);
    // The abilities of the leader
    return Call(ctx, base, player_traits_copy, out + 448, rules + 448, 1u);
})

// Fills in the rules of Slayer (points for kills) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82267C98, slayer_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 2u);
    // How the points of a team are counted: 0 all together, 1 the lowest, 2 the highest of its players
    const uint32_t countingKind = SignedShort(set + 56);
    if (countingKind <= 3)
        Store16(out + 426, countingKind);
    else
        Store16(out + 426, 0);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 58);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < -1 || int32_t(pointsToWinGiven) > 250 ? 25 : uint32_t(Load16(set + 58));
    Store16(out + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPointsGiven = Load8(set + 60);
    const uint32_t killPoints = int8_t(killPointsGiven) < -10 || int8_t(killPointsGiven) > 10 ? 1 : Signed8(killPointsGiven);
    Store16(out + 434, killPoints);
    // Points for helping
    const uint32_t helpPoints = Load8(set + 61);
    if (int8_t(helpPoints) >= -10 && int8_t(helpPoints) <= 10)
        Store8(out + 436, helpPoints);
    else
        Store8(out + 436, 0);
    // Points for dying
    const uint32_t deathPoints = Load8(set + 62);
    if (int8_t(deathPoints) >= -10 && int8_t(deathPoints) <= 10)
        Store8(out + 437, deathPoints);
    else
        Store8(out + 437, 0);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(set + 63);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 438, suicidePoints);
    else
        Store8(out + 438, kNone);
    // Points for killing one of their own team
    const uint32_t betrayalPoints = Load8(set + 64);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 439, betrayalPoints);
    else
        Store8(out + 439, kNone);
    // Points for killing the leader
    const uint32_t leaderKillPoints = Load8(set + 65);
    if (int8_t(leaderKillPoints) >= -10 && int8_t(leaderKillPoints) <= 10)
        Store8(out + 440, leaderKillPoints);
    else
        Store8(out + 440, 0);
    // Points for throwing somebody out of the game
    const uint32_t bootPoints = Load8(set + 66);
    if (int8_t(bootPoints) >= -10 && int8_t(bootPoints) <= 10)
        Store8(out + 441, bootPoints);
    else
        Store8(out + 441, 0);
    // Points for killing from behind
    const uint32_t behindPoints = Load8(set + 67);
    if (int8_t(behindPoints) >= -10 && int8_t(behindPoints) <= 10)
        Store8(out + 442, behindPoints);
    else
        Store8(out + 442, 0);
    // Points for a shot in the head
    const uint32_t headshotPoints = Load8(set + 68);
    if (int8_t(headshotPoints) >= -10 && int8_t(headshotPoints) <= 10)
        Store8(out + 443, headshotPoints);
    else
        Store8(out + 443, 0);
    // Points for a blow
    const uint32_t blowPoints = Load8(set + 69);
    if (int8_t(blowPoints) >= -10 && int8_t(blowPoints) <= 10)
        Store8(out + 444, blowPoints);
    else
        Store8(out + 444, 0);
    // Points for a grenade that sticks
    const uint32_t stickyPoints = Load8(set + 70);
    if (int8_t(stickyPoints) >= -10 && int8_t(stickyPoints) <= 10)
        Store8(out + 445, stickyPoints);
    else
        Store8(out + 445, 0);
    // Points for running somebody over
    const uint32_t runOverPoints = Load8(set + 71);
    if (int8_t(runOverPoints) >= -10 && int8_t(runOverPoints) <= 10)
        Store8(out + 446, runOverPoints);
    else
        Store8(out + 446, 0);
    // Points for killing several without dying
    const uint32_t spreePoints = Load8(set + 72);
    if (int8_t(spreePoints) >= -10 && int8_t(spreePoints) <= 10)
        Store8(out + 447, spreePoints);
    else
        Store8(out + 447, 0);
    // The abilities of the leader
    const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + 76));
    return Call(ctx, base, player_traits_from_set, out + 448, traitSet);
})

// Writes the rules of Slayer (points for kills) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82267F08, slayer_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Points to win; points for killing somebody; points for helping; points for dying
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 432)) & 0x3FF, 10u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 434)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 436)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 437)) & 0x1F, 5u);
    // Points for killing themself; points for killing one of their own team; points for killing the leader; points for throwing
    // somebody out of the game
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 438)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 439)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    // Points for killing from behind; points for a shot in the head; points for a blow; points for a grenade that sticks
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 443)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 444)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 445)) & 0x1F, 5u);
    // Points for running somebody over; points for killing several without dying
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 446)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 447)) & 0x1F, 5u);
    // The abilities of the leader
    return Call(ctx, base, player_traits_write, rules + 448, stream);
})

// Reads the rules of Slayer (points for kills) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268030, slayer_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 10u);
    const uint32_t pointsToWinSigned = (pointsToWinGiven & 0x200) != 0 ? pointsToWinGiven | 0xFFFFFC00 : pointsToWinGiven;
    const uint32_t pointsToWin = int16_t(pointsToWinSigned) < -1 || int16_t(pointsToWinSigned) > 250 ? 25 : Signed16(pointsToWinSigned);
    Store16(rules + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killPointsSigned = (killPointsGiven & 0x10) != 0 ? killPointsGiven | 0xFFFFFFE0 : killPointsGiven;
    const uint32_t killPoints = int16_t(killPointsSigned) < -10 || int16_t(killPointsSigned) > 10 ? 1 : Signed16(killPointsSigned);
    Store16(rules + 434, killPoints);
    // Points for helping
    const uint32_t helpPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t helpPoints = (helpPointsGiven & 0x10) != 0 ? helpPointsGiven | 0xFFFFFFE0 : helpPointsGiven;
    if (int8_t(helpPoints) >= -10 && int8_t(helpPoints) <= 10)
        Store8(rules + 436, Signed8(helpPoints));
    else
        Store8(rules + 436, 0);
    // Points for dying
    const uint32_t deathPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t deathPoints = (deathPointsGiven & 0x10) != 0 ? deathPointsGiven | 0xFFFFFFE0 : deathPointsGiven;
    if (int8_t(deathPoints) >= -10 && int8_t(deathPoints) <= 10)
        Store8(rules + 437, Signed8(deathPoints));
    else
        Store8(rules + 437, 0);
    // Points for killing themself
    const uint32_t suicidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t suicidePoints = (suicidePointsGiven & 0x10) != 0 ? suicidePointsGiven | 0xFFFFFFE0 : suicidePointsGiven;
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(rules + 438, Signed8(suicidePoints));
    else
        Store8(rules + 438, kNone);
    // Points for killing one of their own team
    const uint32_t betrayalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t betrayalPoints = (betrayalPointsGiven & 0x10) != 0 ? betrayalPointsGiven | 0xFFFFFFE0 : betrayalPointsGiven;
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(rules + 439, Signed8(betrayalPoints));
    else
        Store8(rules + 439, kNone);
    // Points for killing the leader
    const uint32_t leaderKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t leaderKillPoints = (leaderKillPointsGiven & 0x10) != 0 ? leaderKillPointsGiven | 0xFFFFFFE0 : leaderKillPointsGiven;
    if (int8_t(leaderKillPoints) >= -10 && int8_t(leaderKillPoints) <= 10)
        Store8(rules + 440, Signed8(leaderKillPoints));
    else
        Store8(rules + 440, 0);
    // Points for throwing somebody out of the game
    const uint32_t bootPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t bootPoints = (bootPointsGiven & 0x10) != 0 ? bootPointsGiven | 0xFFFFFFE0 : bootPointsGiven;
    if (int8_t(bootPoints) >= -10 && int8_t(bootPoints) <= 10)
        Store8(rules + 441, Signed8(bootPoints));
    else
        Store8(rules + 441, 0);
    // Points for killing from behind
    const uint32_t behindPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t behindPoints = (behindPointsGiven & 0x10) != 0 ? behindPointsGiven | 0xFFFFFFE0 : behindPointsGiven;
    if (int8_t(behindPoints) >= -10 && int8_t(behindPoints) <= 10)
        Store8(rules + 442, Signed8(behindPoints));
    else
        Store8(rules + 442, 0);
    // Points for a shot in the head
    const uint32_t headshotPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t headshotPoints = (headshotPointsGiven & 0x10) != 0 ? headshotPointsGiven | 0xFFFFFFE0 : headshotPointsGiven;
    if (int8_t(headshotPoints) >= -10 && int8_t(headshotPoints) <= 10)
        Store8(rules + 443, Signed8(headshotPoints));
    else
        Store8(rules + 443, 0);
    // Points for a blow
    const uint32_t blowPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t blowPoints = (blowPointsGiven & 0x10) != 0 ? blowPointsGiven | 0xFFFFFFE0 : blowPointsGiven;
    if (int8_t(blowPoints) >= -10 && int8_t(blowPoints) <= 10)
        Store8(rules + 444, Signed8(blowPoints));
    else
        Store8(rules + 444, 0);
    // Points for a grenade that sticks
    const uint32_t stickyPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t stickyPoints = (stickyPointsGiven & 0x10) != 0 ? stickyPointsGiven | 0xFFFFFFE0 : stickyPointsGiven;
    if (int8_t(stickyPoints) >= -10 && int8_t(stickyPoints) <= 10)
        Store8(rules + 445, Signed8(stickyPoints));
    else
        Store8(rules + 445, 0);
    // Points for running somebody over
    const uint32_t runOverPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t runOverPoints = (runOverPointsGiven & 0x10) != 0 ? runOverPointsGiven | 0xFFFFFFE0 : runOverPointsGiven;
    if (int8_t(runOverPoints) >= -10 && int8_t(runOverPoints) <= 10)
        Store8(rules + 446, Signed8(runOverPoints));
    else
        Store8(rules + 446, 0);
    // Points for killing several without dying
    const uint32_t spreePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t spreePoints = (spreePointsGiven & 0x10) != 0 ? spreePointsGiven | 0xFFFFFFE0 : spreePointsGiven;
    if (int8_t(spreePoints) < -10 || int8_t(spreePoints) > 10)
    {
        Store8(rules + 447, 0);
        // The abilities of the leader
        return Call(ctx, base, player_traits_read, rules + 448, stream);
    }
    Store8(rules + 447, Signed8(spreePoints));
    return Call(ctx, base, player_traits_read, rules + 448, stream);
})

// Replaces what isn't allowed in the rules of Oddball (carrying a skull): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268540, oddball_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203C9F4;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 496);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, oddball_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, oddball_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Oddball (carrying a skull); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822685A8, oddball_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    // Is the ball picked up without a button?
    const uint32_t flagsBeforePickedUpAlone = Load32(out + 432);
    const uint32_t flagsWithPickedUpAlone = (Load32(rules + 432) & 1) != 0 ? flagsBeforePickedUpAlone | 1 : flagsBeforePickedUpAlone & ~1u;
    Store32(out + 432, flagsWithPickedUpAlone);
    // Does the ball glow?
    const uint32_t flagsBeforeBallGlows = Load32(out + 432);
    const uint32_t flagsWithBallGlows = ((Load32(rules + 432) >> 1) & 1) != 0 ? flagsBeforeBallGlows | 2 : flagsBeforeBallGlows & 0xFFFFFFFD;
    Store32(out + 432, flagsWithBallGlows);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(rules + 436);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < -1 || int32_t(pointsToWinGiven) > 1000 ? 200 : uint32_t(Load16(rules + 436));
    Store16(out + 436, pointsToWin);
    // Points for each second with the ball
    const uint32_t carryingPoints = SignedShort(rules + 438);
    if (int32_t(carryingPoints) >= -10 && int32_t(carryingPoints) <= 10)
        Store16(out + 438, Load16(rules + 438));
    else
        Store16(out + 438, 1);
    // Points for killing somebody
    const uint32_t killPoints = Load8(rules + 440);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 440, killPoints);
    else
        Store8(out + 440, 0);
    // Points for killing somebody with the ball
    const uint32_t ballKillPoints = Load8(rules + 441);
    if (int8_t(ballKillPoints) >= -10 && int8_t(ballKillPoints) <= 10)
        Store8(out + 441, ballKillPoints);
    else
        Store8(out + 441, 0);
    // Points for killing the one with the ball
    const uint32_t carrierKillPoints = Load8(rules + 442);
    if (int8_t(carrierKillPoints) >= -10 && int8_t(carrierKillPoints) <= 10)
        Store8(out + 442, carrierKillPoints);
    else
        Store8(out + 442, 0);
    // How many balls there are
    const uint32_t ballCount = Load8(rules + 443);
    if (int8_t(ballCount) >= 1 && int8_t(ballCount) <= 3)
        Store8(out + 443, ballCount);
    else
        Store8(out + 443, 1);
    // How many seconds until a ball comes
    const uint32_t ballDelayGiven = SignedShort(rules + 444);
    const uint32_t ballDelay = int32_t(ballDelayGiven) < 0 || int32_t(ballDelayGiven) > 120 ? 5 : uint32_t(Load16(rules + 444));
    Store16(out + 444, ballDelay);
    // How many seconds until a ball that lies around comes back
    const uint32_t ballReturnGiven = SignedShort(rules + 446);
    const uint32_t ballReturn = int32_t(ballReturnGiven) < 0 || int32_t(ballReturnGiven) > 120 ? 30 : uint32_t(Load16(rules + 446));
    Store16(out + 446, ballReturn);
    // The abilities of the one with the ball
    return Call(ctx, base, player_traits_copy, out + 448, rules + 448, 1u);
})

// Fills in the rules of Oddball (carrying a skull) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268758, oddball_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 3u);
    // How the points of a team are counted: 0 all together, 1 the lowest, 2 the highest of its players
    const uint32_t countingKind = SignedShort(set + 60);
    if (countingKind <= 3)
        Store16(out + 426, countingKind);
    else
        Store16(out + 426, 0);
    // Is the ball picked up without a button?
    const uint32_t flagsBeforePickedUpAlone = Load32(out + 432);
    const uint32_t flagsWithPickedUpAlone = (Load32(set + 56) & 1) != 0 ? flagsBeforePickedUpAlone | 1 : flagsBeforePickedUpAlone & ~1u;
    Store32(out + 432, flagsWithPickedUpAlone);
    // Does the ball glow?
    const uint32_t flagsBeforeBallGlows = Load32(out + 432);
    const uint32_t flagsWithBallGlows = ((Load32(set + 56) >> 1) & 1) != 0 ? flagsBeforeBallGlows | 2 : flagsBeforeBallGlows & 0xFFFFFFFD;
    Store32(out + 432, flagsWithBallGlows);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 62);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < -1 || int32_t(pointsToWinGiven) > 1000 ? 200 : uint32_t(Load16(set + 62));
    Store16(out + 436, pointsToWin);
    // Points for each second with the ball
    const uint32_t carryingPoints = Load8(set + 64);
    if (int8_t(carryingPoints) >= -10 && int8_t(carryingPoints) <= 10)
        Store16(out + 438, Signed8(carryingPoints));
    else
        Store16(out + 438, 1);
    // Points for killing somebody
    const uint32_t killPoints = Load8(set + 65);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 440, killPoints);
    else
        Store8(out + 440, 0);
    // Points for killing somebody with the ball
    const uint32_t ballKillPoints = Load8(set + 66);
    if (int8_t(ballKillPoints) >= -10 && int8_t(ballKillPoints) <= 10)
        Store8(out + 441, ballKillPoints);
    else
        Store8(out + 441, 0);
    // Points for killing the one with the ball
    const uint32_t carrierKillPoints = Load8(set + 67);
    if (int8_t(carrierKillPoints) >= -10 && int8_t(carrierKillPoints) <= 10)
        Store8(out + 442, carrierKillPoints);
    else
        Store8(out + 442, 0);
    // How many balls there are
    const uint32_t ballCount = Load8(set + 68);
    if (int8_t(ballCount) >= 1 && int8_t(ballCount) <= 3)
        Store8(out + 443, ballCount);
    else
        Store8(out + 443, 1);
    // How many seconds until a ball comes
    const uint32_t ballDelayGiven = SignedShort(set + 72);
    const uint32_t ballDelay = int32_t(ballDelayGiven) < 0 || int32_t(ballDelayGiven) > 120 ? 5 : uint32_t(Load16(set + 72));
    Store16(out + 444, ballDelay);
    // How many seconds until a ball that lies around comes back
    const uint32_t ballReturnGiven = SignedShort(set + 74);
    const uint32_t ballReturn = int32_t(ballReturnGiven) < 0 || int32_t(ballReturnGiven) > 120 ? 30 : uint32_t(Load16(set + 74));
    Store16(out + 446, ballReturn);
    // The abilities of the one with the ball
    const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + 76));
    return Call(ctx, base, player_traits_from_set, out + 448, traitSet);
})

// Writes the rules of Oddball (carrying a skull) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268930, oddball_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Is the ball picked up without a button? Does the ball glow? Points to win; points for each second with the ball
    Call(ctx, base, bitstream_write_bool, stream, Load32(rules + 432) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (Load32(rules + 432) >> 1) & 1);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 436)) & 0x7FF, 11u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 438)) & 0x1F, 5u);
    // Points for killing somebody; points for killing somebody with the ball; points for killing the one with the ball; how many
    // balls there are
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 443)), 2u);
    // How many seconds until a ball comes; how many seconds until a ball that lies around comes back
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 444), 7u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 446), 7u);
    // The abilities of the one with the ball
    return Call(ctx, base, player_traits_write, rules + 448, stream);
})

// Reads the rules of Oddball (carrying a skull) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268A10, oddball_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Is the ball picked up without a button?
    const uint32_t isPickedUpAlone = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforePickedUpAlone = Load32(rules + 432);
    const uint32_t flagsWithPickedUpAlone = True(isPickedUpAlone) ? flagsBeforePickedUpAlone | 1 : flagsBeforePickedUpAlone & ~1u;
    Store32(rules + 432, flagsWithPickedUpAlone);
    // Does the ball glow?
    const uint32_t ballGlows = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeBallGlows = Load32(rules + 432);
    const uint32_t flagsWithBallGlows = True(ballGlows) ? flagsBeforeBallGlows | 2 : flagsBeforeBallGlows & 0xFFFFFFFD;
    Store32(rules + 432, flagsWithBallGlows);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 11u);
    const uint32_t pointsToWinSigned = (pointsToWinGiven & 0x400) != 0 ? pointsToWinGiven | 0xFFFFF800 : pointsToWinGiven;
    const uint32_t pointsToWin = int16_t(pointsToWinSigned) < -1 || int16_t(pointsToWinSigned) > 1000 ? 200 : Signed16(pointsToWinSigned);
    Store16(rules + 436, pointsToWin);
    // Points for each second with the ball
    const uint32_t carryingPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t carryingPoints = (carryingPointsGiven & 0x10) != 0 ? carryingPointsGiven | 0xFFFFFFE0 : carryingPointsGiven;
    if (int16_t(carryingPoints) >= -10 && int16_t(carryingPoints) <= 10)
        Store16(rules + 438, carryingPoints);
    else
        Store16(rules + 438, 1);
    // Points for killing somebody
    const uint32_t killPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killPoints = (killPointsGiven & 0x10) != 0 ? killPointsGiven | 0xFFFFFFE0 : killPointsGiven;
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(rules + 440, Signed8(killPoints));
    else
        Store8(rules + 440, 0);
    // Points for killing somebody with the ball
    const uint32_t ballKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t ballKillPoints = (ballKillPointsGiven & 0x10) != 0 ? ballKillPointsGiven | 0xFFFFFFE0 : ballKillPointsGiven;
    if (int8_t(ballKillPoints) >= -10 && int8_t(ballKillPoints) <= 10)
        Store8(rules + 441, Signed8(ballKillPoints));
    else
        Store8(rules + 441, 0);
    // Points for killing the one with the ball
    const uint32_t carrierKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t carrierKillPoints = (carrierKillPointsGiven & 0x10) != 0 ? carrierKillPointsGiven | 0xFFFFFFE0 : carrierKillPointsGiven;
    if (int8_t(carrierKillPoints) >= -10 && int8_t(carrierKillPoints) <= 10)
        Store8(rules + 442, Signed8(carrierKillPoints));
    else
        Store8(rules + 442, 0);
    // How many balls there are
    const uint32_t ballCount = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (int8_t(uint32_t(uint8_t(ballCount))) >= 1 && int8_t(uint32_t(uint8_t(ballCount))) <= 3)
        Store8(rules + 443, uint32_t(uint8_t(ballCount)));
    else
        Store8(rules + 443, 1);
    // How many seconds until a ball comes
    const uint32_t ballDelayGiven = Call(ctx, base, bitstream_read_bits, stream, 7u);
    const uint32_t ballDelay = int16_t(uint32_t(uint16_t(ballDelayGiven))) < 0
        || int16_t(uint32_t(uint16_t(ballDelayGiven))) > 120 ? 5 : uint32_t(uint16_t(ballDelayGiven));
    Store16(rules + 444, ballDelay);
    // How many seconds until a ball that lies around comes back
    const uint32_t ballReturnGiven = Call(ctx, base, bitstream_read_bits, stream, 7u);
    const uint32_t ballReturn = int16_t(uint32_t(uint16_t(ballReturnGiven))) < 0
        || int16_t(uint32_t(uint16_t(ballReturnGiven))) > 120 ? 30 : uint32_t(uint16_t(ballReturnGiven));
    Store16(rules + 446, ballReturn);
    // The abilities of the one with the ball
    return Call(ctx, base, player_traits_read, rules + 448, stream);
})

// Notes in the statistics of a team how long something lasted (statistic 23).
//   In:  r4 the team
//        r5 begin: from when
//        r6 end: until when
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268598, oddball_count_event_23, {
    const uint32_t team = ctx.r4.u32, begin = ctx.r5.u32, end = ctx.r6.u32;
    return Call(ctx, base, statistics_add, kNone, team, 23u, end - begin);
})

// Replaces what isn't allowed in the rules of Capture the flag: copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268DA0, ctf_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CA94;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 496);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, ctf_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, ctf_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Capture the flag; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268DF8, ctf_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // When the place of the own flag is shown: 0 never, 1 when no enemy carries it, 2 when it is away from home, 3 always
    const uint32_t flagShownGiven = Load8(rules + 433);
    const uint32_t flagShown = Signed8(flagShownGiven) > 3 ? 1 : Signed8(flagShownGiven);
    Store8(out + 433, flagShown);
    // With one, two or a neutral flag: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t flagKind = Load8(rules + 434);
    if (Signed8(flagKind) <= 2)
        Store8(out + 434, Signed8(flagKind));
    else
        Store8(out + 434, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = Load8(rules + 435);
    if (Signed8(comeBackKind) <= 3)
        Store8(out + 435, Signed8(comeBackKind));
    else
        Store8(out + 435, 0);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(rules + 440);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 50 ? 5 : uint32_t(Load16(rules + 440));
    Store16(out + 440, pointsToWin);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttack = SignedShort(rules + 438);
    if (int32_t(lastAttack) >= -1 && int32_t(lastAttack) <= 300)
        Store16(out + 438, Load16(rules + 438));
    else
        Store16(out + 438, 0);
    // How many seconds until a flag that lies around goes back
    const uint32_t flagReturnGiven = SignedShort(rules + 442);
    const uint32_t flagReturn = int32_t(flagReturnGiven) < 0 || int32_t(flagReturnGiven) > 300 ? 30 : uint32_t(Load16(rules + 442));
    Store16(out + 442, flagReturn);
    // How many seconds until a flag goes back that one of its own team touches: -1 never, 0 at once; any number is taken
    Store16(out + 436, Load16(rules + 436));
    // Must the own flag be at home for a point?
    const uint32_t flagsBeforeFlagMustBeHome = Load8(out + 432);
    const uint32_t flagsWithFlagMustBeHome = (uint32_t(Load8(rules + 432)) & 1) != 0
        ? flagsBeforeFlagMustBeHome | 1 : Signed8(flagsBeforeFlagMustBeHome) & ~1u;
    Store8(out + 432, flagsWithFlagMustBeHome);
    // The abilities of the one with the flag
    return Call(ctx, base, player_traits_copy, out + 444, rules + 444, 1u);
})

// Fills in the rules of Capture the flag from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82268F38, ctf_rules_from_set, {
    constexpr uint32_t kTouchTimes = 0x820406EC, kLastAttackTimes = 0x82040700;
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 1u);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // When the place of the own flag is shown: 0 never, 1 when no enemy carries it, 2 when it is away from home, 3 always
    const uint32_t flagShownGiven = SignedShort(set + 60);
    const uint32_t flagShown = flagShownGiven > 3 ? 1 : flagShownGiven;
    Store8(out + 433, flagShown);
    // With one, two or a neutral flag: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t flagKind = SignedShort(set + 62);
    if (flagKind <= 2)
        Store8(out + 434, flagKind);
    else
        Store8(out + 434, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = SignedShort(set + 64);
    if (comeBackKind <= 3)
        Store8(out + 435, comeBackKind);
    else
        Store8(out + 435, 0);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 70);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 50 ? 5 : uint32_t(Load16(set + 70));
    Store16(out + 440, pointsToWin);
    // How many seconds until a flag that lies around goes back
    const uint32_t flagReturnGiven = SignedShort(set + 72);
    const uint32_t flagReturn = int32_t(flagReturnGiven) < 0 || int32_t(flagReturnGiven) > 300 ? 30 : uint32_t(Load16(set + 72));
    Store16(out + 442, flagReturn);
    // How many seconds until a flag goes back that one of its own team touches: -1 never, 0 at once; any number is taken
    Store16(out + 436, Load16(kTouchTimes + (SignedShort(set + 66) << 1)));
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackChoice = SignedShort(set + 68);
    const uint32_t lastAttackOffset = lastAttackChoice << 1;
    const uint32_t lastAttack = SignedShort(kLastAttackTimes + lastAttackOffset);
    if (int32_t(lastAttack) >= -1 && int32_t(lastAttack) <= 300)
        Store16(out + 438, Load16(kLastAttackTimes + lastAttackOffset));
    else
        Store16(out + 438, 0);
    // Must the own flag be at home for a point?
    const uint32_t flagsWithFlagMustBeHome = Load8(out + 434) == 0
        && (Load32(set + 56) & 1) != 0 ? uint32_t(Load8(out + 432)) | 1 : Signed8(Load8(out + 432)) & ~1u;
    Store8(out + 432, flagsWithFlagMustBeHome);
    // The abilities of the one with the flag
    const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + 76));
    return Call(ctx, base, player_traits_from_set, out + 444, traitSet);
})

// Writes the rules of Capture the flag into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822690B8, ctf_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Must the own flag be at home for a point? When the place of the own flag is shown; with one, two or a neutral flag; when
    // the players come back after a point
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 432)) & 1);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 433)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 434)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 435)), 2u);
    // Points to win; how many seconds the last attack may still take; how many seconds until a flag that lies around goes back;
    // how many seconds until a flag goes back that one of its own team touches
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 440), 6u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 438)) & 0x1FF, 9u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 442), 9u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 436)) & 0x3F, 6u);
    // The abilities of the one with the flag
    return Call(ctx, base, player_traits_write, rules + 444, stream);
})

// Reads the rules of Capture the flag from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269180, ctf_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Must the own flag be at home for a point?
    const uint32_t flagMustBeHome = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeFlagMustBeHome = Load8(rules + 432);
    const uint32_t flagsWithFlagMustBeHome = True(flagMustBeHome) ? flagsBeforeFlagMustBeHome | 1 : Signed8(flagsBeforeFlagMustBeHome) & ~1u;
    Store8(rules + 432, flagsWithFlagMustBeHome);
    // When the place of the own flag is shown: 0 never, 1 when no enemy carries it, 2 when it is away from home, 3 always
    const uint32_t flagShown = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (flagShown <= 3)
        Store8(rules + 433, flagShown);
    else
        Store8(rules + 433, 1);
    // With one, two or a neutral flag: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t flagKind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (flagKind <= 2)
        Store8(rules + 434, flagKind);
    else
        Store8(rules + 434, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (comeBackKind <= 3)
        Store8(rules + 435, comeBackKind);
    else
        Store8(rules + 435, 0);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 6u);
    const uint32_t pointsToWin = int16_t(uint32_t(uint16_t(pointsToWinGiven))) < 0
        || int16_t(uint32_t(uint16_t(pointsToWinGiven))) > 50 ? 5 : uint32_t(uint16_t(pointsToWinGiven));
    Store16(rules + 440, pointsToWin);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackGiven = Call(ctx, base, bitstream_read_bits, stream, 9u);
    const uint32_t lastAttack = (lastAttackGiven & 0x100) != 0 ? lastAttackGiven | 0xFFFFFE00 : lastAttackGiven;
    if (int16_t(lastAttack) >= -1 && int16_t(lastAttack) <= 300)
        Store16(rules + 438, lastAttack);
    else
        Store16(rules + 438, 0);
    // How many seconds until a flag that lies around goes back
    const uint32_t flagReturnGiven = Call(ctx, base, bitstream_read_bits, stream, 9u);
    const uint32_t flagReturn = int16_t(uint32_t(uint16_t(flagReturnGiven))) < 0
        || int16_t(uint32_t(uint16_t(flagReturnGiven))) > 300 ? 30 : uint32_t(uint16_t(flagReturnGiven));
    Store16(rules + 442, flagReturn);
    // How many seconds until a flag goes back that one of its own team touches: -1 never, 0 at once; any number is taken
    const uint32_t touchReturnGiven = Call(ctx, base, bitstream_read_bits, stream, 6u);
    const uint32_t touchReturn = (touchReturnGiven & 0x20) != 0 ? touchReturnGiven | 0xFFFFFFC0 : touchReturnGiven;
    Store16(rules + 436, touchReturn);
    // The abilities of the one with the flag
    return Call(ctx, base, player_traits_read, rules + 444, stream);
})

// Notes in the statistics of a team how long something lasted (statistic 15).
//   In:  r4 the team
//        r5 begin: from when
//        r6 end: until when
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269320, ctf_count_event_15, {
    const uint32_t team = ctx.r4.u32, begin = ctx.r5.u32, end = ctx.r6.u32;
    return Call(ctx, base, statistics_add, kNone, team, 15u, end - begin);
})

// Replaces what isn't allowed in the rules of Infection (the undead): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269660, infection_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CA44;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, infection_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, infection_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Infection (the undead); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822696B8, infection_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) & ~1u);
    // Do the players come back when the haven moves?
    const uint32_t flagsWithComeBackWithHaven = (uint32_t(Load8(rules + 432)) & 1) != 0 ? uint32_t(Load8(out + 432)) | 1
        : uint32_t(Load8(out + 432)) & ~1u;
    Store8(out + 432, flagsWithComeBackWithHaven);
    // Are there havens, and how do they move: 0 none, 1 one after the other, 2 by chance
    const uint32_t havenKind = Load8(rules + 433);
    if (Signed8(havenKind) <= 2)
        Store8(out + 433, Signed8(havenKind));
    else
        Store8(out + 433, 0);
    // Who begins as a zombie in the next round: 0 the winner, 1 the loser, 2 the same one, 3 by chance
    const uint32_t nextZombie = Load8(rules + 434);
    if (Signed8(nextZombie) <= 3)
        Store8(out + 434, Signed8(nextZombie));
    else
        Store8(out + 434, 0);
    // How many zombies there are at the beginning: 0 and 1 mean 25 and 50 percent of the players, 2 to 16 mean 1 to 15
    const uint32_t zombieCountGiven = Load8(rules + 435);
    const uint32_t zombieCount = Signed8(zombieCountGiven) > 16 ? 2 : Signed8(zombieCountGiven);
    Store8(out + 435, zombieCount);
    // How many seconds until the haven moves
    const uint32_t havenTimeGiven = SignedShort(rules + 436);
    const uint32_t havenTime = int32_t(havenTimeGiven) < 0 || int32_t(havenTimeGiven) > 120 ? 30 : uint32_t(Load16(rules + 436));
    Store16(out + 436, havenTime);
    // Points for a zombie that kills somebody
    const uint32_t zombieKillPointsGiven = Load8(rules + 438);
    const uint32_t zombieKillPoints = int8_t(zombieKillPointsGiven) < -10 || int8_t(zombieKillPointsGiven) > 10 ? 1 : zombieKillPointsGiven;
    Store8(out + 438, zombieKillPoints);
    // Points for making somebody a zombie
    const uint32_t infectionPoints = Load8(rules + 439);
    if (int8_t(infectionPoints) >= -10 && int8_t(infectionPoints) <= 10)
        Store8(out + 439, infectionPoints);
    else
        Store8(out + 439, 0);
    // Points for reaching the haven
    const uint32_t havenPoints = Load8(rules + 440);
    if (int8_t(havenPoints) >= -10 && int8_t(havenPoints) <= 10)
        Store8(out + 440, havenPoints);
    else
        Store8(out + 440, 0);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(rules + 441);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 441, suicidePoints);
    else
        Store8(out + 441, kNone);
    // Points for killing one of their own team
    const uint32_t betrayalPoints = Load8(rules + 442);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 442, betrayalPoints);
    else
        Store8(out + 442, kNone);
    // Points for being the last man
    const uint32_t lastManPoints = Load8(rules + 443);
    if (int8_t(lastManPoints) >= -10 && int8_t(lastManPoints) <= 10)
        Store8(out + 443, lastManPoints);
    else
        Store8(out + 443, 0);
    // The abilities of zombies, of the first zombies, of those in the haven and of the last man
    Call(ctx, base, player_traits_copy, out + 444, rules + 444, 1u);
    Call(ctx, base, player_traits_copy, out + 472, rules + 472, 1u);
    Call(ctx, base, player_traits_copy, out + 500, rules + 500, 1u);
    return Call(ctx, base, player_traits_copy, out + 528, rules + 528, 1u);
})

// Fills in the rules of Infection (the undead) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822698A8, infection_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    constexpr uint32_t kInfection = 10;
    GuestFrame frame(ctx, base, 32);
    // A number from the set, or the usual one if it is too small or too large
    const auto Within = [](int32_t given, int32_t least, int32_t most, uint32_t usual) -> uint32_t {
        return given < least || given > most ? usual : uint32_t(given);
    };
    const auto Points = [&](uint32_t at, uint32_t usual) { return Within(int8_t(Load8(set + at)), -10, 10, usual); };
    const auto GiveTraits = [&](uint32_t to, uint32_t at) { return Call(ctx, base, player_traits_from_set, out + to,
        Call(ctx, base, game_engine_settings_find, Load32(set + at))); };
    Call(ctx, base, rules_read_general_part, out, set, kInfection);
    Store8(out + 256, Load8(out + 256) & ~1u);
    // Do the players come back when the haven moves?
    Store8(out + 432, (Load32(set + 56) & 1) != 0 ? Load8(out + 432) | 1u : Load8(out + 432) & ~1u);
    // Are there havens, and how do they move: 0 none, 1 one after the other, 2 by chance
    Store8(out + 433, Within(Short(set + 60), 0, 2, 0));
    // Who begins as a zombie in the next round: 0 the winner, 1 the loser, 2 the same one, 3 by chance
    Store8(out + 434, Within(Short(set + 62), 0, 3, 0));
    // How many zombies there are at the beginning: 0 and 1 mean 25 and 50 percent of the players, 2 to 16 mean 1 to 15
    Store8(out + 435, Within(Short(set + 64), 0, 16, 2));
    // How many seconds until the haven moves
    Store16(out + 436, Within(Short(set + 66), 0, 120, 30));
    // Points for a zombie that kills somebody, for making somebody a zombie, and for reaching the haven
    Store8(out + 438, Points(68, 1));
    Store8(out + 439, Points(69, 0));
    Store8(out + 440, Points(70, 0));
    // Points for killing themself, for killing one of their own team, and for being the last man
    Store8(out + 441, Points(71, kNone));
    Store8(out + 442, Points(72, kNone));
    Store8(out + 443, Points(73, 0));
    // The abilities of zombies, of the first zombies, of those in the haven and of the last man
    GiveTraits(444, 76);
    GiveTraits(472, 80);
    GiveTraits(500, 84);
    return GiveTraits(528, 88);
})

// Writes the rules of Infection (the undead) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269AC8, infection_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Do the players come back when the haven moves? Are there havens, and how do they move; who begins as a zombie in the next
    // round; how many zombies there are at the beginning
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 432)) & 1);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 433)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 434)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 435)), 5u);
    // How many seconds until the haven moves; points for a zombie that kills somebody; points for making somebody a zombie;
    // points for reaching the haven
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 436), 7u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 438)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 439)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)) & 0x1F, 5u);
    // Points for killing themself; points for killing one of their own team; points for being the last man
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 443)) & 0x1F, 5u);
    // The abilities of zombies, of the first zombies, of those in the haven and of the last man
    Call(ctx, base, player_traits_write, rules + 444, stream);
    Call(ctx, base, player_traits_write, rules + 472, stream);
    Call(ctx, base, player_traits_write, rules + 500, stream);
    return Call(ctx, base, player_traits_write, rules + 528, stream);
})

// Reads the rules of Infection (the undead) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269BE0, infection_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Do the players come back when the haven moves?
    const uint32_t comeBackWithHaven = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsWithComeBackWithHaven = True(comeBackWithHaven)
        ? uint32_t(Load8(rules + 432)) | 1 : uint32_t(Load8(rules + 432)) & ~1u;
    Store8(rules + 432, flagsWithComeBackWithHaven);
    // Are there havens, and how do they move: 0 none, 1 one after the other, 2 by chance
    const uint32_t havenKind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (havenKind <= 2)
        Store8(rules + 433, havenKind);
    else
        Store8(rules + 433, 0);
    // Who begins as a zombie in the next round: 0 the winner, 1 the loser, 2 the same one, 3 by chance
    const uint32_t nextZombie = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (nextZombie <= 3)
        Store8(rules + 434, nextZombie);
    else
        Store8(rules + 434, 0);
    // How many zombies there are at the beginning: 0 and 1 mean 25 and 50 percent of the players, 2 to 16 mean 1 to 15
    const uint32_t zombieCount = Call(ctx, base, bitstream_read_bits, stream, 5u);
    if (zombieCount <= 16)
        Store8(rules + 435, zombieCount);
    else
        Store8(rules + 435, 2);
    // How many seconds until the haven moves
    const uint32_t havenTimeGiven = Call(ctx, base, bitstream_read_bits, stream, 7u);
    const uint32_t havenTime = int16_t(uint32_t(uint16_t(havenTimeGiven))) < 0
        || int16_t(uint32_t(uint16_t(havenTimeGiven))) > 120 ? 30 : uint32_t(uint16_t(havenTimeGiven));
    Store16(rules + 436, havenTime);
    // Points for a zombie that kills somebody
    const uint32_t zombieKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t zombieKillPointsSigned = (zombieKillPointsGiven & 0x10) != 0 ? zombieKillPointsGiven | 0xFFFFFFE0 : zombieKillPointsGiven;
    const uint32_t zombieKillPoints = int8_t(zombieKillPointsSigned) < -10 || int8_t(zombieKillPointsSigned) > 10
        ? 1 : Signed8(zombieKillPointsSigned);
    Store8(rules + 438, zombieKillPoints);
    // Points for making somebody a zombie
    const uint32_t infectionPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t infectionPoints = (infectionPointsGiven & 0x10) != 0 ? infectionPointsGiven | 0xFFFFFFE0 : infectionPointsGiven;
    if (int8_t(infectionPoints) >= -10 && int8_t(infectionPoints) <= 10)
        Store8(rules + 439, Signed8(infectionPoints));
    else
        Store8(rules + 439, 0);
    // Points for reaching the haven
    const uint32_t havenPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t havenPoints = (havenPointsGiven & 0x10) != 0 ? havenPointsGiven | 0xFFFFFFE0 : havenPointsGiven;
    if (int8_t(havenPoints) >= -10 && int8_t(havenPoints) <= 10)
        Store8(rules + 440, Signed8(havenPoints));
    else
        Store8(rules + 440, 0);
    // Points for killing themself
    const uint32_t suicidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t suicidePoints = (suicidePointsGiven & 0x10) != 0 ? suicidePointsGiven | 0xFFFFFFE0 : suicidePointsGiven;
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(rules + 441, Signed8(suicidePoints));
    else
        Store8(rules + 441, kNone);
    // Points for killing one of their own team
    const uint32_t betrayalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t betrayalPoints = (betrayalPointsGiven & 0x10) != 0 ? betrayalPointsGiven | 0xFFFFFFE0 : betrayalPointsGiven;
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(rules + 442, Signed8(betrayalPoints));
    else
        Store8(rules + 442, kNone);
    // Points for being the last man
    const uint32_t lastManPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t lastManPoints = (lastManPointsGiven & 0x10) != 0 ? lastManPointsGiven | 0xFFFFFFE0 : lastManPointsGiven;
    if (int8_t(lastManPoints) >= -10 && int8_t(lastManPoints) <= 10)
        Store8(rules + 443, Signed8(lastManPoints));
    else
        Store8(rules + 443, 0);
    // The abilities of zombies, of the first zombies, of those in the haven and of the last man
    Call(ctx, base, player_traits_read, rules + 444, stream);
    Call(ctx, base, player_traits_read, rules + 472, stream);
    Call(ctx, base, player_traits_read, rules + 500, stream);
    return Call(ctx, base, player_traits_read, rules + 528, stream);
})

// Replaces what isn't allowed in the rules of King of the hill: copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82269FA8, king_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CA1C;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 496);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, king_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, king_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of King of the hill; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A000, king_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    // Can nobody look into the hill?
    const uint32_t flagsBeforeOpaque = Load32(out + 432);
    const uint32_t flagsWithOpaque = (Load32(rules + 432) & 1) != 0 ? flagsBeforeOpaque | 1 : flagsBeforeOpaque & ~1u;
    Store32(out + 432, flagsWithOpaque);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(rules + 436);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 1000 ? 100 : uint32_t(Load16(rules + 436));
    Store16(out + 436, pointsToWin);
    // When the hill moves: 0 never, 1 to 8 after 10 seconds to 5 minutes
    const uint32_t hillMovesGiven = Load8(rules + 438);
    const uint32_t hillMoves = Signed8(hillMovesGiven) > 8 ? 3 : Signed8(hillMovesGiven);
    Store8(out + 438, hillMoves);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t hillOrder = Load8(rules + 439);
    if (Signed8(hillOrder) <= 1)
        Store8(out + 439, Signed8(hillOrder));
    else
        Store8(out + 439, 1);
    // Points for each second in the hill
    const uint32_t insidePoints = Load8(rules + 440);
    if (int8_t(insidePoints) >= -10 && int8_t(insidePoints) <= 10)
        Store8(out + 440, insidePoints);
    else
        Store8(out + 440, 1);
    // Points for each second outside
    const uint32_t outsidePoints = Load8(rules + 441);
    if (int8_t(outsidePoints) >= -10 && int8_t(outsidePoints) <= 10)
        Store8(out + 441, outsidePoints);
    else
        Store8(out + 441, 0);
    // Points for being alone in the hill
    const uint32_t alonePoints = Load8(rules + 442);
    if (int8_t(alonePoints) >= -10 && int8_t(alonePoints) <= 10)
        Store8(out + 442, alonePoints);
    else
        Store8(out + 442, 0);
    // Points for killing somebody
    const uint32_t killPoints = Load8(rules + 443);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 443, killPoints);
    else
        Store8(out + 443, 0);
    // The abilities of those in the hill
    return Call(ctx, base, player_traits_copy, out + 444, rules + 444, 1u);
})

// Fills in the rules of King of the hill from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A158, king_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 4u);
    // How the points of a team are counted: 0 all together, 1 the lowest, 2 the highest of its players, 3 of the team itself
    const uint32_t countingKind = SignedShort(set + 62);
    if (countingKind <= 3)
        Store16(out + 426, countingKind);
    else
        Store16(out + 426, 0);
    // Can nobody look into the hill?
    const uint32_t flagsBeforeOpaque = Load32(out + 432);
    const uint32_t flagsWithOpaque = (Load32(set + 56) & 1) != 0 ? flagsBeforeOpaque | 1 : flagsBeforeOpaque & ~1u;
    Store32(out + 432, flagsWithOpaque);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 60);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 1000 ? 100 : uint32_t(Load16(set + 60));
    Store16(out + 436, pointsToWin);
    // When the hill moves: 0 never, 1 to 8 after 10 seconds to 5 minutes
    const uint32_t hillMovesGiven = SignedShort(set + 64);
    const uint32_t hillMoves = hillMovesGiven > 8 ? 3 : hillMovesGiven;
    Store8(out + 438, hillMoves);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t hillOrder = SignedShort(set + 66);
    if (hillOrder <= 1)
        Store8(out + 439, hillOrder);
    else
        Store8(out + 439, 1);
    // Points for each second in the hill
    const uint32_t insidePoints = Load8(set + 68);
    if (int8_t(insidePoints) >= -10 && int8_t(insidePoints) <= 10)
        Store8(out + 440, insidePoints);
    else
        Store8(out + 440, 1);
    // Points for each second outside
    const uint32_t outsidePoints = Load8(set + 69);
    if (int8_t(outsidePoints) >= -10 && int8_t(outsidePoints) <= 10)
        Store8(out + 441, outsidePoints);
    else
        Store8(out + 441, 0);
    // Points for being alone in the hill
    const uint32_t alonePoints = Load8(set + 70);
    if (int8_t(alonePoints) >= -10 && int8_t(alonePoints) <= 10)
        Store8(out + 442, alonePoints);
    else
        Store8(out + 442, 0);
    // Points for killing somebody
    const uint32_t killPoints = Load8(set + 71);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 443, killPoints);
    else
        Store8(out + 443, 0);
    // The abilities of those in the hill
    const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + 72));
    return Call(ctx, base, player_traits_from_set, out + 444, traitSet);
})

// Writes the rules of King of the hill into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A2D8, king_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Can nobody look into the hill? Points to win; when the hill moves; in which order
    Call(ctx, base, bitstream_write_bool, stream, Load32(rules + 432) & 1);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 436), 10u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 438)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 439)), 2u);
    // Points for each second in the hill; points for each second outside; points for being alone in the hill; points for killing
    // somebody
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 443)) & 0x1F, 5u);
    // The abilities of those in the hill
    return Call(ctx, base, player_traits_write, rules + 444, stream);
})

// Reads the rules of King of the hill from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A3A0, king_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Can nobody look into the hill?
    const uint32_t isOpaque = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeOpaque = Load32(rules + 432);
    const uint32_t flagsWithOpaque = True(isOpaque) ? flagsBeforeOpaque | 1 : flagsBeforeOpaque & ~1u;
    Store32(rules + 432, flagsWithOpaque);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 10u);
    const uint32_t pointsToWin = int16_t(uint32_t(uint16_t(pointsToWinGiven))) < 0
        || int16_t(uint32_t(uint16_t(pointsToWinGiven))) > 1000 ? 100 : uint32_t(uint16_t(pointsToWinGiven));
    Store16(rules + 436, pointsToWin);
    // When the hill moves: 0 never, 1 to 8 after 10 seconds to 5 minutes
    const uint32_t hillMoves = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (hillMoves <= 8)
        Store8(rules + 438, hillMoves);
    else
        Store8(rules + 438, 3);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t hillOrder = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (hillOrder <= 1)
        Store8(rules + 439, hillOrder);
    else
        Store8(rules + 439, 1);
    // Points for each second in the hill
    const uint32_t insidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t insidePoints = (insidePointsGiven & 0x10) != 0 ? insidePointsGiven | 0xFFFFFFE0 : insidePointsGiven;
    if (int8_t(insidePoints) >= -10 && int8_t(insidePoints) <= 10)
        Store8(rules + 440, Signed8(insidePoints));
    else
        Store8(rules + 440, 1);
    // Points for each second outside
    const uint32_t outsidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t outsidePoints = (outsidePointsGiven & 0x10) != 0 ? outsidePointsGiven | 0xFFFFFFE0 : outsidePointsGiven;
    if (int8_t(outsidePoints) >= -10 && int8_t(outsidePoints) <= 10)
        Store8(rules + 441, Signed8(outsidePoints));
    else
        Store8(rules + 441, 0);
    // Points for being alone in the hill
    const uint32_t alonePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t alonePoints = (alonePointsGiven & 0x10) != 0 ? alonePointsGiven | 0xFFFFFFE0 : alonePointsGiven;
    if (int8_t(alonePoints) >= -10 && int8_t(alonePoints) <= 10)
        Store8(rules + 442, Signed8(alonePoints));
    else
        Store8(rules + 442, 0);
    // Points for killing somebody
    const uint32_t killPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killPoints = (killPointsGiven & 0x10) != 0 ? killPointsGiven | 0xFFFFFFE0 : killPointsGiven;
    if (int8_t(killPoints) < -10 || int8_t(killPoints) > 10)
    {
        Store8(rules + 443, 0);
        // The abilities of those in the hill
        return Call(ctx, base, player_traits_read, rules + 444, stream);
    }
    Store8(rules + 443, Signed8(killPoints));
    return Call(ctx, base, player_traits_read, rules + 444, stream);
})

// Tells after how many seconds the hill moves: 10 or 15 seconds, half a minute, or 1 to 5 minutes.
//   Out: r3 = the seconds; 0 means never
// (name unconfirmed)
H3_REPLACE_INT(8226A598, king_hill_time, {
    const uint32_t setting = Load8(Load32(kKingRules) + 438);
    const uint32_t index = Signed8(setting) - 1;
    // 0 is "never"
    if (index > 7)
        return 0;
    if (index == 0)
        return 10;
    if (index == 1)
        return 15;
    if (index == 2)
        return 30;
    // From here on in minutes: 1, 2, 3, 4 and 5
    if (index == 3)
        return 60;
    if (index == 4)
        return 120;
    if (index == 5)
        return 180;
    if (index == 6)
        return 240;
    return 300;
})

// Replaces what isn't allowed in the rules of Territories (places that one team holds): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A7C8, territories_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CA6C;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 512);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, territories_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, territories_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Territories (places that one team holds); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226A820, territories_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // Does only one side attack?
    const uint32_t flagsBeforeOneSided = Load16(out + 432);
    const uint32_t flagsWithOneSided = (uint32_t(Load16(rules + 432)) & 1) != 0
        ? flagsBeforeOneSided | 1 : Signed16(flagsBeforeOneSided) & ~1u;
    Store16(out + 432, flagsWithOneSided);
    // Does a territory that was taken stay taken?
    const uint32_t flagsBeforeStaysTaken = Load16(out + 432);
    const uint32_t flagsWithStaysTaken = ((uint32_t(Load16(rules + 432)) >> 1) & 1) != 0
        ? flagsBeforeStaysTaken | 2 : Signed16(flagsBeforeStaysTaken) & 0xFFFFFFFD;
    Store16(out + 432, flagsWithStaysTaken);
    // When the players come back after a territory was taken: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKindGiven = SignedShort(rules + 434);
    const uint32_t comeBackKind = comeBackKindGiven > 3 ? 0 : comeBackKindGiven;
    Store16(out + 434, comeBackKind);
    // How many seconds it takes to take a territory
    const uint32_t takingTimeGiven = SignedShort(rules + 436);
    const uint32_t takingTime = int32_t(takingTimeGiven) < 0 || int32_t(takingTimeGiven) > 120 ? 30 : uint32_t(Load16(rules + 436));
    Store16(out + 436, takingTime);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackGiven = SignedShort(rules + 438);
    const uint32_t lastAttack = int32_t(lastAttackGiven) < -1 || int32_t(lastAttackGiven) > 300 ? kNone : uint32_t(Load16(rules + 438));
    Store16(out + 438, lastAttack);
    // The abilities of those who defend and of those who attack
    Call(ctx, base, player_traits_copy, out + 440, rules + 440, 1u);
    return Call(ctx, base, player_traits_copy, out + 468, rules + 468, 1u);
})
