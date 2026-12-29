// Functions for the kinds of game rules and for changed maps ("map variants", what players build in Forge): the list of placed objects,
// how many of each kind there may be, and what goes over the network.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(821CE2E8, map_placement_initialize);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE478, multiplayer_object_note_in_map);
H3_GAME_FUNCTION(821CED38, map_variant_take_over_limits);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821CF728, map_variant_place_on_parent);
H3_GAME_FUNCTION(821D1AB0, map_variant_remove_object);
H3_GAME_FUNCTION(821D1D38, map_variant_put_marker_in_place);
H3_GAME_FUNCTION(821D1F20, map_variant_get_placement_position);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D23F0, map_variant_move_with_parent);
H3_GAME_FUNCTION(821D24C8, map_variant_reset_scenario_entries);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D2810, map_variant_scenario_to_placement);
H3_GAME_FUNCTION(821D2878, map_variant_placement_to_scenario);
H3_GAME_FUNCTION(821D2A40, map_variant_place_object);
H3_GAME_FUNCTION(821D2E28, map_variant_place_new_objects);
H3_GAME_FUNCTION(821D4480, map_variant_give_object_its_settings);
H3_GAME_FUNCTION(821D44E0, object_set_multiplayer_settings);
H3_GAME_FUNCTION(821D46A0, placement_read_settings_from_object);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821E9518, stored_file_head_write);
H3_GAME_FUNCTION(822208B0, bits_write_axes);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82250040, multiplayer_mode_object_tag);
H3_GAME_FUNCTION(8226D5E0, forge_let_go_of_index);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82272C50, forge_note_object_place);
H3_GAME_FUNCTION(82273298, forge_change_object_count);
H3_GAME_FUNCTION(822735E8, object_note_for_clean_up);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(8234B318, weapon_set_rounds);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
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

    // Places in the game's memory
    constexpr uint32_t kAlmostZero = 0x8202490C;  // 0.0001: numbers smaller than this count as 0
}

// Tells whether these rules are those of Infection (kind 10), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C2578, rules_as_infection, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 10 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Tells whether these rules are those of Territories (kind 8), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C25B0, rules_as_territories, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 8 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Tells whether these rules are those of Capture the Flag (kind 1), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C25E8, rules_as_capture_the_flag, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    // 1 is Capture the Flag
    if (kind == 1)
    {
        Store32(out, rules);
        return 1;
    }
    Store32(out, 0);
    return 0;
})

// Tells whether these rules are those of Assault (kind 9), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C2630, rules_as_assault, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    // 9 is Assault
    if (kind == 9)
    {
        Store32(out, rules);
        return 1;
    }
    Store32(out, 0);
    return 0;
})

// Tells whether these rules are those of VIP (kind 6), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C2668, rules_as_vip, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 6 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Tells whether these rules are those of Juggernaut (kind 7), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C26A0, rules_as_juggernaut, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 7 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Tells whether these rules are those of Forge (kind 5), and gives them as such.
//   In:  r3 the rules
//        r4 kind: the kind that is wanted
//        r5 out: gets the rules, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C26D8, rules_as_forge, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    // 5 is Forge
    if (kind == 5)
    {
        Store32(out, rules);
        return 1;
    }
    Store32(out, 0);
    return 0;
})

// Gives the name of Territories in the menus (function 0 of its rules).
//   Out: r3 = 807, the number of the text "variant_territories"
// (name unconfirmed)
H3_REPLACE_INT(821C25A0, territories_rules_get_name, {
    return 807;
})

// Gives the description of Territories in the menus (function 1 of its rules).
//   Out: r3 = 808, the number of the text "variant_territories_description"
// (name unconfirmed)
H3_REPLACE_INT(821C25A8, territories_rules_get_description, {
    return 808;
})

// Gives the name of Capture the Flag in the menus (function 0 of its rules).
//   Out: r3 = 797, the number of the text "variant_ctf"
// (name unconfirmed)
H3_REPLACE_INT(821C25D8, capture_the_flag_rules_get_name, {
    return 797;
})

// Gives the description of Capture the Flag in the menus (function 1 of its rules).
//   Out: r3 = 798, the number of the text "variant_ctf_description"
// (name unconfirmed)
H3_REPLACE_INT(821C25E0, capture_the_flag_rules_get_description, {
    return 798;
})

// Gives the name of Assault in the menus (function 0 of its rules).
//   Out: r3 = 809, the number of the text "variant_assault"
// (name unconfirmed)
H3_REPLACE_INT(821C2620, assault_rules_get_name, {
    return 809;
})

// Gives the description of Assault in the menus (function 1 of its rules).
//   Out: r3 = 810, the number of the text "variant_assault_description"
// (name unconfirmed)
H3_REPLACE_INT(821C2628, assault_rules_get_description, {
    return 810;
})

// Gives the name of VIP in the menus (function 0 of its rules).
//   Out: r3 = 813, the number of the text "variant_vip"
// (name unconfirmed)
H3_REPLACE_INT(821C2658, vip_rules_get_name, {
    return 813;
})

// Gives the description of VIP in the menus (function 1 of its rules).
//   Out: r3 = 814, the number of the text "variant_vip_description"
// (name unconfirmed)
H3_REPLACE_INT(821C2660, vip_rules_get_description, {
    return 814;
})

// Gives the name of Juggernaut in the menus (function 0 of its rules).
//   Out: r3 = 805, the number of the text "variant_juggernaut"
// (name unconfirmed)
H3_REPLACE_INT(821C2690, juggernaut_rules_get_name, {
    return 805;
})

// Gives the description of Juggernaut in the menus (function 1 of its rules).
//   Out: r3 = 806, the number of the text "variant_juggernaut_description"
// (name unconfirmed)
H3_REPLACE_INT(821C2698, juggernaut_rules_get_description, {
    return 806;
})

// Gives the name of Forge in the menus (function 0 of its rules).
//   Out: r3 = 815, the number of the text "variant_sandbox"
// (name unconfirmed)
H3_REPLACE_INT(821C26C8, forge_rules_get_name, {
    return 815;
})

// Gives the description of Forge in the menus (function 1 of its rules).
//   Out: r3 = 816, the number of the text "variant_sandbox_description"
// (name unconfirmed)
H3_REPLACE_INT(821C26D0, forge_rules_get_description, {
    return 816;
})

// Tells how many points win a round of Capture the Flag and Assault (function 7 of the rules; the other kinds of games give 0).
//   In:  r3 the rules
//   Out: r3 = the points
// (name unconfirmed)
H3_REPLACE_INT(821C2610, capture_the_flag_rules_get_points_to_win, {
    const uint32_t rules = ctx.r3.u32;
    return SignedShort(rules + 440);
})

// Finds a player in the list of the game's options, by the player's own number and that of the console.
//   In:  r3 player: the player's number, 8 bytes
//        r4 console: the console's number, 6 bytes
//   Out: r3 = 0 to 15, or kNone
H3_REPLACE_INT(821C2700, game_options_find_player, {
    const uint32_t player = ctx.r3.u32, console = ctx.r4.u32;
    // 16 places with 296 bytes each: {-8 is there a player, +0 the console's number, +6 the player's number}
    uint32_t entry = TlsSlot(ctx, kGame) + 0xE5A8;
    for (uint32_t index = 0; index < 16; ++index)
    {
        if (Load8(entry - 8) != 0)
        {
            const uint32_t playerDifference = CompareBytes(player, entry + 6, 8);
            // Several players can sit at one console, so both numbers must be the same
            if (playerDifference == 0)
            {
                const uint32_t consoleDifference = CompareBytes(console, entry, 6);
                if (consoleDifference == 0)
                    return index;
            }
        }
        entry = entry + 296;
    }
    return kNone;
})

// Writes the rules of a game into a message: the kind, and then what that kind has to tell.
//   In:  r3 the rules
//        r4 the message
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821C2878, rules_write_to_network, {
    const uint32_t rules = ctx.r3.u32, message = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, message, Load32(rules), 4u);
    if (Load32(rules) == 0)
        return message;
    const uint32_t writeRules = Load32(Load32(rules + 4) + 16);
    return CallIndirect(ctx, base, writeRules, rules + 4, message, 0u, 0u, 0u, 0u, 0u, writeRules);
})

// Forge: makes the marker of a thing of the map: a small piece of scenery that shows where the thing belongs, also when somebody has
// carried it away. Its object number is at +8 of the thing's entry.
//   In:  r3 placement: the number of the thing's entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821CE628, forge_make_marker, {
    constexpr uint32_t kMarkerScale = 0x82022518;  // 0.3
    const uint32_t placement = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228);
    if (int32_t(kind) < 1)
        return placement;
    if (int32_t(kind) > 10)
        return placement;
    const uint32_t engine = Load32(kGameEngines + (kind << 2));
    if (engine == 0)
        return 0;
    const uint32_t kindOfGame = CallMethod(ctx, base, engine, 0);
    // 5 is Forge. In all other kinds of games there are no markers
    if (kindOfGame != 5)
        return kindOfGame;
    if (placement == kNone)
        return kindOfGame;
    Call(ctx, base, map_placement_construct, frame.Address(0));
    const uint32_t object = Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, placement, frame.Address(0));
    const uint32_t quota = Load32(frame.Address(12));
    const double zero = Real(kZero);
    // Things with a price below 0 get no marker
    if (quota != kNone && Real(quota * 12 + TlsSlot(ctx, tls::kGameEngineGlobals) + 54220) < zero)
        return object;
    if ((uint32_t(Load8(Data(ctx, Load32(frame.Address(4))) + 154))) == 6)
        return object;
    const uint32_t oldMarker = Load32(frame.Address(8));
    // The old marker goes away first
    if (oldMarker != kNone)
        Call(ctx, base, object_delete, oldMarker);
    Store16(frame.Address(436), 0);
    Store8(frame.Address(443), 0);
    // Make the other object in its place
    const uint32_t markerTag = Call(ctx, base, multiplayer_mode_object_tag, 1u);
    Call(ctx, base, object_description_begin, frame.Address(96), markerTag, kNone, 0u);
    const uint32_t newMarker = Call(ctx, base, object_new, frame.Address(96));
    Store32(frame.Address(8), newMarker);
    if (newMarker == kNone)
        return newMarker;
    ctx.f1.f64 = Real(kMarkerScale);
    ctx.f2.f64 = zero;
    // 0.3 of its real size, at once
    Call(ctx, base, object_set_scale, newMarker, 0u, 0u, 1u);
    // Write it into the changed map
    const uint32_t done = Call(ctx, base, map_variant_set_entry, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, placement, frame.Address(0), 0u);
    Store16(Data(ctx, newMarker) + 24, placement);
    // +416 (+296 of the map): are the markers shown now? Otherwise this one is hidden, too
    if (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 416) != 0)
        return done;
    return Call(ctx, base, object_set_hidden, newMarker, 1u);
})

// Turns the settings that a thing has in a changed map into the form that the level itself has them in. See map_placement_initialize.
//   In:  r3 source: the settings in the changed map: {+0 for which kinds of games, +2 bits, +3 team, +4 channel or spare clips, +5 seconds until
//        it comes back, +7 shape of its area, +8 the size of the area}
//        r4 out: the same as in the level (52 bytes)
// (name unconfirmed)
H3_REPLACE_INT(821CE7E8, map_placement_settings_to_level_form, {
    const uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(out + 4, Load16(source));
    const uint32_t bits = Load8(source + 2);
    // 4: for games in which both teams do the same, 8: for games with an attacker and a defender. The level says 0 for both
    // kinds, 1 for the first and 2 for the second
    const bool isSymmetric = (bits & 4) != 0, isAsymmetric = (bits & 8) != 0;
    Store32(out, !isSymmetric ? 2 : !isAsymmetric ? 1 : 0);
    // 1: only one of them is there at a time; 2: it isn't there at the beginning
    Store8(out + 11, (Load8(out + 11) & ~3u) | (bits & 3));
    // 9 is nobody
    const uint32_t team = Load8(source + 3);
    if (team != 9)
        Store16(out + 6, team);
    Store8(out + 18, Load8(source + 4));
    Store8(out + 8, Load8(source + 4));
    Store16(out + 12, Load8(source + 5));
    Store8(out + 17, Load8(source + 7));
    // The size of the area, for example of a hill
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(out + 32 + i * 4, Real(source + 8 + i * 4));
    return ctx.r3.u32;
})

// Copies the first part of a changed map (names, who made it) and clears what is behind the end of each text there, so that equal maps
// have equal bytes.
//   In:  r3 out: where to put it, 248 bytes
//        r4 the details
//   Out: r3 = the address of the last text
// (name unconfirmed)
H3_REPLACE_INT(821CEBA0, map_variant_copy_details_cleanly, {
    const uint32_t out = ctx.r3.u32, details = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    const auto CopyName = [&](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < 16; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
    };
    Call(ctx, base, memory_copy, out, details, 248u);
    // +8 the name, 16 letters of two bytes: copy it away, clear its place, and copy it back
    const uint32_t name = out + 8;
    CopyName(frame.Address(0), name);
    for (uint32_t i = 0; i < 32; i += 8)
        Store64(name + i, 0);
    Store16(frame.Address(30), 0);
    CopyName(name, frame.Address(0));
    Store16(name + 30, 0);
    // +40 the description, 128 letters of one byte
    const uint32_t description = out + 40;
    Call(ctx, base, csstrncpy, frame.Address(32), description, 128u);
    Store8(frame.Address(159), 0);
    Call(ctx, base, memory_fill, description, 0u, 128u);
    Call(ctx, base, csstrncpy, description, frame.Address(32), 128u);
    Store8(description + 127, 0);
    // +168 who made it, 16 letters
    const uint32_t maker = out + 168;
    Call(ctx, base, csstrncpy, frame.Address(0), maker, 16u);
    Store64(maker, 0);
    Store64(maker + 8, 0);
    Store8(frame.Address(15), 0);
    Call(ctx, base, csstrncpy, maker, frame.Address(0), 16u);
    Store8(maker + 15, 0);
    // No number of its own yet, and it isn't one of the maps that come with the game (+297)
    Store64(out, 0);
    Store8(out + 297, 0);
    return maker;
})

// Compares how many objects of each kind two changed maps allow, and brings the numbers into order: at least, at most, and what the
// level can have.
//   In:  r3 variant: the changed map; is changed
//        r4 other: the one to compare with
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(821CED38, map_variant_take_over_limits, {
    const uint32_t variant = ctx.r3.u32, other = ctx.r4.u32;
    // 256 kinds, 12 bytes each: {the tag, +4 at least, +5 at most, +6 how many there are, +7 how many can be, +8 the price}
    constexpr uint32_t kKindCount = 254, kKinds = 54092, kKindSize = 12, kMostKinds = 256, kLeast = 4, kMost = 5, kPlaced = 6, kPossible = 7;
    if (Short(other + kKindCount) <= 0)
        return variant;
    for (uint32_t at = kKinds; at < kKinds + kMostKinds * kKindSize; at += kKindSize)
    {
        // The other map's "at most", but not less than there are, and not more than there can be
        const uint32_t placed = Load8(variant + at + kPlaced), possible = Load8(variant + at + kPossible);
        const uint32_t most = std::max<uint32_t>(Load8(other + at + kMost), placed);
        Store8(variant + at + kMost, std::min<uint32_t>(most, possible));
        // Its "at least", but not more than there are
        Store8(variant + at + kLeast, std::min<uint32_t>(Load8(other + at + kLeast), placed));
    }
    return variant - other;
})

// Makes the changed map and the objects in the level fit together: every object belongs to an entry of the map, and entries whose object
// is gone are corrected. At the end the numbers for each kind of object are worked out anew.
//   In:  r3 variant: the changed map
// (name unconfirmed)
H3_REPLACE_INT(821CEF80, map_variant_match_with_level, {
    constexpr uint32_t kUsualForward = 0x8203AACC, kUsualUp = 0x8203AAE4;  // three floats each
    constexpr uint32_t kScenery = 6, kCrate = 10, kVehicle = 1, kWeapon = 2, kEquipment = 3, kFromTheSky = 4;
    constexpr uint32_t kEntriesOfLevel = 250, kAllEntries = 252, kEntries = 304, kEntryBytes = 84, kMostEntries = 640;  // of a changed map
    // The first word of an entry: these say whether it is used at all; then the bits: 1 changed, 2 left out, 3 the level's own, 5 taken away
    constexpr uint32_t kIsUsed = 0x3FF, kIsChanged = 2, kIsLeftOut = 4, kIsOfLevel = 8, kIsTakenAway = 0x20;
    // How many objects of each kind there may be: 256 times {least (byte), +1 most, +2 how many there are, +3 how many are allowed}
    constexpr uint32_t kLimits = 54096, kKinds = 256, kLimitBytes = 12;
    constexpr uint32_t kGameMap = 1184;  // the changed map of the running game, in the state of the game
    const uint32_t variant = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t search = frame.Address(32), foundObject = frame.Address(52);
    const auto Entry = [&](uint32_t number) { return variant + kEntries + number * kEntryBytes; };
    const auto ForgeRuns = [&] { return True(Call(ctx, base, forge_is_running)); };

    // First go over all objects. Scenery, crates, vehicles, weapons and equipment count here
    const auto GiveEntry = [&](uint32_t object, uint32_t number) {
        const uint32_t bits = Load16(Entry(number)), holder = Load32(Entry(number) + 4);
        const bool isInUse = (bits & kIsUsed) != 0 && (bits & (kIsLeftOut | kIsTakenAway)) == 0;
        // Another object has it. In the forge that one stays, otherwise the new one takes its place
        if (isInUse && holder != object && holder != kNone)
        {
            if (ForgeRuns())
            {
                Call(ctx, base, object_delete, object);
                return;
            }
            Call(ctx, base, map_variant_remove_object, variant, number, 2u);
        }
        if (!isInUse || holder != object)
            Call(ctx, base, multiplayer_object_note_in_map, object, number, 1u);
        Call(ctx, base, object_note_for_clean_up, object);
    };
    BeginObjectSearch(search, kNone);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search), type = Load8(data + 154), ofLevel = SignedShort(data + 22);
        if (type != kScenery && type != kCrate && type != kVehicle && type != kWeapon && type != kEquipment)
            continue;
        // The object has no entry yet: does one of the level's own entries fit?
        uint32_t number = SignedShort(data + 24);
        if (number == kNone && ofLevel != kNone)
            number = Call(ctx, base, map_variant_scenario_to_placement, variant, type, ofLevel);
        const uint32_t object = Load32(foundObject);
        if (number != kNone)
        {
            GiveEntry(object, number);
            continue;
        }
        // No entry at all: delete it, unless something needs it (+16 what carries it, +155 where it comes from)
        const bool isNeeded = True(Call(ctx, base, object_involves_player, object));
        if (!isNeeded && Load32(data + 16) == kNone && Load8(data + 155) != kFromTheSky)
            Call(ctx, base, object_delete, object);
    }

    // Now go over all entries
    for (uint32_t i = 0; int32_t(i) < Short(variant + kAllEntries); ++i)
    {
        const uint32_t entry = Entry(i), bits = Load16(entry), object = Load32(entry + 4), forward = entry + 28, up = entry + 40;
        if ((bits & kIsUsed) == 0)
        {
            Call(ctx, base, map_placement_initialize, entry);
            continue;
        }
        // An object of the level that is no longer one: remove it
        if ((bits & kIsOfLevel) != 0 && (bits & kIsTakenAway) == 0 && object != kNone && Load16(Data(ctx, object) + 22) == 0xFFFF)
        {
            Call(ctx, base, map_variant_remove_object, variant, i, 2u);
            Call(ctx, base, object_delete, object);
            Call(ctx, base, network_note_map_place_change, i, 2u, 0u);
            continue;
        }
        if ((bits & kIsChanged) != 0 || object != kNone)
        {
            // The directions must be right; otherwise take those of the object, or the usual ones
            const uint32_t goodForward = frame.Address(0), goodUp = frame.Address(16);
            if (object != kNone)
                Call(ctx, base, object_get_orientation, object, goodForward, goodUp);
            else
            {
                Copy(goodForward, kUsualForward, 12);
                Copy(goodUp, kUsualUp, 12);
            }
            if (!True(Call(ctx, base, vectors_are_perpendicular_units, forward, up)))
            {
                Copy(forward, goodForward, 12);
                Copy(up, goodUp, 12);
                Call(ctx, base, network_note_map_place_change, i, 1u, 0u);
            }
            // In the forge an entry without object is free, or it only keeps its kind of object (+12)
            if (ForgeRuns() && (Load16(entry) & kIsOfLevel) == 0 && Load32(entry + 4) == kNone)
            {
                if (Load32(entry + 12) == kNone)
                    Call(ctx, base, map_placement_initialize, entry);
                else
                    Store16(entry, Load16(entry) | 1);
            }
        }
        if (Load32(entry + 4) == kNone)
            continue;
        // Forget the settings of the entry, and read them from the object
        Store16(entry + 60, 0);
        Store8(entry + 62, 12);
        Store8(entry + 63, 9);
        for (uint32_t at = 64; at < 68; ++at)
            Store8(entry + at, 0);
        for (uint32_t at = 68; at < 84; at += 4)
            StoreFloat(entry + at, Real(kZero));
        Call(ctx, base, placement_read_settings_from_object, entry);
    }
    Call(ctx, base, map_variant_place_new_objects, TlsSlot(ctx, kGame) + kGameMap);
    if (ForgeRuns())
        Call(ctx, base, map_variant_place_new_objects, variant);

    // Count the objects of each kind again. One more than allowed goes away
    for (uint32_t i = 0; i < kKinds; ++i)
        Store8(variant + kLimits + i * kLimitBytes + 2, 0);
    for (uint32_t i = 0; int32_t(i) < Short(variant + kAllEntries); ++i)
    {
        const uint32_t entry = Entry(i), bits = Load16(entry), kind = Load32(entry + 12);
        if ((bits & kIsUsed) == 0 || kind == kNone || (bits & (kIsLeftOut | kIsTakenAway)) != 0)
            continue;
        const uint32_t limit = variant + kLimits + kind * kLimitBytes, count = Load8(limit + 2);
        if (count < Load8(limit + 3))
        {
            Store8(limit + 2, count + 1);
            continue;
        }
        if (Load32(entry + 4) != kNone)
            Call(ctx, base, object_delete_at_once, Load32(entry + 4));
        Call(ctx, base, map_variant_remove_object, variant, i, 2u);
        Store8(limit + 2, count);
    }
    // Correct the limits: the most can't be less than there are, nor more than allowed, and the least not more than there are
    for (uint32_t i = 0; i < kKinds; ++i)
    {
        const uint32_t limit = variant + kLimits + i * kLimitBytes;
        const uint32_t least = Load8(limit), most = Load8(limit + 1), count = Load8(limit + 2), allowed = Load8(limit + 3);
        Store8(limit + 1, std::min(std::max(most, count), allowed));
        Store8(limit, std::min(least, count));
    }
    Call(ctx, base, map_variant_reset_scenario_entries, variant);

    // Put the level's own objects back where the changed map wants them
    if (True(Call(ctx, base, map_variant_is_valid, TlsSlot(ctx, kGame) + kGameMap)) && !ForgeRuns())
        for (uint32_t i = 0; int32_t(i) < Short(variant + kEntriesOfLevel); ++i)
        {
            const uint32_t object = Load32(Entry(i) + 4);
            if (object == kNone)
                continue;
            const uint32_t data = Data(ctx, object), wanted = TlsSlot(ctx, kGame) + kGameMap + kEntries + i * kEntryBytes;
            if (Load8(data + 154) != kScenery || i >= kMostEntries || (Load16(wanted) & kIsChanged) == 0)
                continue;
            // An entry: {.., +16 the place, +28 forward, +40 up}
            const bool isCarried = Load32(data + 16) != kNone;
            if (isCarried)
                Call(ctx, base, objects_detach, object);
            Call(ctx, base, object_move_and_tell, Load32(Entry(i) + 4), wanted + 16, wanted + 28, wanted + 40, 0u, 0u);
            if (isCarried)
                Call(ctx, base, map_variant_place_on_parent, variant, i);
        }

    // Take the limits over into the map of the running game
    if (!ForgeRuns() && Load8(TlsSlot(ctx, kGame) + 1481) == 0)
    {
        const uint32_t gameMap = TlsSlot(ctx, kGame) + kGameMap;
        if (True(Call(ctx, base, map_variant_is_valid, gameMap)))
            Call(ctx, base, map_variant_take_over_limits, variant, gameMap);
    }
    return ctx.r3.u32;
})

// Puts an object of the changed map back on the thing that it was placed on, such as a lift, and lets it move together with that.
//   In:  r3 variant: the changed map
//        r4 placement: the number of the placed object
// (name unconfirmed)
H3_REPLACE_INT(821CF728, map_variant_place_on_parent, {
    constexpr uint32_t kZeroVectorY = 0x8203AA94, kZeroVectorZ = 0x8203AA98;
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t isValid = Call(ctx, base, map_variant_is_valid, variant);
    if (!True(isValid))
        return isValid;
    // Another machine decides
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return isValid;
    const uint32_t offset = placement * 84;
    const uint32_t entry = offset + variant;
    if ((uint32_t(Load16(entry + 304)) & 0x3FF) == 0)
        return isValid;
    const uint32_t object = Load32(entry + 308);
    if (object == kNone)
        return isValid;
    const uint32_t parent = Call(ctx, base, object_find_by_placement, entry + 356);
    if (parent == kNone)
        return parent;
    // Where the other thing is, and how it is turned
    const uint32_t objectData = Data(ctx, object);
    Call(ctx, base, object_get_origin, parent, frame.Address(16));
    const uint32_t parentData = Data(ctx, parent);
    Call(ctx, base, memory_copy, frame.Address(64), SignedShort(parentData + 316) + parentData, 52u);
    Store32(frame.Address(104), Load32(kZeroVector));
    const uint32_t zeroZ = Load32(kZeroVectorZ);
    Store32(frame.Address(108), Load32(kZeroVectorY));
    Store32(frame.Address(112), zeroZ);
    // The place that belongs to that
    Call(ctx, base, matrix4x3_transform_point, frame.Address(64), entry + 320, frame.Address(0));
    Call(ctx, base, matrix4x3_transform_vector, frame.Address(64), entry + 332, frame.Address(48));
    Call(ctx, base, matrix4x3_transform_vector, frame.Address(64), entry + 344, frame.Address(32));
    const double offsetY = Real(frame.Address(4));
    const double offsetZ = Real(frame.Address(8));
    StoreFloat(frame.Address(0), Single(Real(frame.Address(16)) + -Real(frame.Address(0))));
    StoreFloat(frame.Address(4), Single(Real(frame.Address(20)) + -offsetY));
    StoreFloat(frame.Address(8), Single(Real(frame.Address(24)) + -offsetZ));
    // Put the object there
    Call(ctx, base, object_move_and_tell, object, frame.Address(0), frame.Address(48), frame.Address(32), 0u, 0u);
    const uint32_t isAwake = Call(ctx, base, object_changed, Load32(entry + 308), 6u);
    // Shall it be fixed to the other thing (bit 0x200)?
    if (((uint32_t(Load16(entry + 304)) >> 9) & 1) == 0)
        return isAwake;
    Call(ctx, base, object_attach_to_bone, parent, Load32(entry + 308), 0u);
    Store32(objectData + 4, Load32(objectData + 4) | 0x4000000);
    return Call(ctx, base, object_changed, Load32(entry + 308), 2048u);
})

// Finds the entry that says how many objects of a certain kind a changed map may have.
//   In:  r3 variant: the changed map; +254 how many entries
//        r4 definition: the tag of the object
//   Out: r3 = the number of the entry, or kNone
H3_REPLACE_INT(821CFE20, map_variant_find_quota, {
    const uint32_t variant = ctx.r3.u32, definition = ctx.r4.u32;
    const uint32_t count = SignedShort(variant + 254);
    if (int32_t(count) <= 0)
        return kNone;
    // 12 bytes for each kind of thing, from +54092 on, the tag first
    uint32_t entry = variant + 0xD34C;
    for (uint32_t quota = 0; int32_t(quota) < int32_t(count); ++quota)
    {
        if (Load32(entry) == definition)
            return quota;
        entry = entry + 12;
    }
    // The map has no such kind
    return kNone;
})

// Is called when an object goes away, so that the changed map forgets it. It can be a thing of the map or only the marker of one.
//   In:  r3 variant: the changed map
//        r4 the object
// (name unconfirmed)
H3_REPLACE_INT(821CFE70, map_variant_object_is_deleted, {
    const uint32_t variant = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectData = Data(ctx, object);
    const uint32_t placement = SignedShort(objectData + 24);
    if (placement == kNone)
        return placement;
    const uint32_t offset = placement * 84;
    const uint32_t entry = offset + variant;
    // Only the marker (+312): the thing itself (+308) stays
    if (Load32(entry + 312) == object)
    {
        Store32(entry + 312, kNone);
        Store16(objectData + 24, kNone);
        return placement;
    }
    // This machine decides: take the entry away
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
        return Call(ctx, base, map_variant_remove_object, variant, placement, 0u);
    ctx.f1.f64 = Real(kZero);
    const uint32_t done = Call(ctx, base, forge_let_go_of_index, placement, 0u, 0u);
    Store32(SignedShort(objectData + 24) * 84 + variant + 308, kNone);
    return done;
})

// Writes a whole changed map into a message: details, then each placed object with only as many bits as it needs, then the lists by type
// and the limits.
//   In:  r3 variant: the changed map
//        r4 the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821CFF58, map_variant_write_to_network, {
    const uint32_t variant = ctx.r3.u32, message = ctx.r4.u32;
    constexpr uint32_t kLongest = 0x82035AD0;  // 60
    constexpr uint32_t kEntryBytes = 84, kTypes = 14;
    enum Shape : uint32_t
    {
        kBall = 1,
        kTower = 2,
        kBox = 3
    };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, stored_file_head_write, variant, message);
    // The version, a checksum, how many entries (+250 from the level, +252 all), how many limits, the level, and its bounds
    Call(ctx, base, bitstream_write_bits, message, SignedShort(variant + 248), 8u);
    Call(ctx, base, bitstream_write_bits, message, Load32(variant + 300), 32u);
    Call(ctx, base, bitstream_write_bits, message, SignedShort(variant + 250), 10u);
    Call(ctx, base, bitstream_write_bits, message, SignedShort(variant + 252), 10u);
    Call(ctx, base, bitstream_write_bits, message, SignedShort(variant + 254), 9u);
    Call(ctx, base, bitstream_write_bits, message, Load32(variant + 256), 32u);
    Call(ctx, base, bitstream_write_bool, message, uint32_t(Load8(variant + 297)));
    const uint32_t bounds = variant + 260;
    Call(ctx, base, bitstream_write_memory, message, bounds, 192u);
    Call(ctx, base, bitstream_write_bits, message, Load32(variant + 284), 4u);
    Call(ctx, base, bitstream_write_memory, message, variant + 288, 32u);
    Call(ctx, base, bitstream_write_memory, message, variant + 292, 32u);
    // The entries {(2 bytes) bits, .., +12 which thing, +16 the place, +28 forward, +40 up, +52 on which other thing it stands, 8 bytes, +60 the
    // settings, 24 bytes: see map_placement_settings_to_level_form}
    for (uint32_t i = 0; int32_t(i) < Short(variant + 252); ++i)
    {
        const uint32_t entry = variant + 304 + i * kEntryBytes, settings = entry + 60;
        // A 0 for an entry that isn't used
        const bool isUsed = (Load16(entry) & 0x3FF) != 0;
        Call(ctx, base, bitstream_write_bool, message, isUsed ? 1u : 0u);
        if (!isUsed)
            continue;
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load16(entry)), 16u);
        Call(ctx, base, bitstream_write_bits, message, Load32(entry + 12), 32u);
        // On which other thing it stands
        const bool isOnOther = (Load16(entry) & 0x100) != 0;
        Call(ctx, base, bitstream_write_bool, message, isOnOther ? 1u : 0u);
        if (isOnOther)
            Call(ctx, base, bitstream_write_memory, message, entry + 52, 64u);
        // A 0 when it is as in the level: it came with it (the first ones), and nobody has changed it (bit 2)
        const bool isChanged = (Load16(entry) & 2) != 0 || int32_t(i) >= Short(variant + 250);
        Call(ctx, base, bitstream_write_bool, message, isChanged ? 1u : 0u);
        if (!isChanged)
            continue;
        // Place (16 bits for each part), directions, and settings
        Call(ctx, base, bitstream_write_point, message, entry + 16, 16u, 0u, bounds);
        Call(ctx, base, bits_write_axes, message, 0u, entry + 28, entry + 40);
        Call(ctx, base, bitstream_write_bits, message, Signed8(Load8(settings + 6)), 8u);
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load8(settings + 2)), 8u);
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load16(settings)), 16u);
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load8(settings + 4)), 8u);
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load8(settings + 5)), 8u);
        Call(ctx, base, bitstream_write_bits, message, uint32_t(Load8(settings + 3)), 8u);
        Call(ctx, base, bitstream_write_bits, message, Signed8(Load8(settings + 7)), 8u);
        // The size of its area: a length from 0 to 60 has 16 bits. A ball has one, a round tower three, a box four
        const auto WriteLength = [&](uint32_t at) {
            ctx.f1.f64 = Real(settings + at);
            ctx.f2.f64 = Real(kZero);
            ctx.f3.f64 = Real(kLongest);
            const uint32_t packed = Call(ctx, base, real_quantize, message, 0u, 0u, 16u, 0u, 0u);
            Call(ctx, base, bitstream_write_bits, message, packed, 16u);
            Store32(message + 48, Load32(message + 48) + 16);
        };
        const uint32_t shape = Load8(settings + 7);
        if (shape >= kBall && shape <= kBox)
            WriteLength(8);
        if (shape == kBox)
            WriteLength(12);
        if (shape == kTower || shape == kBox)
        {
            WriteLength(16);
            WriteLength(20);
        }
    }
    // Where the entries of each type of object begin
    for (uint32_t type = 0; type < kTypes; ++type)
        Call(ctx, base, bitstream_write_bits, message, SignedShort(variant + 0xD330 + type * 2) + 1, 9u);
    // How many of each kind there may be
    for (uint32_t i = 0; int32_t(i) < Short(variant + 254); ++i)
        Call(ctx, base, bitstream_write_memory, message, variant + 0xD34C + i * 12, 96u);
    return message;
})

// Tells whether an object that the makers of a level have placed is still there in the changed map, and gives the settings that it has
// there.
//   In:  r3 variant: the changed map
//        r4 type: the type of the object
//        r5 index: its number among those of its type
//        r6 settingsOut: gets the settings of the entry (24 bytes, see map_placement_initialize), or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821D0E00, map_variant_scenario_object_is_kept, {
    const uint32_t variant = ctx.r3.u32, type = ctx.r4.u32, index = ctx.r5.u32, settingsOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, map_variant_is_valid, variant)))
        return 1;
    // +0xD330: two bytes for each type of object, the number of its first entry
    const uint32_t firstOfType = SignedShort(variant + 0xD330 + type * 2);
    if (firstOfType == kNone)
        return 1;
    // 84 bytes for each entry {+0 the bits: 4 the map has nothing to say about it, 0x20 it was taken away, .., +60 the settings}
    const uint32_t entry = variant + 304 + (firstOfType + index) * 84, bits = Load16(entry);
    if ((bits & 0x3FF) == 0 || (bits & 4) != 0)
        return 1;
    if (settingsOut != 0)
        Copy(settingsOut, entry + 60, 24);
    return (bits & 0x20) == 0 ? 1 : 0;
})

// Counts how many objects of one kind a changed map has now, and corrects the numbers in the list.
//   In:  r3 variant: the changed map
//        r4 kind: the number of the kind in the list
//        r5 onlyTell: 1: don't change anything, but tell what the difference is
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821D0F88, map_variant_count_kind, {
    constexpr uint32_t kEntriesOfLevel = 250, kAllEntries = 252, kEntries = 304, kEntryBytes = 84;  // of a changed map
    constexpr uint32_t kFirstOfType = 54064, kObjectTypes = 14;  // where the entries of each type of object begin, or -1
    constexpr uint32_t kTags = 54092, kLimitBytes = 12;  // for each kind: {the tag, +4 least, +5 most, +6 how many there are, +7 how many can be}
    constexpr uint32_t kIsUsed = 0x3FF, kIsTakenAway = 0x20, kIsUnwanted = 0x40;  // the bits of an entry
    const uint32_t variant = ctx.r3.u32, kind = ctx.r4.u32;
    const bool onlyTells = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 32);
    // Only the machine that decides counts
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return kind;
    const int32_t entriesOfLevel = Short(variant + kEntriesOfLevel), allEntries = Short(variant + kAllEntries);
    const uint32_t limit = variant + kTags + kind * kLimitBytes, type = SignedShort(TagData(Load32(limit)));
    const auto FirstOfType = [&](uint32_t objectType) { return Short(variant + kFirstOfType + objectType * 2); };
    // Where do the entries of this type of object end? At the first one of the next type that has some
    int32_t end = entriesOfLevel;
    for (uint32_t later = type + 1; int32_t(later) < int32_t(kObjectTypes); ++later)
        if (FirstOfType(later) != -1)
        {
            end = FirstOfType(later);
            break;
        }

    // Count those that came with the level, and then those that players have added
    uint8_t count = 0;
    const auto Counts = [&](int32_t number, uint32_t unwantedBits) {
        const uint32_t entry = variant + kEntries + uint32_t(number) * kEntryBytes, bits = Load16(entry);
        return Load32(entry + 12) == kind && (bits & kIsUsed) != 0 && (bits & unwantedBits) == 0;
    };
    for (int32_t i = FirstOfType(type); i < end; ++i)
        count += Counts(i, kIsTakenAway | kIsUnwanted) ? 1 : 0;
    for (int32_t i = entriesOfLevel; i < allEntries; ++i)
        count += Counts(i, 0) ? 1 : 0;

    const uint32_t countBefore = Load8(limit + 6);
    if (countBefore == count)
        return kind;
    if (onlyTells)
        return Call(ctx, base, forge_change_object_count, kind, count - countBefore);
    // Write it down. The most can't be less than there are, nor more than can be, and the least not more than there are
    Store8(limit + 6, count);
    Store8(limit + 5, std::min<uint32_t>(std::max<uint32_t>(Load8(limit + 5), count), Load8(limit + 7)));
    Store8(limit + 4, std::min<uint32_t>(Load8(limit + 4), count));
    return kind;
})

// Puts an object of the level at the place where the changed map wants it, right after it was made.
//   In:  r3 variant: the changed map
//        r4 the object
//   Out: r3 = 1 if the map has something to say about it
// (name unconfirmed)
H3_REPLACE_INT(821D18F0, map_variant_move_scenario_object, {
    const uint32_t variant = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectData = Data(ctx, object);
    const uint32_t type = Load8(objectData + 154);
    // 6 scenery, 10 crates, 1 vehicles, 2 weapons, 3 equipment: only these can be in a changed map
    const uint32_t isKnownType = Signed8(type) == 6 || Signed8(type) == 10
        || Signed8(type) == 1 || Signed8(type) == 2
        || Signed8(type) == 3 ? 1u : 0u;
    if (!True(isKnownType))
        return 0;
    const uint32_t firstOfType = SignedShort(((Signed8(type) + 0x6998) << 1) + variant);
    if (firstOfType == kNone)
        return 0;
    const uint32_t index = SignedShort(objectData + 22);
    const uint32_t placement = index + firstOfType;
    const uint32_t offset = placement * 84;
    const uint32_t entry = offset + variant;
    // Bit 2: a player has changed this entry
    if (((uint32_t(Load16(entry + 304)) >> 1) & 1) == 0)
        return 0;
    // Only if it isn't fixed to something else
    if (object == kNone)
        Call(ctx, base, object_move_and_tell, object, entry + 320, entry + 332, entry + 344, 0u, 0u);
    else
    {
        uint32_t parent = object;
        uint32_t top = 0;
        do
        {
            top = parent;
            parent = Load32(Data(ctx, parent) + 16);
        } while (parent != kNone);
        if (top == object)
            Call(ctx, base, object_move_and_tell, object, entry + 320, entry + 332, entry + 344, 0u, 0u);
    }
    Call(ctx, base, map_variant_give_object_its_settings, variant, placement, object);
    return 1;
})

// Notes in the changed map that an object of the level isn't there any more.
//   In:  r3 variant: the changed map
//        r4 type: the type of the object
//        r5 index: its number among those of its type
//        r6 settings: its settings (24 bytes), which are kept for the time when it comes back, or 0
// (name unconfirmed)
H3_REPLACE_INT(821D1A18, map_variant_remove_scenario_object, {
    const uint32_t variant = ctx.r3.u32, type = ctx.r4.u32, index = ctx.r5.u32, settings = ctx.r6.u32;
    // 6 scenery, 10 crates, 1 vehicles, 2 weapons, 3 equipment
    if (!(type == 6 || type == 10 || type == 1 || type == 2 || type == 3))
        return ctx.r3.u32;
    // Which entry is it? +0xD330 has the first one of each type
    const uint32_t firstOfType = SignedShort(((type + 0x6998) << 1) + variant);
    const uint32_t placement = firstOfType + index;
    const uint32_t offset = placement * 84;
    const uint32_t entry = offset + variant;
    // 1 the entry is used, 8 it came with the level, 0x20 it was taken away
    Store16(entry + 304, uint32_t(Load16(entry + 304)) | 41);
    if (settings == 0)
        return ctx.r3.u32;
    Copy(entry + 364, settings, 24);
    return ctx.r3.u32;
})

// Moves the marker of an entry of the running game's map (see forge_make_marker) to where the thing itself belongs. When somebody holds the
// thing, the marker goes along with it.
//   In:  r3 placement: the number of the entry
// (name unconfirmed)
H3_REPLACE_INT(821D1D38, map_variant_put_marker_in_place, {
    const uint32_t placement = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // At most 640 entries, 84 bytes each {.., +4 the object, +8 its marker, .., +16 the place, +28 forward, +40 up, ..}
    const uint32_t entry = placement < 640 ? placement * 84 + TlsSlot(ctx, tls::kGameEngineGlobals) + 424 : 0;
    if (Load32(entry + 8) == kNone)
        return placement;
    const uint32_t place = frame.Address(32), forward = frame.Address(16), up = frame.Address(0), objectForward = frame.Address(48),
                   objectUp = frame.Address(64);
    Copy(place, entry + 16, 12);
    Copy(forward, entry + 28, 12);
    Copy(up, entry + 40, 12);
    // If it stands on another thing, that decides where it is
    Call(ctx, base, map_variant_get_placement_position, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, placement, place, forward, up);
    const uint32_t object = Load32(entry + 4);
    if (object == kNone)
        return object;
    // Somebody holds it: the marker goes along with it. (Only the console that leads the match knows that)
    const bool isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;
    if (!isClient && True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)))
    {
        const uint32_t held = Load32(entry + 4);
        Call(ctx, base, object_get_origin, held, place);
        Call(ctx, base, object_get_orientation, held, forward, up);
    }
    else
    {
        // No direction in the entry: take that of the object
        Call(ctx, base, object_get_orientation, Load32(entry + 4), objectForward, objectUp);
        const auto ReplaceIfNone = [&](uint32_t direction, uint32_t with) {
            const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
            if (Single(x * x + Single(y * y + Single(z * z))) < Real(kAlmostZero))
                Copy(direction, with, 12);
        };
        ReplaceIfNone(forward, objectForward);
        ReplaceIfNone(up, objectUp);
    }
    return Call(ctx, base, object_move_and_tell, Load32(entry + 8), place, forward, up, 0u, 0u);
})

// Moves the level's own things that nobody has changed: those that belong to another thing move with it.
//   In:  r3 variant: the changed map
// (name unconfirmed)
H3_REPLACE_INT(821D24C8, map_variant_reset_scenario_entries, {
    const uint32_t variant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    if (Short(variant + 250) <= 0)
        return variant;
    // +250: how many things came with the level; their entries come first
    for (uint32_t placement = 0; int32_t(placement) < Short(variant + 250); ++placement)
    {
        const uint32_t entry = variant + 304 + placement * 84;
        Store32(frame.Address(0), kNone);
        const uint32_t isScenario = Call(ctx, base, map_variant_placement_to_scenario, variant, placement, frame.Address(4),
            frame.Address(0));
        uint32_t mayReset = 1;
        // Did the map that the game was started with move it (bit 2)? Then it stays there
        if (True(isScenario) && Load8(TlsSlot(ctx, kGame) + 1481) == 0)
        {
            const uint32_t gameMap = TlsSlot(ctx, kGame) + 1184;
            const uint32_t isValid = Call(ctx, base, map_variant_is_valid, gameMap);
            if (True(isValid))
            {
                const uint32_t gameEntry = Call(ctx, base, map_variant_scenario_to_placement, gameMap, Load32(frame.Address(4)),
                    Load32(frame.Address(0)));
                if (gameEntry != kNone)
                {
                    const uint32_t gameEntryAt = gameEntry <= 639 ? gameEntry * 84 + TlsSlot(ctx, kGame) + 1488 : 0;
                    if (((uint32_t(Load16(gameEntryAt)) >> 1) & 1) != 0)
                        mayReset = 0;
                }
            }
        }
        // Nor has a player moved it since
        if (True(mayReset) && ((uint32_t(Load16(entry)) >> 1) & 1) == 0)
            Call(ctx, base, map_variant_move_with_parent, variant, placement);
    }
    return ctx.r3.u32;
})

// Counts the time down for objects that come back, and moves the markers to the objects of the changed map (see forge_make_marker).
//   In:  r3 variant: the changed map
// (name unconfirmed)
H3_REPLACE_INT(821D25E0, map_variant_update_each_tick, {
    const uint32_t variant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // On a machine that doesn't decide: while a map is changed (Forge), it is noted where an object is that can be moved (bit 0x800 of its settings
    // for matches). If it hangs on something, that one is moved, and this one needs no note
    const auto MustBeNoted = [&](uint32_t object) {
        if (object == kNone || !True(Call(ctx, base, game_is_network_client)))
            return false;
        const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (data == 0)
            return false;
        const uint32_t partOffset = SignedShort(data + 340), part = partOffset + data;
        if (partOffset == kNone || part == 0 || (Load16(part) & 0x800) == 0 || !True(Call(ctx, base, forge_is_running)))
            return false;
        return Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient || Load32(Data(ctx, object) + 16) == kNone;
    };
    // 84 bytes for each entry: +306 is the time in ticks, +308 the object
    for (uint32_t placement = 0; int32_t(placement) < Short(variant + 252); ++placement)
    {
        const uint32_t ticksAt = variant + 306 + placement * 84;
        // Only those that players have added
        if (int32_t(placement) >= Short(variant + 250))
        {
            const uint32_t ticksLeft = SignedShort(ticksAt);
            Store16(ticksAt, int32_t(ticksLeft) > 0 ? ticksLeft - 1 : 0);
        }
        const uint32_t object = Load32(ticksAt + 2);
        if (MustBeNoted(object))
            Call(ctx, base, forge_note_object_place, 0u, object);
        Call(ctx, base, map_variant_put_marker_in_place, placement);
    }
    return ctx.r3.u32;
})

// Writes one entry of a changed map.
//   In:  r3 variant: the changed map
//        r4 placement: the number of the entry, 0 to 639
//        r5 newEntry: the new contents, 84 bytes
//        r6 isChange: 1 if a player has changed the map with this
// (name unconfirmed)
H3_REPLACE_INT(821D2758, map_variant_set_entry, {
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32, newEntry = ctx.r5.u32, isChange = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (placement > 639)
        return variant;
    const uint32_t offset = placement * 84;
    const uint32_t entry = offset + variant;
    const uint32_t entryStart = entry + 304;
    Call(ctx, base, memory_copy, entryStart, newEntry, 84u);
    const uint32_t bits = Load16(entry + 304);
    if ((bits & 0x3FF) != 0 && True(isChange))
    {
        // 2: a player has changed this entry; and the map isn't the one that came with the game any more (+297)
        Store16(entry + 304, bits | 2);
        Store8(variant + 297, 0);
    }
    const uint32_t object = Load32(entry + 308);
    // The object is about to be deleted
    if (object != kNone && (uint32_t(Load8(ObjectEntry(ctx, object) + 2)) & 0x10) != 0)
        Store32(entry + 308, kNone);
    return Call(ctx, base, map_variant_put_marker_in_place, placement);
})

// Gives the number that an object of the level has in the changed map.
//   In:  r3 variant: the changed map; the first number for each type is at +0xD330
//        r4 type: the type of the object; only some can be in it
//        r5 index: its number among those of its type
//   Out: r3 = the number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821D2810, map_variant_scenario_to_placement, {
    const uint32_t variant = ctx.r3.u32, type = ctx.r4.u32, index = ctx.r5.u32;
    // 6 scenery, 10 crates, 1 vehicles, 2 weapons, 3 equipment
    if (!(type == 6 || type == 10 || type == 1 || type == 2 || type == 3))
        return kNone;
    if (index == kNone)
        return kNone;
    // The entries of a type follow each other; 0x6998 is half of 0xD330
    return SignedShort(((type + 0x6998) << 1) + variant) + index;
})

// The opposite of the function before: which object of the level an entry stands for.
//   In:  r3 variant: the changed map
//        r4 placement: the number of the entry
//        r5 typeOut: gets the type
//        r6 indexOut: gets the number among those of its type
//   Out: r3 = 1 if it is one that came with the level
// (name unconfirmed)
H3_REPLACE_INT(821D2878, map_variant_placement_to_scenario, {
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32, typeOut = ctx.r5.u32, indexOut = ctx.r6.u32;
    const uint32_t bits = Load16(placement * 84 + variant + 304);
    Store32(typeOut, kNone);
    Store32(indexOut, kNone);
    // Bit 8: it came with the level
    if (((bits >> 3) & 1) == 0)
        return 0;
    // Two types at a time, 14 in all
    for (uint32_t i = 0, firstAt = variant + 0xD332; i < 7; ++i, firstAt += 4)
    {
        const uint32_t type = i * 2;
        const uint32_t first = SignedShort(firstAt - 2);
        // The right type is the last one that begins before this entry
        if (first != kNone)
        {
            if (int32_t(first) > int32_t(placement))
            {
                Store32(indexOut, placement - (SignedShort(((Load32(typeOut) + 0x6998) << 1) + variant)));
                return 1;
            }
            Store32(typeOut, type);
        }
        const uint32_t firstToo = SignedShort(firstAt);
        if (firstToo != kNone)
        {
            if (int32_t(firstToo) > int32_t(placement))
            {
                Store32(indexOut, placement - (SignedShort(((Load32(typeOut) + 0x6998) << 1) + variant)));
                return 1;
            }
            Store32(typeOut, type + 1);
        }
    }
    Store32(indexOut, placement - (SignedShort(((Load32(typeOut) + 0x6998) << 1) + variant)));
    return 1;
})

// Finds the settings for multiplayer that an object of the level has.
//   In:  r3 variant: the changed map
//        r4 placement: the number of the entry
//   Out: r3 = their address, or 0
// (name unconfirmed)
H3_REPLACE_INT(821D2928, map_variant_get_scenario_settings, {
    constexpr uint32_t kCrateTypeInfo = 0x8273E304;
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), kNone);
    const uint32_t isScenario = Call(ctx, base, map_variant_placement_to_scenario, variant, placement, frame.Address(4), frame.Address(0));
    if (!True(isScenario))
        return 0;
    const uint32_t type = Load32(frame.Address(4));
    // {+10 where the list of the type is in the level, +14 how large an entry of it is}. The original always takes the list of
    // the crates here (the 10th type), also for the other types. That is a mistake of the game, and it stays
    const uint32_t typeInfo = Load32(kCrateTypeInfo);
    const uint32_t size = SignedShort(typeInfo + 14);
    const uint32_t index = Load32(frame.Address(0));
    const uint32_t entries = Load32(SignedShort(typeInfo + 10) + Load32(kScenario) + 4);
    const uint32_t typeIndex = type - 1;
    if (typeIndex > 9)
        return 0;
    // They are at another place for each type of object
    if (typeIndex == 0 || typeIndex == 1)
    {
        const uint32_t offset = size * index;
        const uint32_t object = entries + offset;
        return object + 116;
    }
    // Equipment has less in front of its settings
    if (typeIndex == 2)
    {
        const uint32_t offset = size * index;
        const uint32_t object = entries + offset;
        return object + 88;
    }
    if (typeIndex == 3 || typeIndex == 4 || typeIndex == 6 || typeIndex == 7 || typeIndex == 8)
        return 0;
    // Scenery has a little more
    if (typeIndex == 5)
    {
        const uint32_t offset = size * index;
        const uint32_t object = entries + offset;
        return object + 128;
    }
    const uint32_t offset4 = size * index;
    const uint32_t object = entries + offset4;
    return object + 124;
})

// Goes over all entries of a changed map: objects are put in their places, those that this kind of game wants are made, and the others
// go away.
//   In:  r3 variant: the changed map
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D41D0, map_variant_make_missing_objects, {
    constexpr uint32_t kAllEntries = 252, kKindOfGame = 284, kEntries = 304, kEntryBytes = 84;  // of a changed map
    constexpr uint32_t kTags = 54092, kLimitBytes = 12;                                        // the tag of each kind of object
    // An entry: {bits, +4 the object, .., +12 which kind of object, +16 place, +28 forward, +40 up, .., +60 (2 bytes) for which kinds of game}.
    // Its bits: whether it is used at all, 2 left out, 3 the level's own, 5 taken away, 6 this kind of game doesn't want it, 8 it stands on
    // another thing, 9 it is fixed to it
    constexpr uint32_t kIsUsed = 0x3FF, kIsLeftOut = 4, kIsOfLevel = 8, kIsTakenAway = 0x20, kIsUnwanted = 0x40, kHasParent = 0x100;
    constexpr uint32_t kIsFixed = 0x200, kForAllGames = 0x3FF, kNoSuchGame = 10;
    const uint32_t variant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 256);
    for (uint32_t i = 0; int32_t(i) < Short(variant + kAllEntries); ++i)
    {
        const uint32_t entry = variant + kEntries + i * kEntryBytes, place = entry + 16, forward = entry + 28, up = entry + 40;
        const uint32_t bits = Load16(entry), object = Load32(entry + 4);
        if ((bits & kIsUsed) == 0 || (bits & (kIsLeftOut | kIsTakenAway)) != 0)
            continue;
        // Put the object in its place. If it is fixed to something, that one moves it
        if (object != kNone && (bits & kIsUnwanted) == 0)
        {
            if ((bits & kHasParent) != 0 && (bits & kIsFixed) != 0)
                Call(ctx, base, objects_detach, object);
            if (Load32(Data(ctx, object) + 16) == kNone)
            {
                if ((Load16(entry) & kHasParent) != 0)
                    Call(ctx, base, map_variant_place_on_parent, variant, i);
                else
                    Call(ctx, base, object_move_and_tell, object, place, forward, up, 0u, 0u);
            }
        }

        // Does this kind of game want it?
        const uint32_t games = Load16(entry + 60), game = Load32(variant + kKindOfGame);
        if ((games & kForAllGames) == 0)
            continue;
        if (games == kForAllGames || (game != kNoSuchGame && (ShiftBit(game) & games) != 0))
        {
            // Yes: make it if it isn't there
            const uint32_t bitsNow = Load16(entry);
            if ((bitsNow & kIsUnwanted) == 0 && Load32(entry + 4) != kNone)
                continue;
            const uint32_t typeAt = frame.Address(32), numberAt = frame.Address(36);  // which of the level's own objects it is
            Store32(numberAt, kNone);
            Store32(typeAt, kNone);
            if ((bitsNow & kIsOfLevel) != 0)
                Call(ctx, base, map_variant_placement_to_scenario, variant, i, typeAt, numberAt);
            // Three more arguments go over the stack: the type, the entry's settings, and a 0
            Store32(frame.Address(12), entry + 60);
            Store16(frame.Address(22), 0);
            Store16(entry, bitsNow & ~(kIsUnwanted | 1));
            Store32(frame.Address(4), Load32(typeAt));
            const uint32_t tag = Load32(variant + kTags + Load32(entry + 12) * kLimitBytes);
            Call(ctx, base, map_variant_place_object, variant, tag, 1u, i, place, forward, up, Load32(numberAt));
        }
        else if (const uint32_t unwanted = Load32(entry + 4); (Load16(entry) & kIsUnwanted) == 0 && unwanted != kNone)
        {
            // No: note that in the entry of the running game's map, and delete the object
            const uint32_t data = Data(ctx, unwanted), copy = frame.Address(48);
            Call(ctx, base, map_placement_construct, copy);
            const uint32_t number = SignedShort(data + 24), gameMap = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
            Call(ctx, base, map_variant_get_object, gameMap, number, copy);
            Store16(copy, Load16(copy) | kIsUnwanted);
            Call(ctx, base, map_variant_set_entry, gameMap, number, copy, 0u);
            Call(ctx, base, map_variant_remove_object, gameMap, SignedShort(data + 24), 2u);
            Call(ctx, base, object_delete, unwanted);
        }
    }
    return ctx.r3.u32;
})

// Gives an object the settings for multiplayer that its entry in the changed map has.
//   In:  r3 variant: the changed map
//        r4 placement: the number of the entry
//        r5 the object, or kNone for the entry's own
// (name unconfirmed)
H3_REPLACE_INT(821D4480, map_variant_give_object_its_settings, {
    const uint32_t variant = ctx.r3.u32, placement = ctx.r4.u32, object = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, map_placement_construct, frame.Address(0));
    // 84 bytes: a copy of the entry. +4 is its object, +60 its settings
    const uint32_t entry = Call(ctx, base, map_variant_get_object, variant, placement, frame.Address(0));
    uint32_t out = 0;
    if (object != kNone)
    {
        // Another object gets them, for example one that was just made
        return Call(ctx, base, object_set_multiplayer_settings, variant, frame.Address(60), object);
    }
    const uint32_t ownObject = Load32(frame.Address(4));
    out = entry;
    if (ownObject != kNone)
        return Call(ctx, base, object_set_multiplayer_settings, variant, frame.Address(60), ownObject);
    return out;
})

// Copies the settings of a changed map's entry into an object: team, for which side, size of the area, how soon it comes back, and spare
// clips.
//   In:  r3 first: only handed back
//        r4 the settings
//        r5 the object
// (name unconfirmed)
H3_REPLACE_INT(821D44E0, object_set_multiplayer_settings, {
    const uint32_t leftover = ctx.r3.u32, settings = ctx.r4.u32, object = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // +340: where the object keeps what matches need, 0xFFFF: it has no such thing
    const uint32_t data = Data(ctx, object);
    if (Load16(data + 340) == 0xFFFF)
        return leftover;
    const uint32_t part = data + SignedShort(data + 340), bits = Load8(settings + 2);
    // +3 the shape of its area, +16 the seconds until it comes back, +20 to +32 the size of the area
    Store8(part + 3, Load8(settings + 7));
    Store16(part + 16, Load8(settings + 5));
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(part + 20 + i * 4, Real(settings + 8 + i * 4));
    // 0x40: only one of them at a time; 0x80: it isn't there at the beginning
    Store16(part, (Load16(part) & ~0xC0u) | (bits & 3) << 6);
    // 0: there in all games, 1: only in those in which both teams do the same, 2: only in those with an attacker and a defender
    const bool isSymmetric = (bits & 4) != 0, isAsymmetric = (bits & 8) != 0;
    Store8(part + 7, isSymmetric == isAsymmetric ? 0 : isSymmetric ? 1 : 2);
    // +5 and +12: the channel of a teleporter, or how many spare clips a weapon has; +10 the team
    Store8(part + 12, Load8(settings + 4));
    Store16(part + 10, Load8(settings + 3));
    Store8(part + 5, Load8(settings + 4));
    // A weapon: how many rounds it has besides those in it
    if (Load8(ObjectEntry(ctx, object) + 3) == 2)
    {
        const uint32_t weapon = TagData(Load32(data)), magazine = Load32(weapon + 1096);
        if (int32_t(Load32(weapon + 1092)) > 0 && magazine != 0)
        {
            const uint32_t rounds = frame.Address(0);
            Store16(rounds + 2, 0);
            // The clip in the weapon counts, too
            Store16(rounds, (Load8(settings + 4) + 1) * SignedShort(magazine + 10));
            Call(ctx, base, weapon_set_rounds, object, rounds);
        }
    }
    // Tell other machines
    const uint32_t placement = SignedShort(data + 24);
    return placement != kNone ? Call(ctx, base, network_note_map_place_change, placement, 4u, 0u) : placement;
})

// The opposite of the function before: writes the settings of an object into its entry of the changed map (see map_placement_initialize).
//   In:  r3 entry: {.., +4 the object, .., +60 for which kinds of games, +62 (byte) bits, +63 the team, +64 the spare clips, or the channel of a
//          teleporter, +65 how many seconds until it comes back, +66 what it is in a match, +67 the shape of its area, +68 to +80 four sizes of it}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(821D46A0, placement_read_settings_from_object, {
    const uint32_t entry = ctx.r3.u32;
    constexpr uint32_t kNoMatchData = 0xFFFF, kForSide1 = 4, kForSide2 = 8, kMostSeconds = 254, kWeapon = 2;
    constexpr uint32_t kFirstTeleporter = 9, kLastTeleporter = 11;  // kinds of things in a match
    constexpr uint32_t kMagazineCount = 1092, kMagazines = 1096, kClipSize = 10;  // in the definition of a weapon
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t object = Load32(entry + 4), data = Data(ctx, object), offset = Load16(data + 340);
    if (offset == kNoMatchData)
        return entry;
    // What the object keeps for matches {(2 bytes) bits, +2 what it is, +3 the shape of its area, .., +5 channel, .., +7 for which side, +8 for which
    // kinds of games, +10 team, +12 spare clips, .., +16 seconds, +20 to +32 four sizes}
    const uint32_t part = data + Signed16(offset), side = Load8(part + 7);
    Store16(entry + 60, Load16(part + 8));
    Store8(entry + 62, (Load16(part) >> 6 & 3) | (side == 1 ? kForSide1 : side == 2 ? kForSide2 : kForSide1 | kForSide2));
    Store8(entry + 63, Load16(part + 10));
    Store8(entry + 64, 0);
    Store8(entry + 65, Load16(part + 16) <= kMostSeconds ? Load16(part + 16) : 0);
    Store8(entry + 66, Load8(part + 2));
    Store8(entry + 67, Load8(part + 3));
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (Load8(entry + 67) != 0)
            StoreFloat(entry + 68 + i * 4, std::fabs(Real(part + 20 + i * 4)));
        else
            Store32(entry + 68 + i * 4, 0);
    }
    // A teleporter has a channel. Other things: the spare clips
    if (Load8(ObjectEntry(ctx, object) + 3) != kWeapon)
    {
        const uint32_t kind = Signed8(part + 2);
        Store8(entry + 64, kind >= kFirstTeleporter && kind <= kLastTeleporter ? Load8(part + 5) : Load8(part + 12));
        return object;
    }
    // A weapon knows only its shots: count how many clips they fill
    const uint32_t definition = TagData(Load32(data)), magazine = int32_t(Load32(definition + kMagazineCount)) > 0 ? Load32(definition + kMagazines)
        : 0;
    if (magazine == 0 || Load16(magazine + kClipSize) == 0)
        return object;
    const uint32_t shots = Call(ctx, base, weapon_ammo_total, object, 0u, 1u);
    Store8(entry + 64, Divide(shots, SignedShort(magazine + kClipSize)));
    return shots;
})

// Shows the markers of a changed map (see forge_make_marker) or hides them. When more than one player sits at this console they are always
// shown, because a marker can't be hidden for one half of the screen only.
//   In:  r3 variant: the changed map
//        r4 shallShow: 1 to show them
// (name unconfirmed)
H3_REPLACE_INT(821D4930, map_variant_show_markers, {
    const uint32_t variant = ctx.r3.u32, shallShow = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // How many players are at this console?
    const uint32_t players = frame.Address(0);
    Store32(players + 12, kNone);
    Store32(players + 8, kNone);
    Store32(players + 4, TlsSlot(ctx, kPlayers));
    uint32_t count = 0, hasNext = Call(ctx, base, players_iterator_next_active, players);
    while (True(hasNext))
    {
        if (True(Call(ctx, base, player_belongs_to_this_console, Load32(players + 8))))
            ++count;
        hasNext = Call(ctx, base, players_iterator_next_active, players);
    }
    // Only when it changes (+296: are they shown now?)
    const uint32_t areShown = int32_t(count) > 1 ? 1 : shallShow & 0xFF;
    if (Load8(variant + 296) == areShown)
        return hasNext;
    // 84 bytes for each entry, +312 is the marker of the first one
    uint32_t leftover = hasNext;
    for (uint32_t i = 0; int32_t(i) < Short(variant + 252); ++i)
    {
        const uint32_t marker = Load32(variant + 312 + i * 84);
        leftover = marker != kNone ? Call(ctx, base, object_set_hidden, marker, areShown == 0 ? 1u : 0u) : marker;
    }
    Store8(variant + 296, areShown);
    return leftover;
})

// Compares eight entries of a changed map with what another machine knows of them, and collects what is new. For each entry there are
// four bits: place, object, settings, and limits.
//   In:  r3 variant: the changed map
//        r4 group: which eight entries
//        r5 bits: one bit for each thing that may be told; afterwards those that are really new
//        r7 knownList: what the other machine knows; is brought up to date
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821D4A28, map_variant_collect_changes, {
    const uint32_t variant = ctx.r3.u32, group = ctx.r4.u32, bits = ctx.r5.u32, knownList = ctx.r7.u32;
    constexpr uint32_t kEntries = 8, kEntrySize = 84, kKnownSize = 88;
    enum What : uint32_t { kPlace = 1 << 0, kObject = 1 << 1, kSettings = 1 << 2, kLimits = 1 << 3 };
    // Bits of an entry: what it is used for, a player has changed it, it was taken away, and this kind of match doesn't want it
    constexpr uint32_t kIsUsed = 0x3FF, kIsChanged = 1 << 1, kIsRemoved = 1 << 5, kIsNotWanted = 1 << 6;
    constexpr uint32_t kLimitsAt = 54212;  // in the state of the match: 12 bytes for each kind of thing
    constexpr uint32_t kOnNothing = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double smallest = Real(kAlmostZero);
    // The number of an object under which all consoles know it, or kNone. (+208: its entry in the list of things that are shared)
    const auto SharedNumber = [&](uint32_t object) {
        const uint32_t shared = object != kNone ? Load32(Data(ctx, object) + 208) : kNone;
        return shared != kNone ? Load32(TlsElement(ctx, tls::kNetworkEntities, shared, 16) + 4) : kNone;
    };
    uint32_t isNew = 0;
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t number = group * kEntries + i;
        if (int32_t(number) >= Short(variant + 252))
            continue;
        // The entry: {(2 bytes) bits, .., +4 the object, .., +12 its kind, +16 the place, +28 forward, +40 up, +52 what it stands on, +58 (byte) 255
        // if
        // that is nothing, .., +60 the settings, 24 bytes}. What the other one knows: {the settings, +24 the limits, .., +32 the place, +44 forward,
        // +56
        // up, +68 (2 bytes) bits, .., +72 the object, .., +80 what it stands on}
        const uint32_t entry = variant + 304 + number * kEntrySize, known = knownList + i * kKnownSize;
        const auto MayTell = [&](What what) { return (Load32(bits) & uint32_t(what) << (i * 4)) != 0; };
        const auto Tell = [&](What what) { isNew |= uint32_t(what) << (i * 4); };

        if (MayTell(kObject))
        {
            // The object, and the one that it stands on. If they aren't shared yet, the old numbers stay
            const uint32_t object = Load32(entry + 4), shared = SharedNumber(object);
            if (object == kNone || shared != kNone)
                Store32(known + 72, shared);
            Store16(known + 68, Load16(entry));
            if (Load8(entry + 58) == kOnNothing)
                Store32(known + 80, kNone);
            else if (const uint32_t below = SharedNumber(Call(ctx, base, object_find_by_placement, entry + 52)); below != kNone)
                Store32(known + 80, below);
            Tell(kObject);
        }
        if (MayTell(kPlace))
        {
            // Has it moved or turned? Compare the nine numbers of the place and the two directions
            bool isSame = true;
            for (uint32_t at = 0; at < 36 && isSame; at += 4)
                isSame = std::fabs(Single(Real(known + 32 + at) - Real(entry + 16 + at))) < smallest;
            if (!isSame)
            {
                Copy(known + 32, entry + 16, 36);
                Tell(kPlace);
            }
        }
        if (MayTell(kSettings))
        {
            // An unused entry has no settings to tell, nor has one that was taken away, or one that is still as the level has made it
            const uint32_t entryBits = Load16(entry);
            const bool hasSettings = (entryBits & kIsUsed) != 0 && (entryBits & kIsRemoved) == 0 && (entryBits & (kIsChanged | kIsNotWanted)) != 0;
            // {(2 bytes) in which kinds of matches, +2 to +5 and +7 one byte each, +8 the size of its area}; +6 isn't used
            bool isSame = true;
            for (uint32_t at = 0; hasSettings && at < 24 && isSame; ++at)
                isSame = at == 6 || Load8(known + at) == Load8(entry + 60 + at);
            if (!isSame)
            {
                for (uint32_t at = 0; at < 24; ++at)
                    if (at != 6)
                        Store8(known + at, Load8(entry + 60 + at));
                Store16(known + 68, Load16(entry));
                Tell(kSettings);
            }
        }
        if (MayTell(kLimits) && Load32(entry + 12) != kNone)
        {
            // How many things of this kind there may be {which thing, +4 (byte) at most, +5 (byte) at least, +6 (byte) how many there are}
            const uint32_t limits = TlsSlot(ctx, tls::kGameEngineGlobals) + kLimitsAt + Load32(entry + 12) * 12;
            if (Load8(known + 29) != Load8(limits + 5) || Load8(known + 30) != Load8(limits + 4) || Load8(known + 28) != Load8(limits + 6))
            {
                Store32(known + 24, Load32(limits));
                Store8(known + 28, Load8(limits + 6));
                Store8(known + 29, Load8(limits + 5));
                Store8(known + 30, Load8(limits + 4));
                Tell(kLimits);
            }
        }
    }
    Store32(bits, isNew);
    return 1;
})

// Takes over what another machine tells about eight entries of a changed map.
//   In:  r3 variant: the changed map
//        r4 group: which eight entries
//        r5 toldBits: four bits for each entry: 1 its place, 2 its object, 4 its settings, 8 how many of its kind there may be
//        r7 news: 88 bytes for each entry {the settings (24 bytes, as from +60 on in an entry), +24 the tag, +28 how many there are, +29 at
//          most, +30 at least (bytes), +32 place, +44 forward, +56 up, +68 the bits (2 bytes), +76 the object and +84 what it stands on,
//          both with their numbers in the network}
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(821D4ED0, map_variant_apply_changes, {
    constexpr uint32_t kGroup = 8, kNewsBytes = 88;
    constexpr uint32_t kEntriesOfLevel = 250, kKindsInUse = 254, kEntries = 304, kEntryBytes = 84;  // of a changed map
    constexpr uint32_t kLimits = 54096, kLimitBytes = 12;  // for each kind of object: {least, +1 most, +2 how many there are}, the tag before it
    // The bits of an entry: whether it is used at all, 1 a player has changed it, 3 the level's own, 5 taken away, 6 this kind of game doesn't
    // want it, 8 it stands on another thing, 9 it is fixed to it
    constexpr uint32_t kIsUsed = 0x3FF, kIsChanged = 2, kIsOfLevel = 8, kIsTakenAway = 0x20, kIsUnwanted = 0x40, kHasParent = 0x100;
    constexpr uint32_t kIsFixed = 0x200;
    const uint32_t variant = ctx.r3.u32, group = ctx.r4.u32, toldBits = ctx.r5.u32, news = ctx.r7.u32;
    GuestFrame frame(ctx, base, 192);
    for (uint32_t i = 0; i < kGroup; ++i)
    {
        const uint32_t number = group * kGroup + i, entry = variant + kEntries + number * kEntryBytes, item = news + i * kNewsBytes;
        const uint32_t told = toldBits >> (i * 4);
        const auto IsUsed = [&] { return (Load16(entry) & kIsUsed) != 0; };
        const auto NewBits = [&] { return uint32_t(Load16(item + 68)); };
        const auto TakeBits = [&](uint32_t bits) { Store16(entry, (Load16(entry) & ~bits) | (NewBits() & bits)); };

        // The place and the directions
        if ((told & 1) != 0 && IsUsed())
            Copy(entry + 16, item + 32, 36);

        // The object
        if ((told & 2) != 0 && (int32_t(number) >= Short(variant + kEntriesOfLevel) || NewBits() != 0 || !IsUsed()))
        {
            const uint32_t networkObject = Load32(item + 76), networkParent = Load32(item + 84);
            if (networkObject == kNone)
            {
                // No object any more. The second case is a thing of the level that was taken away
                const bool isForgotten = NewBits() == 0 || ((NewBits() & kIsOfLevel) != 0 && (NewBits() & kIsTakenAway) != 0);
                Call(ctx, base, map_variant_remove_object, variant, number, isForgotten ? 2u : 0u);
            }
            else if (const uint32_t object = Call(ctx, base, simulation_entity_get_object, networkObject);
                object != kNone && Load32(entry + 4) == kNone)
            {
                // Only if no other entry has this object already
                const uint32_t itsEntry = SignedShort(Data(ctx, object) + 24);
                if (itsEntry == kNone || itsEntry == number)
                    Call(ctx, base, multiplayer_object_note_in_map, object, number, 1u);
            }
            TakeBits(kIsUnwanted | kIsOfLevel | kIsTakenAway);
            // What it stands on: {+52 its number, +56 its place in the level}
            if (networkParent == kNone)
            {
                Store32(entry + 52, kNone);
                Store32(entry + 56, kNone);
                Store16(entry, Load16(entry) & ~(kHasParent | kIsFixed));
            }
            else if (const uint32_t parent = Call(ctx, base, simulation_entity_get_object, networkParent); parent != kNone)
            {
                const uint32_t parentData = Data(ctx, parent);
                Store32(entry + 52, Load32(parentData + 148));
                Store32(entry + 56, Load32(parentData + 152));
                Store16(entry, Load16(entry) | kHasParent);
                TakeBits(kIsFixed);
            }
        }

        // The settings; the object gets them, too. Byte +66 isn't told
        if ((told & 4) != 0)
        {
            CopyBytes(entry + 60, item, 6);
            Store8(entry + 67, Load8(item + 7));
            Copy(entry + 68, item + 8, 16);
            TakeBits(kIsChanged | kIsUnwanted | kIsOfLevel | kIsTakenAway);
            const uint32_t copy = frame.Address(0), gameMap = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
            Call(ctx, base, map_placement_construct, copy);
            Call(ctx, base, map_variant_get_object, gameMap, number, copy);
            if (const uint32_t object = Load32(copy + 4); object != kNone)
                Call(ctx, base, object_set_multiplayer_settings, gameMap, copy + 60, object);
        }

        // How many of this kind there may be. The kind is found by the tag, in the map of the running game
        if ((told & 8) != 0)
        {
            const uint32_t gameMap = TlsSlot(ctx, tls::kGameEngineGlobals) + 120, kinds = SignedShort(gameMap + kKindsInUse);
            for (uint32_t kind = 0; int32_t(kind) < int32_t(kinds); ++kind)
            {
                const uint32_t limit = gameMap + kLimits + kind * kLimitBytes;
                if (Load32(limit - 4) != Load32(item + 24))
                    continue;
                // The entry didn't know its kind yet
                if (Load32(entry + 12) == kNone)
                    Store32(entry + 12, kind);
                Store8(limit + 2, Load8(item + 28));
                Store8(limit + 1, Load8(item + 29));
                Store8(limit, Load8(item + 30));
                break;
            }
        }
    }
    return 1;
})

// Finds the settings for multiplayer of an object that the makers of a level have placed.
//   In:  r3 type: the type of the object, 0 to 13
//        r4 index: its number among those of its type
//   Out: r3 = their address, or 0
// (name unconfirmed)
H3_REPLACE_INT(821D53B8, scenario_get_multiplayer_settings, {
    const uint32_t type = ctx.r3.u32, index = ctx.r4.u32;
    if (type > 13)
        return 0;
    // {+10 where the list of the type is in the level, +14 how large an entry of it is}
    const uint32_t typeInfo = Load32(kObjectTypes + (type << 2));
    const uint32_t listOffset = SignedShort(typeInfo + 10);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t list = listOffset + scenario;
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(list)))
        return 0;
    const uint32_t size = SignedShort(typeInfo + 14);
    const uint32_t entries = Load32(list + 4);
    const uint32_t offset = size * index;
    const uint32_t object = offset + entries;
    const uint32_t typeIndex = type - 1;
    if (object == 0 || typeIndex > 9)
        return 0;
    // They are at another place for each type of object
    if (typeIndex == 0 || typeIndex == 1)
        return object + 116;
    if (typeIndex == 2)
        return object + 88;
    if (typeIndex == 3 || typeIndex == 4 || typeIndex == 6 || typeIndex == 7 || typeIndex == 8)
        return 0;
    // Scenery has a little more in front of them, equipment (2) less. Other types have none
    if (typeIndex == 5)
        return object + 128;
    return object + 124;
})
