// The settings of the rules for multiplayer games by their number, names and files of what players store, lost objects of the map, and
// answers that level scripts get.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cache/stored_file.h"
#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "scripts/script_commands.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82120488, object_list_item_at);
H3_GAME_FUNCTION(8219A6C0, text_append);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821BEDB8, language_get_long_name);
H3_GAME_FUNCTION(821C27C0, game_variant_make_check_sum);
H3_GAME_FUNCTION(821CECB8, map_variant_make_check_sum);
H3_GAME_FUNCTION(821D53B8, scenario_get_multiplayer_settings);
H3_GAME_FUNCTION(821D9BD8, player_get_model_tags);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E58E8, loaded_things_list_names);
H3_GAME_FUNCTION(821E5B00, levels_get_name_of_running);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E84A8, list_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8578, rules_kind_to_stored_kind);
H3_GAME_FUNCTION(821E86B8, list_kind_to_rules_kind);
H3_GAME_FUNCTION(821E8980, film_make_default_description);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E8D88, film_head_is_in_order);
H3_GAME_FUNCTION(821E94A8, stored_head_get_game_group);
H3_GAME_FUNCTION(821E9CA8, stored_file_kind_get_name);
H3_GAME_FUNCTION(821EB020, stored_file_make_name_free);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82243AD8, built_in_rules_count);
H3_GAME_FUNCTION(82243FB8, built_in_rules_get_texts);
H3_GAME_FUNCTION(8224FDD8, multiplayer_weapon_selection_get_name);
H3_GAME_FUNCTION(82263FB8, game_general_settings_from_set);
H3_GAME_FUNCTION(82264088, player_traits_set_unchanged);
H3_GAME_FUNCTION(82264280, game_respawn_settings_from_set);
H3_GAME_FUNCTION(82264500, game_social_settings_from_set);
H3_GAME_FUNCTION(822645F0, four_part_record_initialize);
H3_GAME_FUNCTION(82264A40, game_map_settings_from_set);
H3_GAME_FUNCTION(82264BC0, map_weapon_set_name);
H3_GAME_FUNCTION(82273748, clean_up_note_object);
H3_GAME_FUNCTION(82274CE8, object_get_clean_up_wait);
H3_GAME_FUNCTION(82281BE8, text16_copy_16);
H3_GAME_FUNCTION(82281D38, text16_copy_128);
H3_GAME_FUNCTION(822841F8, content_catalogue_find_by_name);
H3_GAME_FUNCTION(82285448, stored_file_get_entry);
H3_GAME_FUNCTION(822A03B8, game_event_find_text);
H3_GAME_FUNCTION(822AAE18, stream_cache_add_block);
H3_GAME_FUNCTION(822BA420, list_can_see_object);
H3_GAME_FUNCTION(822BA858, object_list_distance_to_flag);
H3_GAME_FUNCTION(822BC0E8, multiplayer_globals_get_game_engine_settings);
H3_GAME_FUNCTION(822E08B8, multiplayer_globals_get_universal);
H3_GAME_FUNCTION(822F6AC8, content_entry_get_root);
H3_GAME_FUNCTION(82329148, unit_has_weapon);
H3_GAME_FUNCTION(823B5178, active_session_get_rules);
H3_GAME_FUNCTION(823D29F8, session_by_id_search_get_state);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(82505EB0, squad_starting_location_find_object);
H3_GAME_FUNCTION(82507CB8, ai_reference_count);
H3_GAME_FUNCTION(82511AF8, ai_task_status);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258F678, ustricmp);  // compares two texts; whether a letter is a capital one doesn't matter
H3_GAME_FUNCTION(826BCF00, XStringVerify);  // the console's service that tells whether a text is allowed
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::scripts::FlagAsWord;
    using h3::native::scripts::ShortAsWord;
    using h3::native::scripts::RealAsWord;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    namespace stored_file = h3::native::cache::stored_file;
    using stored_file::ReleaseCatalogues;
    using stored_file::TakeCatalogues;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Places in the game's memory
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1.0 (8 bytes)
    constexpr uint32_t kLeastFocus = 0x82000DC0;  // 0.001 (8 bytes)
    constexpr uint32_t kTen = 0x82022850;  // 10.0
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kSoon = 0x8202B10C;  // 0.15: seconds
    constexpr uint32_t kFilmHead = 0x8294E434;  // the head of the last film

    // How much one player has to do with an event: what the texts for it are chosen by
    enum WhoReads : uint32_t { kDidIt = 0, kTeamDidIt = 1, kSufferedIt = 2, kTeamSufferedIt = 3, kAnybody = 4 };

    // The lists of what is cleaned up in a match: places of the map, and behind them the objects that lie around
    enum CleanUp : uint32_t
    {
        kPlaceBytes = 16,
        kPlaceNumber = 4,            // in the entry of a place: its number on the map, or -1 if the entry is free
        kLooseObjects = 8192,        // where the list of the objects begins
        kLooseObjectBytes = 12,      // {the object or -1, +4 (2 bytes) seconds that it has lain there, +6 four bytes, +10 (2 bytes) how long it may}
        kCleanUpEntries = 512
    };
    constexpr uint32_t kThingsToCleanUp = 0x40E;  // the kinds of objects that count: vehicles (1), weapons (2), equipment (3), crates (10)
}

// Gives the value of one setting of the rules for a multiplayer game. The menus know the settings only by their numbers, 0 to 599.
//   In:  r3 the rules
//        r4 number: the number of the setting
//        r5 wanted: 0 a number, 1 a name (a string id)
//        r6 out: gets the value
//   Out: r3 = 1 if there is a setting with this number and this kind of value
H3_REPLACE_INT(821C3B28, rules_get_setting_value, {
    // The rules: {.., +4 a part with functions of its own, .., +260 general, +264 coming back, +300 the players among each other, +304 the map,
    // from +430 on what only this kind of game has, ..}. So settings of several kinds of games share a place
    enum Kind : uint8_t { kByte, kSignedByte, kShort, kWord, kBit, kWeapon };
    enum { kNumber = 0, kName = 1 };  // what the caller wants to have
    struct Setting
    {
        uint16_t number;
        Kind kind;
        uint16_t place;    // where it is in the rules, or in the abilities
        uint8_t bit = 0;   // which bit of the byte
    };
    static constexpr Setting kSettings[] = {
        // What every kind of game has
        {0, kBit, 260, 0},          // teams play against each other
        {2, kByte, 261},            // minutes for a round
        {3, kByte, 262},            // how many rounds
        {4, kByte, 263},            // rounds that a team must win to win the game early
        {5, kBit, 264, 0},          // coming back: the time goes on from the last life
        {6, kBit, 264, 1},          // ..: with someone of the same team
        {7, kBit, 264, 2},          // ..: at the place of death
        {8, kBit, 264, 3},          // ..: at once when somebody is killed
        {9, kByte, 265},            // lives in a round
        {10, kByte, 266},           // lives of the whole team in a round
        {11, kByte, 267},           // seconds until a player comes back
        {12, kByte, 268},           // ..: more after killing themselves
        {13, kByte, 269},           // ..: more after killing one of their own team
        {14, kByte, 270},           // ..: more after each death
        {15, kByte, 271},           // seconds that the abilities after coming back last
        {38, kShort, 302},          // may players change the team: 0 no, 1 yes, 2 only when it makes the teams more even
        {39, kBit, 301, 0},         // blows and shots hurt players of the same team
        {40, kBit, 301, 1},         // traitors can be sent away
        {41, kBit, 301, 2},         // all can hear each other when they are near
        {42, kBit, 301, 3},         // all can always hear each other
        {43, kBit, 301, 4},         // the dead can be heard
        {44, kBit, 307, 0},         // the map has grenades
        {45, kBit, 307, 1},         // vehicles can't be destroyed
        {132, kByte, 424},          // seconds that the red power-up lasts
        {133, kByte, 425},          // ..: the blue one
        {134, kByte, 426},          // ..: the yellow one
        // Slayer
        {135, kShort, 430},         // how the points of a team are counted
        {136, kShort, 436},         // points to win
        {137, kShort, 438},         // points for: killing somebody
        {138, kSignedByte, 440},    // ..: helping
        {139, kSignedByte, 441},    // ..: dying
        {140, kSignedByte, 442},    // ..: killing themselves
        {141, kSignedByte, 443},    // ..: killing one of their own team
        {142, kSignedByte, 444},    // ..: killing the leader
        {143, kSignedByte, 445},    // ..: throwing somebody out of the game
        {144, kSignedByte, 446},    // ..: killing from behind
        {145, kSignedByte, 447},    // ..: a shot in the head
        {146, kSignedByte, 448},    // ..: a blow
        {147, kSignedByte, 449},    // ..: a grenade that sticks
        {148, kSignedByte, 450},    // ..: running somebody over
        {149, kSignedByte, 451},    // ..: killing several without dying
        // Oddball
        {171, kBit, 439, 0},        // the ball is picked up without a button
        {172, kBit, 439, 1},        // the ball glows
        {173, kShort, 430},         // how the points of a team are counted
        {175, kShort, 440},         // points to win
        {176, kShort, 442},         // points for: each second with the ball
        {177, kSignedByte, 444},    // ..: killing somebody
        {178, kSignedByte, 445},    // ..: killing somebody with the ball
        {179, kSignedByte, 446},    // ..: killing the one with the ball
        {180, kSignedByte, 447},    // how many balls
        {181, kShort, 448},         // seconds until a ball comes
        {182, kShort, 450},         // seconds until a ball that lies around comes back
        // Capture the flag
        {204, kShort, 440},         // seconds until a flag goes back that somebody of its team touches
        {205, kBit, 436, 0},        // the own flag must be at home for a point
        {207, kSignedByte, 437},    // when the place of the own flag is shown
        {209, kSignedByte, 438},    // with one, two or a neutral flag
        {210, kSignedByte, 439},    // when players come back after a point
        {211, kShort, 444},         // points to win
        {212, kShort, 442},         // seconds that the last attack may still take
        {213, kShort, 446},         // seconds until a flag that lies around goes back
        // Infection
        {237, kBit, 436, 0},        // players come back when the haven moves
        {238, kSignedByte, 437},    // are there havens, and how do they move
        {239, kSignedByte, 438},    // who begins as a zombie in the next round
        {240, kSignedByte, 439},    // how many zombies at the beginning
        {241, kShort, 440},         // seconds until the haven moves
        {242, kSignedByte, 442},    // points for: a zombie that kills somebody
        {243, kSignedByte, 443},    // ..: making somebody a zombie
        {244, kSignedByte, 444},    // ..: reaching the haven
        {245, kSignedByte, 445},    // ..: killing themselves
        {246, kSignedByte, 446},    // ..: killing one of their own team
        {247, kSignedByte, 447},    // ..: being the last man
        // King of the hill
        {332, kBit, 439, 0},        // nobody can look into the hill
        {333, kShort, 440},         // points to win
        {334, kShort, 430},         // how the points of a team are counted
        {335, kSignedByte, 442},    // when the hill moves
        {336, kSignedByte, 443},    // in which order
        {337, kSignedByte, 444},    // points for: each second in the hill
        {338, kSignedByte, 445},    // ..: each second outside
        {339, kSignedByte, 446},    // ..: being alone in the hill
        {340, kSignedByte, 447},    // ..: killing somebody
        // Territories
        {362, kShort, 440},         // seconds to take a territory
        {363, kBit, 437, 0},        // only one side attacks
        {364, kBit, 437, 1},        // a territory that was taken stays taken
        {365, kShort, 442},         // seconds that the last attack may still take
        {366, kShort, 438},         // when players come back after one was taken
        // VIP
        {410, kBit, 439, 0},        // only one team has a VIP
        {411, kBit, 439, 1},        // there are places that this player must reach
        {412, kBit, 439, 2},        // the round ends when the VIP dies
        {413, kSignedByte, 440},    // points for: killing somebody
        {414, kSignedByte, 441},    // ..: killing the VIP
        {415, kSignedByte, 442},    // ..: killing somebody as the VIP
        {416, kSignedByte, 443},    // ..: dying as the VIP
        {417, kSignedByte, 444},    // ..: reaching the place
        {418, kSignedByte, 445},    // ..: killing themselves
        {419, kSignedByte, 447},    // ..: killing their own VIP
        {420, kSignedByte, 446},    // ..: killing one of their own team
        {421, kByte, 448},          // who is the next VIP
        {422, kByte, 449},          // when the place moves
        {423, kByte, 450},          // in which order
        {424, kShort, 452},         // how far the VIP's help reaches
        // Juggernaut
        {489, kSignedByte, 445},    // points for: killing somebody
        {490, kSignedByte, 446},    // ..: killing the juggernaut
        {491, kSignedByte, 447},    // ..: killing somebody as the juggernaut
        {492, kSignedByte, 448},    // ..: reaching the place
        {493, kSignedByte, 449},    // ..: killing themselves
        {494, kSignedByte, 450},    // ..: killing one of their own side
        {495, kByte, 440},          // who is the first juggernaut
        {496, kByte, 441},          // who is the next one
        {497, kBit, 442, 0},        // all others are one team
        {498, kByte, 451},          // seconds until there is a new one
        {499, kBit, 442, 2},        // there are places that this player must reach
        {500, kByte, 443},          // when the place moves
        {501, kByte, 444},          // in which order
        {502, kBit, 442, 1},        // the players come back when there is only a juggernaut
        // Assault
        {545, kShort, 450},         // seconds to arm the bomb
        {546, kShort, 452},         // seconds to disarm it
        {547, kShort, 454},         // seconds until it explodes
        {548, kShort, 448},         // seconds until a bomb that lies around goes back
        {570, kShort, 442},         // when the place of the enemy's bomb is shown
        {571, kShort, 440},         // with one, two or a neutral bomb
        {572, kBit, 437, 0},        // the bomb goes back when it was disarmed
        {573, kShort, 438},         // when players come back after a point
        {574, kShort, 444},         // points to win
        {575, kShort, 446},         // seconds that the last attack may still take
        // Forge
        {576, kBit, 436, 0},        // all can always hear each other
        {577, kSignedByte, 437},    // who may change the map
        {578, kShort, 438},         // seconds until a player comes back
    };

    // The abilities of players: 21 settings, one after the other. The rules have several sets of them
    static constexpr Setting kAbilities[] = {
        {0, kByte, 0},      // how much damage a player takes
        {1, kByte, 4},      // how strong the shield is
        {2, kByte, 1},      // how fast the shield comes back
        {3, kByte, 3},      // shots in the head do no more than others
        {4, kByte, 2},      // damage that players do heals them
        {5, kByte, 12},     // how much damage a player does
        {6, kWeapon, 10},   // the first weapon
        {7, kWeapon, 11},   // the second one
        {8, kShort, 8},     // how many grenades a player begins with
        {9, kByte, 13},     // used grenades come back
        {10, kByte, 14},    // the ammunition never runs out
        {11, kByte, 15},    // may weapons be picked up?
        {12, kByte, 16},    // how fast a player is
        {13, kByte, 17},    // how heavy
        {14, kByte, 18},    // which seats of vehicles a player may take
        {15, kWord, 24},    // what the motion sensor shows
        {16, kWord, 26},    // how far it reaches
        {17, kByte, 21},    // who sees the mark over the head
        {18, kByte, 20},    // how invisible a player is
        {19, kByte, 22},    // which glow
        {20, kByte, 23},    // which color
    };
    struct Abilities
    {
        uint16_t firstNumber, place;
    };
    static constexpr Abilities kWhoseAbilities[] = {
        {16, 272},     // after coming back
        {46, 308},     // all players
        {69, 340},     // with the red power-up
        {90, 368},     // with the blue one
        {111, 396},    // with the yellow one
        {150, 452},    // Slayer: the leader
        {183, 452},    // Oddball: with the ball
        {216, 448},    // Capture the flag: with a flag
        {248, 448},    // Infection: zombies
        {269, 476},    // .., the first zombies
        {290, 504},    // .., in the haven
        {311, 532},    // .., the last man
        {341, 448},    // King of the hill: in the hill
        {367, 444},    // Territories: those who defend
        {388, 472},    // .., those who attack
        {425, 454},    // VIP: the VIP's team
        {446, 482},    // .., those near the VIP
        {467, 510},    // .., the VIP
        {503, 452},    // Juggernaut: the juggernaut
        {524, 484},    // Assault: with an armed bomb
        {549, 456},    // .., with the bomb
        {579, 440},    // Forge: all players
    };
    enum
    {
        kReset = 1,              // what begins anew after a round: 0 nothing, 1 the players, 2 everything
        kWatchers = 37,          // may others watch? Always no
        kWeaponSet = 67,         // which weapons the map has
        kVehicleSet = 68,        // which vehicles it has
        kPointsVip = 409,        // points to win for VIP and Juggernaut: these rules have a function for them
        kPointsJuggernaut = 488,
    };
    const uint32_t rules = ctx.r3.u32, number = ctx.r4.u32, wanted = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Give = [&](uint32_t value) {
        Store32(out, value);
        return 1u;
    };
    const auto GiveSetting = [&](const Setting& setting, uint32_t whose) {
        // Weapons only have a name, and all others only a number
        if (wanted != (setting.kind == kWeapon ? kName : kNumber))
            return 0u;
        const uint32_t at = whose + setting.place;
        switch (setting.kind)
        {
        case kByte: return Give(Load8(at));
        case kSignedByte: return Give(Signed8(Load8(at)));
        case kShort: return Give(SignedShort(at));
        case kWord: return Give(Load16(at));
        case kBit: return Give((Load8(at) >> setting.bit) & 1);
        default: return Give(Call(ctx, base, multiplayer_weapon_selection_get_name, Signed8(Load8(at))));
        }
    };

    // Is it one of the abilities?
    for (const Abilities& abilities : kWhoseAbilities)
    {
        if (number >= abilities.firstNumber && number - abilities.firstNumber < std::size(kAbilities))
            return GiveSetting(kAbilities[number - abilities.firstNumber], rules + abilities.place);
    }
    for (const Setting& setting : kSettings)
    {
        if (setting.number == number)
            return GiveSetting(setting, rules);
    }

    // The few that are something else than a value in the rules
    if (wanted == kNumber)
    {
        if (number == kReset)
        {
            const uint32_t bits = Load8(rules + 260);
            return Give((bits & 2) == 0 ? 0 : (bits & 4) == 0 ? 1 : 2);
        }
        if (number == kWatchers)
            return Give(0);
        if (number == kPointsVip || number == kPointsJuggernaut)
            return Give(CallMethod(ctx, base, rules + 4, 28, number, wanted, out));
    }
    if (wanted != kName)
        return 0u;
    if (number == kWeaponSet)
        return Give(Call(ctx, base, map_weapon_set_name, rules + 304));
    if (number != kVehicleSet)
        return 0u;
    // The name is in the list of sets that all maps share; 1 means that it isn't there, or that the map decides
    const uint32_t set = SignedShort(rules + 338);
    const uint32_t universal = set == kNone ? 0 : Call(ctx, base, multiplayer_globals_get_universal);
    const bool isThere = universal != 0 && int32_t(set) >= 0 && int32_t(set) < int32_t(Load32(universal + 152));
    const uint32_t entry = isThere ? Load32(universal + 156) + set * 16 : 0;
    return Give(entry == 0 ? 1 : Load32(entry));
})

// Fills the first part of the report about a match: which game, on which map, with which rules.
//   In:  r3 report: the report {.., +140, +141, +149, +153 a name (260 letters), +412, +413 the name of the match, +477, +485 the check
//          sums, ..}
//        r4 statistics: the statistics of the match
//   Out: r3 = nothing of use
H3_REPLACE_INT(8224B3E8, match_report_fill_head, {
    // The report has no gaps, so many of its numbers begin at odd addresses. The statistics: {.., +96, +104, .., +724 the name of the match,
    // .., +788, +792 a name, .., +1052 .. +1070 what was found out while it was played, ..}
    constexpr uint32_t kMostLetters = 33;
    const uint32_t report = ctx.r3.u32, statistics = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    // When and where, and who reports it
    Store8(report + 140, Load8(statistics + 96));
    Store64(report + 141, Load64(statistics + 104));
    Store32(report + 149, Load32(statistics + 788));
    Call(ctx, base, csstrncpy, report + 153, statistics + 792, 260u);
    Store8(report + 412, 0);
    // The name of the match, letter for letter up to its end
    for (uint32_t i = 0; i < kMostLetters; ++i)
    {
        const uint32_t letter = Load16(statistics + 724 + i * 2);
        Store16(report + 413 + i * 2, letter);
        if (letter == 0)
            break;
    }
    // Check sums show whether the rules and the map are those that the server knows. Both have 64 bits
    uint64_t sumOfRules = 0, sumOfMap = 0;
    if (isRunning)
    {
        Call(ctx, base, game_variant_make_check_sum, game + 568);
        sumOfRules = ctx.r3.u64;
    }
    Store64(report + 477, sumOfRules);
    if (isRunning)
    {
        Call(ctx, base, map_variant_make_check_sum, game + 1184);
        sumOfMap = ctx.r3.u64;
    }
    Store64(report + 485, sumOfMap);
    Store8(report + 493, Load8(statistics + 1052));
    Store32(report + 494, Load32(statistics + 1056));
    Store8(report + 498, Load8(statistics + 1060));
    Store32(report + 499, Load32(statistics + 1064));
    for (uint32_t i = 0; i < 3; ++i)
        Store8(report + 503 + i, Load8(statistics + 1068 + i));
    return uint32_t(sumOfMap);
})

// Ends all threads of the level scripts but the one that asks for it.
//   Out: r3 = nothing of use
H3_REPLACE_INT(8224E9F8, scripts_end_all_others, {
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kThreadSize = 1316, kEnds = 64, kWaitsForEver = 0xFFFFFFFE;
    const auto Runtime = [&] { return TlsSlot(ctx, tls::kScriptRuntime); };
    uint32_t last = Call(ctx, base, hs_thread_cursor_reset, frame.Address(0));
    for (uint32_t thread = Load32(frame.Address(0)), next = kNone; thread != kNone && Load8(Runtime()) != 0; thread = next)
    {
        // Look for the next one before this one ends
        const uint32_t threads = TlsSlot(ctx, tls::kScriptThreads);
        last = Call(ctx, base, data_next_index, threads, (thread + 1) & 0xFFFF);
        next = kNone;
        if (last != kNone)
            next = uint32_t(Load16(Load32(threads + 36) * last + Load32(threads + 68))) << 16 | last;
        // The one that asks goes on. Those that wait for ever, or that have ended already, stay as they are
        const uint32_t data = TlsElement(ctx, tls::kScriptThreads, thread, kThreadSize), wakeTime = Load32(data + 8);
        if (thread == Load32(Runtime() + 4) || Load8(data + 28) >= 5 || wakeTime == kNone || wakeTime == kWaitsForEver)
            continue;
        // Wake it up now, and tell it to end
        Store32(data + 8, 0);
        Store8(data + 29, Load8(data + 29) | kEnds);
    }
    return last;
})

// Makes the part of the rules that all kinds of games have from one entry of the game's tag.
//   In:  r3 rules: the rules {.., +8 the head, .., +236 the kind of game, .., +256 general, +260 coming back, +296 the players among
//          each other, +300 the map, ..}
//        r4 set: the entry {+0 its name, +4 its description, +8, +20, +32, +44 blocks with one part each, ..}
//        r5 gameKind: the kind of game
//   Out: r3 = nothing of use
H3_REPLACE_INT(82265748, rules_read_general_part, {
    const uint32_t rules = ctx.r3.u32, set = ctx.r4.u32, gameKind = ctx.r5.u32;
    constexpr uint32_t kCantBeChanged = 1, kRulesBytes = 956;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4144);
    // Its name and description in the language of the console, for the head of the file
    const uint32_t name = frame.Address(2048), description = frame.Address(0);
    Store16(name, 0);
    Store16(description, 0);
    Call(ctx, base, game_kind_get_text, Load32(set), name);
    Call(ctx, base, game_kind_get_text, Load32(set + 4), description);
    Call(ctx, base, saved_file_make_head, rules + 8, kNone, Call(ctx, base, rules_kind_to_stored_kind, gameKind), name, description, 0u,
        uint32_t(kRulesBytes));
    Store32(rules + 236, gameKind);
    // It comes with the game: players can't change it
    Store16(rules + 424, Load16(rules + 424) | kCantBeChanged);

    // The parts of the entry are lists with one part each, or none {how many, +4 where they are, ..}
    const auto HasPart = [&](uint32_t list) { return int32_t(Load32(set + list)) > 0; };
    const auto Part = [&](uint32_t list) { return Load32(set + list + 4); };
    constexpr uint32_t kGeneral = 8, kRespawning = 20, kPlayers = 32, kMap = 44;
    // Teams, time and rounds. Without a part of its own: 8 minutes, one round
    if (HasPart(kGeneral))
        Call(ctx, base, game_general_settings_from_set, rules + 256, Part(kGeneral));
    else
    {
        Store8(rules + 256, 0);
        Store8(rules + 257, 8);
        Store8(rules + 258, 1);
        Store8(rules + 259, 2);
    }
    // How players come back
    if (HasPart(kRespawning))
        Call(ctx, base, game_respawn_settings_from_set, rules + 260, Part(kRespawning));
    else
        Call(ctx, base, player_traits_set_unchanged, rules + 260);
    // The players among each other. Without a part of its own: they may change teams and hurt their own
    if (HasPart(kPlayers))
        Call(ctx, base, game_social_settings_from_set, rules + 296, Part(kPlayers));
    else
    {
        Store16(rules + 296, 7);
        Store16(rules + 298, 1);
    }
    // What is on the map
    const uint32_t last = HasPart(kMap) ? Call(ctx, base, game_map_settings_from_set, rules + 300, Part(kMap)) : Call(ctx, base,
        four_part_record_initialize, rules + 300);
    Store16(rules + 426, 0);
    return last;
})

// Do the rules allow a player to go to another team now?
//   In:  r3 the player
//   Out: r3 = 1 if yes
H3_REPLACE_INT(82278878, player_may_change_team, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kHasTeams = 1, kNever = 0, kIfFairer = 2, kTeams = 8;
    const uint32_t rules = Call(ctx, base, active_session_get_rules), players = TlsSlot(ctx, kPlayers), number = player & 0xFFFF;
    // Is there such a player?
    if (player == kNone || int32_t(number) >= int32_t(Load32(players + 56)))
        return 0;
    const uint32_t entry = Load32(players + 68) + Load32(players + 36) * number, round = SignedShort(entry);
    if (round == 0 || round != uint32_t(int32_t(player) >> 16))
        return 0;
    // Only when teams play
    if (rules == 0 || (Load8(rules + 260) & kHasTeams) == 0)
        return 0;
    const uint32_t changing = SignedShort(rules + 302);
    if (changing != kIfFairer)
        return changing != kNever ? 1 : 0;
    if (Load32(entry + 312) > kTeams)
        return 0;
    // Count the players in each team, and note the most in one. (Team 8 is for those who have none)
    const uint32_t walk = frame.Address(0), counts = frame.Address(16);
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    SetToZero(counts, (kTeams + 1) * 4);
    uint32_t most = 0;
    while (True(Call(ctx, base, players_iterator_next_active, walk)))
    {
        const uint32_t team = Load32(Load32(walk) + 312);
        if (team > kTeams)
            continue;
        const uint32_t count = Load32(counts + team * 4) + 1;
        Store32(counts + team * 4, count);
        most = std::max(most, count);
    }
    // Is there a team that is smaller by two or more?
    const uint32_t teams = Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 10);
    for (uint32_t team = 0; team < kTeams; ++team)
        if ((ShiftBit(team) & teams) != 0 && int32_t(Load32(counts + team * 4)) < int32_t(most - 1))
            return 1;
    return 0;
})

// Lists the places of the map where a player can come into the game: those of one kind that belong to the player's team or to nobody.
//   In:  r3 the player
//        r5 kind: the kind of place
//        r6 out: gets the objects
//        r7 countInOut: how many fit there; gets how many there are
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8227B7C8, player_list_spawn_points, {
    const uint32_t player = ctx.r3.u32, kind = ctx.r5.u32, out = ctx.r6.u32, countInOut = ctx.r7.u32;
    constexpr uint32_t kScenery = 64, kSearchMark = 0x86868686, kNoTeam = 8;
    GuestFrame frame(ctx, base, 128);
    const uint32_t room = Load32(countInOut);
    // What the player looks like: asked for, but not used
    Call(ctx, base, player_get_model_tags, player, frame.Address(0), 0u);
    // Search all objects of the map that have a part for multiplayer: only scenery, and only this kind of place
    const uint32_t search = frame.Address(16), foundObject = frame.Address(36);
    Store32(search, 0);
    Store32(search + 8, 0);
    Store32(search + 12, kind);
    Store32(search + 16, 0);
    Store32(search + 24, kSearchMark);
    Store32(search + 4, kScenery);
    Store32(foundObject, kNone);
    uint32_t count = 0;
    while (int32_t(count) < int32_t(room) && True(Call(ctx, base, multiplayer_object_iterator_next, search)))
    {
        // Does the object still exist? The upper half of its handle must be the same as in the table of objects
        const uint32_t object = Load32(foundObject), index = uint16_t(object), objects = TlsSlot(ctx, tls::kObjects);
        if (object == kNone || int32_t(index) >= int32_t(Load32(objects + 56)))
            continue;
        const uint32_t entry = Load32(objects + 36) * index + Load32(objects + 68), salt = SignedShort(entry);
        if (salt == 0 || salt != uint32_t(int32_t(object) >> 16) || ShiftBit(uint32_t(Load8(entry + 3))) == 0)
            continue;
        const uint32_t data = Load32(entry + 12);
        if (data == 0)
            continue;
        const uint32_t multiplayerOffset = SignedShort(data + 340), multiplayerData = multiplayerOffset + data;
        if (multiplayerOffset == kNone || multiplayerData == 0)
            continue;
        // For which team does the player play now? The kind of game says it. The place must be this team's, or everybody's
        const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
        const uint32_t teamOfPlayer = engine != 0 ? CallMethod(ctx, base, engine, 176, player) : kNoTeam;
        const uint32_t team = Load16(multiplayerData + 10);
        if (team == kNoTeam || teamOfPlayer == kNoTeam || team == teamOfPlayer)
            Store32(out + count++ * 4, object);
    }
    Store32(countInOut, count);
    return ctx.r3.u32;
})

// Gives a name for a film that no other film of the player has yet: the name of the last film, with a number behind it when that is
// needed.
//   In:  r3 controller: whose film
//        r4 out: gets the name (16 letters)
//   Out: r3 = where the name is
H3_REPLACE_INT(822818E8, film_make_free_name, {
    const uint32_t controller = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // The last film, when none is written or read
    const bool hasLast = Load32(kFilmFile) == 0 && True(Call(ctx, base, film_head_is_in_order, kFilmHead));
    const uint32_t lastName = (hasLast ? kFilmHead : 0) + 8, name = frame.Address(0);
    // Its name, at most 15 letters
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t letter = Load16(lastName + i * 2);
        Store16(name + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(name + 30, 0);
    Call(ctx, base, stored_file_make_name_free, controller, 12u, name, 16u);
    Call(ctx, base, text16_copy_16, out, name);
    return out;
})

// Makes the text that describes a film: which rules and which map.
//   In:  r3 controller: whose film
//        r4 out: gets the text (128 letters)
//   Out: r3 = nothing of use
H3_REPLACE_INT(822819A8, film_make_description, {
    const uint32_t controller = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t film = Load32(kFilmFile);
    // The last film, when none is written or read.
    uint32_t head = 0;
    if (film == 0)
    {
        const uint32_t isInOrder = Call(ctx, base, film_head_is_in_order, kFilmHead);
        if (True(isInOrder))
            head = kFilmHead;
    }
    const uint32_t rules = film == 0 ? kFilmOptions : 0;
    // The name of the level, and what was played.
    const uint32_t difficulty = Load32(head + 232);
    const uint32_t nameOfRunning = Call(ctx, base, levels_get_name_of_running, frame.Address(256), 128u);
    const uint32_t gameGroup = Call(ctx, base, stored_head_get_game_group, head);
    const uint32_t isMade = Call(ctx, base, film_make_default_description, controller, gameGroup, nameOfRunning, rules + 572, difficulty,
        frame.Address(0));
    // There is no such text: take the one from its head.
    if (!True(isMade))
    {
        const uint32_t oldText = head + 40;
        Call(ctx, base, utf8_string_to_wide, oldText, out, 128u);
        return oldText;
    }
    Call(ctx, base, text16_copy_128, out, frame.Address(0));
    return out;
})

// Can a file have this name? No other file of this kind may have it, and nothing that comes with the game.
//   In:  r3 catalogue: the list of stored files
//        r4 the name
//        r5 kind: the kind of file
//   Out: r3 = 1 if yes
H3_REPLACE_INT(82283F88, stored_file_name_is_free, {
    const uint32_t catalogue = ctx.r3.u32, name = ctx.r4.u32, kind = ctx.r5.u32;
    constexpr uint32_t kMapVariant = 10, kKindsOfRules = 9, kMostLevels = 50;
    GuestFrame frame(ctx, base, 1776);
    const uint32_t storedKind = Call(ctx, base, list_kind_to_stored_kind, kind);
    if (storedKind == kMapVariant)
    {
        // Changed maps: not the name of a level. All levels that this console knows are looked through
        const uint32_t countAt = frame.Address(0), levels = frame.Address(112), level = frame.Address(832), nameOfLevel = level + 8;
        Store32(countAt, kMostLevels);
        Call(ctx, base, loaded_things_list_names, levels, countAt);
        const uint32_t count = Load32(countAt);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
            if (True(Call(ctx, base, level_table_find, Load32(kMatchLevels), Load32(levels + i * 4), level))
                && Call(ctx, base, ustricmp, name, nameOfLevel) == 0)
                return 0;
    }
    else if (storedKind - 1 < kKindsOfRules)
    {
        // Rules of a kind of game: not the name of rules that come with the game
        const uint32_t gameKind = Call(ctx, base, list_kind_to_rules_kind, kind);
        const uint32_t ruleCount = gameKind != 0 && Call(ctx, base, multiplayer_globals_get_game_engine_settings) != 0
            ? Call(ctx, base, built_in_rules_count, gameKind) : 0;
        for (uint32_t i = 0; int32_t(i) < int32_t(ruleCount); i++)
        {
            const uint32_t builtInName = frame.Address(16), description = frame.Address(320);
            Store16(builtInName, 0);
            Store16(description, 0);
            if (True(Call(ctx, base, built_in_rules_get_texts, gameKind, i, builtInName, description))
                && Call(ctx, base, ustricmp, name, builtInName) == 0)
                return 0;
        }
    }
    // Now the files of the players
    return Call(ctx, base, content_catalogue_find_by_name, catalogue, name, kind) == kNone ? 1 : 0;
})

// Gives the place of a stored file as a text: where it is stored, and the name of the file for its kind.
//   In:  r3 store: the list of stored files
//        r4 index: which file
//        r5 out: gets the text (256 letters)
//   Out: r3 = 1 if there is such a file
H3_REPLACE_INT(82284E08, stored_file_get_path_by_number, {
    const uint32_t store = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kKinds = 14, kLetters = 256;
    GuestFrame frame(ctx, base, 48);
    Store8(out, 0);
    const auto WritePath = [&] {
        // {.., +8 the kind, ..}
        const uint32_t entry = True(Call(ctx, base, allocation_is_live, store)) ? Call(ctx, base, stored_file_get_entry, store, index) : 0;
        if (entry == 0)
            return false;
        // The place where it is stored, and behind that the name that all files of its kind have
        if (const uint32_t kind = Call(ctx, base, list_kind_to_stored_kind, Load32(entry + 8)); kind < kKinds)
        {
            Call(ctx, base, content_entry_get_root, entry, out, 0u, 1u);
            Call(ctx, base, text_append, out, Call(ctx, base, stored_file_kind_get_name, kind), uint32_t(kLetters));
        }
        return Load8(out) != 0;
    };
    // Only one thread at a time may use the lists
    TakeCatalogues(ctx, base);
    const bool hasPath = WritePath();
    ReleaseCatalogues(ctx, base);
    return hasPath;
})

// Makes the reference to the file of an entry in the catalogue: where it is stored, and the name of the file for its kind.
//   In:  r3 entry: the entry {.., +8 the kind, ..}
//        r4 out: gets the reference
//   Out: r3 = 1 if its kind is known
H3_REPLACE_INT(822F69B8, content_entry_get_file, {
    constexpr uint32_t kPathSize = 256, kKinds = 14;
    const uint32_t entry = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    const uint32_t storedKind = Call(ctx, base, list_kind_to_stored_kind, Load32(entry + 8));
    if (storedKind >= kKinds)
        return 0;
    // Where it is stored
    const uint32_t path = frame.Address(0);
    Call(ctx, base, content_entry_get_root, entry, path, 0u, 1u);
    // Behind it the name of the file
    const uint32_t name = Call(ctx, base, stored_file_kind_get_name, storedKind);
    uint32_t length = 0;
    while (length < kPathSize && Load8(path + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, path + length, name, kPathSize - length);
    Store8(path + kPathSize - 1, 0);
    Call(ctx, base, file_reference_make, out, path, 0u);
    return 1;
})

// Copies the head of a stored file from its entry in the catalogue.
//   In:  r3 the entry
//        r4 out: gets the head (248 bytes)
//   Out: r3 = 1 if it is there and in order
H3_REPLACE_INT(822F6BD0, content_entry_read_head, {
    constexpr uint32_t kHeadSize = 248;
    const uint32_t entry = ctx.r3.u32, out = ctx.r4.u32, head = entry + stored_file::kHead;
    GuestFrame frame(ctx, base, 16);
    // Is it an entry that belongs to somebody? Has its head been read, and is it in order?
    if (!stored_file::IsUsed(entry) || (stored_file::MarksOf(entry) & stored_file::kIsChecked) == 0
        || !True(Call(ctx, base, film_head_is_in_order, head)))
        return 0;
    Call(ctx, base, memory_copy, out, head, kHeadSize);
    return 1;
})

// Adds an object to the lists of what is cleaned up in a match: things that players leave lying around are taken away after a while, and
// those that belong to a place of the map come back there. Only vehicles, weapons, equipment and crates count.
//   In:  r3 lists: the lists (see CleanUp)
//        r4 mapPlace: the number on the map of the place that it comes from, or -1
//        r5 the object
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82274348, clean_up_add_object, {
    const uint32_t lists = ctx.r3.u32, mapPlace = ctx.r4.u32, object = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & kThingsToCleanUp) == 0)
        return lists;
    const uint32_t data = Data(ctx, object);
    const uint32_t marks = Load16(SignedShort(data + 340) + data);

    const auto FindPlace = [&](auto IsWanted) -> uint32_t
    {
        for (uint32_t i = 0; i < kCleanUpEntries; i++)
            if (IsWanted(Load32(lists + i * kPlaceBytes + kPlaceNumber)))
                return lists + i * kPlaceBytes;
        return 0;
    };
    // Is its place of the map in the list already? If not, it takes the first free entry. An object that comes from no place has the number
    // -1, too, so it counts as known as long as one entry is free
    bool mustGo = false;
    if (FindPlace([&](uint32_t number) { return Signed16(number) == Signed16(mapPlace); }) == 0)
    {
        if (const uint32_t freePlace = FindPlace([](uint32_t number) { return number == kNone; }); freePlace != 0)
        {
            Call(ctx, base, clean_up_note_object, freePlace, object);
            // Bit 7 of the marks: the map has had an entry for this place in the list before. Such an object is taken away at once
            mustGo = (marks >> 7 & 1) != 0;
        }
    }

    // Now a free entry for the object itself
    for (uint32_t entry = lists + kLooseObjects; entry != lists + kLooseObjects + kCleanUpEntries * kLooseObjectBytes; entry += kLooseObjectBytes)
    {
        if (Load32(entry) != kNone)
            continue;
        Store32(entry, object);
        Store16(entry + 4, 0);
        for (uint32_t i = 6; i < 10; i++)
            Store8(entry + i, 0);
        // How long it may lie around: 10 seconds if nothing else is known
        Store16(entry + 10, object != kNone ? Call(ctx, base, object_get_clean_up_wait, object) : 10);
        if (mustGo)
            Call(ctx, base, object_delete, Load32(entry));
        break;
    }
    return ctx.r3.u32;
})

// How long may an object lie around on the map before it is taken away?
//   In:  r3 the object
//   Out: r3 = seconds; 0x7FFF: for ever
H3_REPLACE_INT(82274CE8, object_get_clean_up_wait, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kShortWait = 10, kForEver = 0x7FFF;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    const uint32_t mapPlace = SignedShort(data + 22);
    const uint32_t objectKind = Load8(data + 154);
    // What the makers of the level have set for the place that it comes from
    const uint32_t settings = mapPlace != kNone ? Call(ctx, base, scenario_get_multiplayer_settings, Signed8(objectKind), mapPlace) : 0;
    const uint32_t wait = settings != 0 ? SignedShort(settings + 14) : kNone;
    if (int32_t(wait) > 0)
        return wait;
    // What its tag says: a list with settings for multiplayer, of which the first counts
    const uint32_t tag = Load32(data);
    const uint32_t definition = tag != kNone ? TagData(tag) : 0;
    const uint32_t usualWait = definition != 0 && int32_t(Load32(definition + 236)) > 0 ? SignedShort(Load32(definition + 240) + 10) : kNone;
    if (int32_t(usualWait) > 0)
        return usualWait;
    // Neither says anything. A vehicle, weapon, piece of equipment or crate that the level has placed stays for ever
    if (mapPlace == kNone)
        return kShortWait;
    const uint32_t settingsAgain = Call(ctx, base, scenario_get_multiplayer_settings, Signed8(objectKind), mapPlace);
    const bool staysHere = settingsAgain != 0
        && (Short(settingsAgain + 14) > 0 || (ShiftBit(Signed8(objectKind)) & kThingsToCleanUp) != 0);
    return staysHere ? kForEver : kShortWait;
})

// Which of two events was first? For sorting: a number below 0 when it is the first one. The order of their entries says it. There are 64
// of them, and after the last one comes the first one again: then the time says it.
//   In:  r3 first: an event {+0 when, .., +16 its entry, ..}
//        r4 second: another one
//   Out: r3 = below 0, 0 or above 0
H3_REPLACE_INT(8229FFD8, game_events_compare, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kHalfOfEntries = 32;
    const int32_t timeBetween = int32_t(Load32(first) - Load32(second)), entriesBetween = int32_t(Load32(first + 16) - Load32(second + 16));
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4),
        soon = uint32_t(ppc::Fctidz(Single(ToReal(ticksPerSecond) * Real(kSoon))));
    // Their entries say it. But if they are far apart although not much time lies between, the entries have begun again there: the time says it
    const auto Size = [](int32_t number) { return number < 0 ? 0 - uint32_t(number) : uint32_t(number); };
    const bool isWrapped = Size(timeBetween) < soon && int32_t(Size(entriesBetween)) > kHalfOfEntries;
    return uint32_t(isWrapped ? timeBetween : entriesBetween);
})

// Finds what one player is told about an event of the match. That depends on whether the player did it or suffered it, or somebody of the
// same team.
//   In:  r3 the player
//        r4 event: the event {.., +16 the player who did it, +20 that player's team, +24 to whom, +28 the team of that one, ..}
//   Out: r3 = the entry of the game's tag, or 0
H3_REPLACE_INT(822A02E0, game_event_find_text_for_player, {
    const uint32_t player = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Find = [&](WhoReads who) { return Call(ctx, base, game_event_find_text, player, event, uint32_t(who)); };
    // First what concerns the player directly, then the team. There needn't be a text for each of them
    if (player == Load32(event + 16))
        if (const uint32_t text = Find(kDidIt); text != 0)
            return text;
    // (+16 did it, +24 suffered it; the same for the teams: +20 and +28)
    if (player == Load32(event + 24))
        if (const uint32_t text = Find(kSufferedIt); text != 0)
            return text;
    const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
    if (team == Load32(event + 20))
        if (const uint32_t text = Find(kTeamDidIt); text != 0)
            return text;
    if (team == Load32(event + 28))
        if (const uint32_t text = Find(kTeamSufferedIt); text != 0)
            return text;
    return Find(kAnybody);
})

// Finds what the loudspeaker said last about an event. It remembers the last four events; when this one isn't among them, or was too
// long ago, it takes the place of the oldest.
//   In:  r3 the event
//   Out: r3 = where it is: {+0 the event as one number, +4 four sounds, +20 when}
H3_REPLACE_INT(8228DF00, loudspeaker_find_recent, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRecent = 0x827F19A8, kRecentSize = 24, kRecentCount = 4, kLongAgo = 0x820265BC;  // 0.9 seconds
    const uint32_t event = ctx.r3.u32;
    // The event as one number: what happened {+0, +4}, who did it {+16, +20} and to whom {+24, +28}
    const uint32_t code = (Load32(event + 4) << 16) ^ (Load32(event + 20) << 4) ^ (Load32(event + 28) << 8) ^ Load32(event + 24) ^ Load32(event + 16)
        ^ Load32(event);
    const uint32_t time = TlsSlot(ctx, kGameTime), now = Load32(time + 12);
    const double ticksPerSecond = double(Short(time + 4));
    const int32_t longAgo = int32_t(ppc::Fctiwz(Single(ticksPerSecond * Real(kLongAgo) + Real(kHalf))));
    // Is it one of the last four, and not too long ago? Otherwise: which one is the oldest?
    uint32_t place = kNone;
    int32_t oldest = -1;
    bool isNew = true;
    for (uint32_t i = 0; i < kRecentCount && isNew; ++i)
    {
        const uint32_t entry = kRecent + i * kRecentSize;
        const int32_t age = int32_t(now - Load32(entry + 20));
        isNew = Load32(entry) != code || age >= longAgo;
        if (!isNew || age > oldest)
        {
            place = i;
            oldest = age;
        }
    }
    const uint32_t entry = kRecent + place * kRecentSize;
    Store32(entry + 20, now);
    if (!isNew)
        return entry;
    Store32(entry, code);
    for (uint32_t i = 0; i < 4; ++i)
        Store32(entry + 4 + i * 4, kNone);
    return entry;
})

// Asks for the details of one game by its number. When that isn't possible, the player gets a message.
//   In:  r3 controller: who asks
//        r4 sessionId: the number of the game (8 bytes)
//   Out: r3 = nothing of use
H3_REPLACE_INT(8239E9C8, session_by_id_search_start, {
    const uint32_t controller = ctx.r3.u32, sessionId = ctx.r4.u32;
    constexpr uint32_t kStillRuns = 1, kIsAsked = 1;
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, session_by_id_search_get_state) != kStillRuns)
    {
        // {.., +0x1100C the number of the game, .., +69640 its answer, .., +69652 who asks}
        const uint32_t search = Load32(kSessionByIdSearch);
        CopyBytes(search + 0x1100C, sessionId, 8);
        Store32(search + 69652, controller);
        Store32(search + 69640, 0);
        // Another thread does the search
        const uint32_t isAdded = Call(ctx, base, shared_places_add, Load32(kSessionByIdSearch));
        if (True(isAdded))
        {
            Store32(kGameDetailsState, kIsAsked);
            return isAdded;
        }
    }
    // "Could not get the details of the game"
    return Call(ctx, base, player_message_show, kPlayerMessages, alerts::kGuideCouldNotGetGameDetails, 0u, 0u, Load32(kAskingUser), 0u, 1u);
})

// Asks the online service of the console whether texts of a player contain words that nobody should see.
//   In:  r3 check: the texts {.., +8 the language, +12 the texts, 512 bytes each, +2060 how many, +2064 (bytes) whether they are fine,
//          +2068 their lengths and places, +2092 the answer}
//        r4 the request, for asking later whether the answer is there
//   Out: r3 = 0 if it was sent
H3_REPLACE_INT(8239DDD8, texts_check_start, {
    const uint32_t check = ctx.r3.u32, request = ctx.r4.u32;
    constexpr uint32_t kTexts = 12, kTextBytes = 512, kCount = 2060, kIsFine = 2064, kLengths = 2068, kAnswer = 2092, kAnswerBytes = 22;
    GuestFrame frame(ctx, base, 64);
    // The service wants a list with the length and the address of each text, 6 bytes for each
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(check + kCount)); i++)
    {
        const uint32_t text = check + kTexts + i * kTextBytes, entry = check + kLengths + i * 6;
        Store16(entry, Call(ctx, base, ustrlen, text));
        Store32(entry + 2, text);
        // Not allowed as long as nobody has said so
        Store8(check + kIsFine + i, 0);
    }
    const uint32_t count = Load32(check + kCount);
    const uint32_t language = Call(ctx, base, language_get_long_name, Load32(check + 8));
    return Call(ctx, base, XStringVerify, 0u, language, count, check + kLengths, kAnswerBytes, check + kAnswer, request);
})

// Tells how good the way to another console is.
//   In:  r3 view: who watches that console {.., +40 which one, ..}
//        r4 pingOut: gets how long a message takes there and back, in milliseconds
//        r5 packetsOut: gets how many packets are sent in a second, times ten
//        r6 speedOut: gets how much can be sent, in kilobits for each second
//        r7 percentOut: gets how much arrives, in percent
//   Out: r3 = 1 if that is known
H3_REPLACE_INT(823A0680, connection_get_numbers, {
    const uint32_t view = ctx.r3.u32, pingOut = ctx.r4.u32, packetsOut = ctx.r5.u32, speedOut = ctx.r6.u32, percentOut = ctx.r7.u32;
    constexpr uint32_t kConnectionBytes = 4328, kMostConnections = 32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t connections = Load32(Load32(kSimulationWatcher) + 8);
    if (view == 0 || connections == 0)
        return 0;
    // Is there a connection to that console, and has it been measured?
    const uint32_t which = Load32(view + 40);
    const uint32_t connection = which * kConnectionBytes + connections;
    if (which >= kMostConnections || Load32(connection + 2728) == 0 || Load8(connection + 4132) == 0 || Load32(connection + 4264) == kNone)
        return 0;
    const uint32_t arrived = Load32(connection + 3808);
    const double packetsPerSecond = Real(connection + 4144);
    const uint32_t ping = Load32(connection + 2812);
    const uint32_t bytesPerSecond = Load32(connection + 4252);
    const uint32_t sent = Load32(connection + 3544);
    // The original converts numbers by way of the stack; what it leaves there stays the same
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(arrived))));
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(sent))));
    const uint32_t percent = ToWhole(Single((Single(ToReal(arrived) / ToReal(sent))) * Real(kHundred)));
    Store32(frame.Address(0), percent);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(percent))));
    // Half is added so that the numbers are rounded, not cut off. A byte counts as 10 bits on its way
    const double half = Real(kHalf);
    Store32(pingOut, ping);
    Store32(packetsOut, ToWhole(Single(packetsPerSecond * Real(kTen) + half)));
    Store32(speedOut, uint32_t(int32_t(bytesPerSecond * 10) / 1024));
    Store32(percentOut, ToWhole(Single(ToReal(percent) + half)));
    return 1;
})

// Prepares the memory for blocks of a level that are read while it is played, and notes the blocks that are there already.
//   In:  r3 cache: the cache {.., +4 the size of a page as a shift, +8 the memory, +12 the table of pages, +16 where the memory is,
//        +20 its size, ..}
//        r4 the blocks; its functions say how much there is, and give one after the other
//        r5 place: where the blocks were
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822AACF8, stream_cache_fill, {
    const uint32_t cache = ctx.r3.u32, blocks = ctx.r4.u32, place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint64_t whole2 = ctx.r4.u64;
    GuestFrame frame(ctx, base, 64);
    // How much memory is needed? Get it.
    CallIndirect(ctx, base, Load32(Load32(blocks)), frame.Address(16), h3::native::Whole{whole2}, place);
    const uint32_t memory = Load32(cache + 8);
    const uint32_t hasMemory = CallMethod(ctx, base, memory, 0, h3::native::Whole{Load64(frame.Address(16))}, cache + 16);
    if (!True(hasMemory))
        return hasMemory;
    // How many pages is that, and how many of them fall to each entry?
    const uint32_t size = Load32(cache + 20);
    const uint32_t pageShift = Load32(cache + 4);
    const uint32_t pages = Load32(cache + 12);
    const uint32_t pageCount = ShiftRight(size, pageShift);
    Store32(pages + 56, pageCount);
    uint32_t share = kNone;
    uint32_t leftover = pageShift;
    if (pageCount != 0)
    {
        const uint32_t table = Load32(pages + 112);
        if (table != 0)
            share = DivideUnsigned(pageCount, Load32(table + 32)) << 3;
        leftover = table;
    }
    Store32(pages + 64, share);
    // Then add one block after the other. The first one is asked for here
    // (the numbers behind the first four are what stands in the registers; the function doesn't take them)
    const uint32_t functions = Load32(blocks);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    const uint32_t hasBlock = CallIndirect(ctx, base, Load32(functions + 4), blocks, frame.Address(4), frame.Address(8), frame.Address(0),
        uint32_t(uint8_t(hasMemory)), leftover, share, functions);
    if (!True(hasBlock))
        return hasBlock;
    // The function gives the number of the block, where it is, and whether it is there already
    while (true)
    {
        Call(ctx, base, stream_cache_add_block, cache, Load32(frame.Address(4)), h3::native::Whole{Load64(frame.Address(8))},
            uint32_t(Load8(frame.Address(0))), place);
        const uint32_t hasNext = CallMethod(ctx, base, blocks, 4, frame.Address(4), frame.Address(8), frame.Address(0));
        if (!True(hasNext))
            break;
    }
    return ctx.r3.u32;
})

// Script function (list_get list number): gives an object of a list.
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822BCD80, hs_list_get, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Call(ctx, base, object_list_item_at, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Call(ctx, base, hs_thread_return, thread, object);
})

// Script function (objects_can_see_object list object degrees): does somebody of the list see the object?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822BF8D8, hs_objects_can_see_object, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    const uint32_t isSeen = Call(ctx, base, list_can_see_object, Load32(arguments), Load32(arguments + 4));
    return Call(ctx, base, hs_thread_return, thread, FlagAsWord(isSeen));
})

// Script function (objects_distance_to_flag list flag): how far is the nearest object of the list from a mark of the level?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822BFA50, hs_objects_distance_to_flag, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_distance_to_flag, Load32(arguments), uint32_t(Load16(arguments + 4)));
    const double distance = ctx.f1.f64;
    return Call(ctx, base, hs_thread_return, thread, RealAsWord(distance));
})

// Script function (unit_in_vehicle unit): does somebody sit in a vehicle that can drive or fly?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C2680, hs_unit_in_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kVehicle = 1 << 1, kTurret = 5;
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    bool isInside = false;
    // Does it sit on a seat? Of what?
    if (unit != kNone && Load16(Data(ctx, unit) + 582) != 0xFFFF)
    {
        const uint32_t vehicle = Call(ctx, base, object_or_carrying_vehicle, Load32(Data(ctx, unit) + 16));
        if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, vehicle) + 3))) & kVehicle) != 0)
            isInside = Call(ctx, base, vehicle_get_physics_type, vehicle) != kTurret;
    }
    return Call(ctx, base, hs_thread_return, thread, FlagAsWord(isInside));
})

// Script function (unit_has_weapon unit weapon): does somebody carry a weapon of this kind?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C30D8, hs_unit_has_weapon, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Both must have been found by the script, or the answer is no
    const uint32_t unit = Load32(arguments), weaponTag = Load32(arguments + 4);
    const bool areFound = unit != kNone && weaponTag != kNone;
    return Call(ctx, base, hs_thread_return, thread, FlagAsWord(areFound ? Call(ctx, base, unit_has_weapon, unit, weaponTag) : 0));
})

// Script function (device_group_get group): how far is a group of doors or switches, 0 to 1?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C3EA0, hs_device_group_get, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t group = Load32(arguments);
    const double howFar = Real(TlsElement(ctx, tls::kDeviceGroups, group, 12) + 4);
    return Call(ctx, base, hs_thread_return, thread, RealAsWord(howFar));
})

// Script function (ai_living_fraction ai): which share of these characters is still alive, 0 to 1?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C6668, hs_ai_living_fraction, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double nothing = Real(kZero);
    // The function counts those who live, and says how many there were altogether
    const uint32_t living = Call(ctx, base, ai_reference_count, Load32(arguments), 0u, frame.Address(0), 0u);
    const uint32_t all = Load32(frame.Address(0));
    double share = nothing;
    // Nobody was there at all: 0.
    if (int32_t(all) > 0)
    {
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(all))));
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(living))));
        share = Single(ToReal(living) / ToReal(all));
    }
    StoreFloat(frame.Address(0), share);
    return Call(ctx, base, hs_thread_return, thread, Load32(frame.Address(0)));
})

// Script function (ai_task_status task): how does it go with a task of the AI?
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C6D80, hs_ai_task_status, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t status = Call(ctx, base, ai_task_status, Load32(arguments));
    return Call(ctx, base, hs_thread_return, thread, ShortAsWord(status));
})

// Script function (ai_vehicle_get_from_starting_location place): gives the vehicle of the character that began at this place.
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C7290, hs_ai_vehicle_get_from_starting_location, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t reference = Load32(arguments);
    uint32_t vehicle = kNone;
    // Only when it means a single place.
    if ((reference & 0xE0000000) == 0x80000000)
        vehicle = Call(ctx, base, squad_starting_location_find_object, reference);
    return Call(ctx, base, hs_thread_return, thread, vehicle);
})

// Script function (ai_combat_status ai): how much do these characters fight? The highest state of all of them counts.
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822C7CA0, hs_ai_combat_status, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t answer = frame.Address(0), search = frame.Address(16);
    Store32(answer, 0);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    // Go through all characters that are meant
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), search);
    uint32_t highest = 0;
    for (uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search); actor != 0; actor = Call(ctx, base, squad_actors_iterator_next,
        search))
        highest = std::max(Short(actor + 770), int32_t(highest));
    Store16(answer, highest);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script function (render_depth_of_field near far focus seconds): makes things that are too near or too far away less sharp, bit by bit.
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822DB890, hs_render_depth_of_field, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double near = Real(arguments), far = Real(arguments + 4), focus = Real(arguments + 8), seconds = Real(arguments + 12);
    const double least = std::bit_cast<double>(Load64(kLeastFocus)), one = std::bit_cast<double>(Load64(kDoubleOne));
    // It is on, and a script says how
    const uint32_t state = TlsSlot(ctx, tls::kDepthOfField);
    Store8(state, 1);
    Store8(state + 1, 1);
    StoreFloat(state + 8, near);
    StoreFloat(state + 12, far);
    // The distance that is sharp, as 1 / distance
    StoreFloat(state + 16, Single(one / (focus > least ? focus : least)));
    // From now on, for so many ticks
    Store32(state + 36, Load32(TlsSlot(ctx, kGameTime) + 12));
    ctx.f1.f64 = seconds;
    Call(ctx, base, game_ceil);
    Store32(state + 40, Load32(state + 36) + ToWhole(Single(ctx.f1.f64)));
    StoreFloat(state + 44, Real(kZero));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script function (render_dof_focus_depth focus): sets at which distance things are sharp.
//   In:  r3 function: the script function
//        r4 thread: the thread of the script
//        r5 isFirstCall: the thread comes here for the first time
//   Out: r3 = nothing of use
H3_REPLACE_INT(822DB980, hs_render_dof_focus_depth, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // It is kept as 1 / distance
    const double focus = Real(arguments), least = std::bit_cast<double>(Load64(kLeastFocus)), one = std::bit_cast<double>(Load64(kDoubleOne));
    StoreFloat(TlsSlot(ctx, tls::kDepthOfField) + 16, Single(one / (focus > least ? focus : least)));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})
