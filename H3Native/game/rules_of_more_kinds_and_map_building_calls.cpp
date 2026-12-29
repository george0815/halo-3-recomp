// Functions for the rules of more kinds of multiplayer games, and for building maps ("Forge"): players who fly around as a machine, take
// hold of things, and place, turn and delete them.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/forge.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B48C8, object_find_player_inside);
H3_GAME_FUNCTION(820BF368, unit_get_head_position);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCC10, object_delete_simulation_entity);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(821BBD00, object_reconnect_physics);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821D0EC8, map_variant_count_money);
H3_GAME_FUNCTION(821D0F88, map_variant_count_kind);
H3_GAME_FUNCTION(821D1AB0, map_variant_remove_object);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D25E0, map_variant_update_each_tick);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D2A40, map_variant_place_object);
H3_GAME_FUNCTION(821D41D0, map_variant_make_missing_objects);
H3_GAME_FUNCTION(821D44E0, object_set_multiplayer_settings);
H3_GAME_FUNCTION(821D4930, map_variant_show_markers);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(82208758, round_end);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82264E28, game_settings_write);
H3_GAME_FUNCTION(82265048, game_settings_read);
H3_GAME_FUNCTION(822655F0, game_settings_copy);
H3_GAME_FUNCTION(82265748, rules_read_general_part);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82266B48, player_traits_from_set);
H3_GAME_FUNCTION(82266DF0, player_traits_write);
H3_GAME_FUNCTION(82266EA8, player_traits_read);
H3_GAME_FUNCTION(8226AF98, vip_rules_copy_valid);
H3_GAME_FUNCTION(8226BBB0, juggernaut_rules_copy_valid);
H3_GAME_FUNCTION(8226C8B0, assault_rules_copy_valid);
H3_GAME_FUNCTION(8226D048, forge_get_offset_to_center);
H3_GAME_FUNCTION(8226D0D8, forge_send_let_go);
H3_GAME_FUNCTION(8226D188, player_has_starting_character);
H3_GAME_FUNCTION(8226D250, object_get_rules_player);
H3_GAME_FUNCTION(8226D2F8, forge_forget_held_index);
H3_GAME_FUNCTION(8226D358, forge_set_movable);
H3_GAME_FUNCTION(8226D3F8, forge_player_take_hold);
H3_GAME_FUNCTION(8226E160, forge_object_is_fixed);
H3_GAME_FUNCTION(8226E638, forge_push_held_object);
H3_GAME_FUNCTION(8226E9E0, forge_let_go);
H3_GAME_FUNCTION(8226EC98, forge_begin_to_hold);
H3_GAME_FUNCTION(8226F008, forge_ask_for_mode);
H3_GAME_FUNCTION(8226F1F8, forge_allowed_builders);
H3_GAME_FUNCTION(8226F308, forge_set_mode);
H3_GAME_FUNCTION(822700C8, forge_update_buttons);
H3_GAME_FUNCTION(82270680, forge_update_looked_at);
H3_GAME_FUNCTION(822721B8, object_definition_get_bounding_radius);
H3_GAME_FUNCTION(822722B0, forge_find_room_for_object);
H3_GAME_FUNCTION(822723A0, forge_set_object_place);
H3_GAME_FUNCTION(82272768, forge_remove_loose_object);
H3_GAME_FUNCTION(822728D0, forge_object_came_to_rest);
H3_GAME_FUNCTION(82272C50, forge_note_object_place);
H3_GAME_FUNCTION(82272CC0, forge_player_become_builder);
H3_GAME_FUNCTION(82272F80, forge_player_become_fighter);
H3_GAME_FUNCTION(822731D8, player_find_hidden_body);
H3_GAME_FUNCTION(822BC148, game_engine_settings_find);
H3_GAME_FUNCTION(822E1798, match_update_player);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318CF0, object_set_movable);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8232F3C0, object_is_early_mover);
H3_GAME_FUNCTION(82351ED0, area_show);
H3_GAME_FUNCTION(82351FF8, unit_describe_body);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9C10, map_variant_share_part);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823AC700, player_ask_host_for_change);
H3_GAME_FUNCTION(823AC7D8, player_ask_host_for_number);
H3_GAME_FUNCTION(823AEE70, level_get_box);
H3_GAME_FUNCTION(823AFE30, simulation_queue_add_forge_change);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace forge = h3::native::game::forge;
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

    // Places in the game's memory
    constexpr uint32_t kReturnTimes = 0x82040700;  // the times that a set can choose from
    constexpr uint32_t kUsualDistance = 0x82744F7C;  // how far away a thing is held
}

// Writes the rules of Territories (places that one team holds) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226AAE8, territories_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Does only one side attack? Does a territory that was taken stay taken? When the players come back after a territory was
    // taken; how many seconds it takes to take a territory
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(rules + 432)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 432)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 434), 2u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 436), 7u);
    // How many seconds the last attack may still take
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 438)) & 0x3FF, 10u);
    // The abilities of those who defend and of those who attack
    Call(ctx, base, player_traits_write, rules + 440, stream);
    return Call(ctx, base, player_traits_write, rules + 468, stream);
})

// Reads the rules of Territories (places that one team holds) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226AB88, territories_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Does only one side attack?
    const uint32_t isOneSided = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeOneSided = Load16(rules + 432);
    const uint32_t flagsWithOneSided = True(isOneSided) ? flagsBeforeOneSided | 1 : Signed16(flagsBeforeOneSided) & ~1u;
    Store16(rules + 432, flagsWithOneSided);
    // Does a territory that was taken stay taken?
    const uint32_t staysTaken = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeStaysTaken = Load16(rules + 432);
    const uint32_t flagsWithStaysTaken = True(staysTaken) ? flagsBeforeStaysTaken | 2 : Signed16(flagsBeforeStaysTaken) & 0xFFFFFFFD;
    Store16(rules + 432, flagsWithStaysTaken);
    // When the players come back after a territory was taken: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (comeBackKind <= 3)
        Store16(rules + 434, comeBackKind);
    else
        Store16(rules + 434, 0);
    // How many seconds it takes to take a territory
    const uint32_t takingTimeGiven = Call(ctx, base, bitstream_read_bits, stream, 7u);
    const uint32_t takingTime = int16_t(uint32_t(uint16_t(takingTimeGiven))) < 0
        || int16_t(uint32_t(uint16_t(takingTimeGiven))) > 120 ? 30 : uint32_t(uint16_t(takingTimeGiven));
    Store16(rules + 436, takingTime);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackGiven = Call(ctx, base, bitstream_read_bits, stream, 10u);
    const uint32_t lastAttackSigned = (lastAttackGiven & 0x200) != 0 ? lastAttackGiven | 0xFFFFFC00 : lastAttackGiven;
    const uint32_t lastAttack = int16_t(lastAttackSigned) < -1 || int16_t(lastAttackSigned) > 300 ? kNone : Signed16(lastAttackSigned);
    Store16(rules + 438, lastAttack);
    // The abilities of those who defend and of those who attack
    Call(ctx, base, player_traits_read, rules + 440, stream);
    return Call(ctx, base, player_traits_read, rules + 468, stream);
})

// Replaces what isn't allowed in the rules of VIP (each team has one important player): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226AF40, vip_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CB0C;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 560);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, vip_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, vip_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of VIP (each team has one important player); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226AF98, vip_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // Has only one team a VIP?
    const uint32_t flagsBeforeOneSided = Load16(out + 434);
    const uint32_t flagsWithOneSided = (uint32_t(Load16(rules + 434)) & 1) != 0
        ? flagsBeforeOneSided | 1 : Signed16(flagsBeforeOneSided) & ~1u;
    Store16(out + 434, flagsWithOneSided);
    // Are there places that they must reach?
    const uint32_t flagsBeforePlaces = Load16(out + 434);
    const uint32_t flagsWithPlaces = ((uint32_t(Load16(rules + 434)) >> 1) & 1) != 0
        ? flagsBeforePlaces | 2 : Signed16(flagsBeforePlaces) & 0xFFFFFFFD;
    Store16(out + 434, flagsWithPlaces);
    // Does the round end when they die?
    const uint32_t flagsBeforeEndsWithDeath = Load16(out + 434);
    const uint32_t flagsWithEndsWithDeath = ((uint32_t(Load16(rules + 434)) >> 2) & 1) != 0
        ? flagsBeforeEndsWithDeath | 4 : Signed16(flagsBeforeEndsWithDeath) & 0xFFFFFFFB;
    Store16(out + 434, flagsWithEndsWithDeath);
    // Points to win
    const uint32_t pointsToWinGiven = CallMethod(ctx, base, rules, 28);
    const uint32_t pointsToWin = int16_t(pointsToWinGiven) < 0 || int16_t(pointsToWinGiven) > 500 ? 15 : Signed16(pointsToWinGiven);
    Store16(out + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPoints = Load8(rules + 436);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 436, killPoints);
    else
        Store8(out + 436, 0);
    // Points for killing the VIP
    const uint32_t vipKillPoints = Load8(rules + 437);
    if (int8_t(vipKillPoints) >= -10 && int8_t(vipKillPoints) <= 10)
        Store8(out + 437, vipKillPoints);
    else
        Store8(out + 437, 0);
    // Points for killing somebody as the VIP
    const uint32_t killAsVipPoints = Load8(rules + 438);
    if (int8_t(killAsVipPoints) >= -10 && int8_t(killAsVipPoints) <= 10)
        Store8(out + 438, killAsVipPoints);
    else
        Store8(out + 438, 0);
    // Points for dying as the VIP
    const uint32_t vipDeathPoints = Load8(rules + 439);
    if (int8_t(vipDeathPoints) >= -10 && int8_t(vipDeathPoints) <= 10)
        Store8(out + 439, vipDeathPoints);
    else
        Store8(out + 439, 0);
    // Points for reaching the place
    const uint32_t arrivalPoints = Load8(rules + 440);
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(out + 440, arrivalPoints);
    else
        Store8(out + 440, 0);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(rules + 441);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 441, suicidePoints);
    else
        Store8(out + 441, 0);
    // Points for killing their own VIP
    const uint32_t ownVipPoints = Load8(rules + 443);
    if (int8_t(ownVipPoints) >= -10 && int8_t(ownVipPoints) <= 10)
        Store8(out + 443, ownVipPoints);
    else
        Store8(out + 443, 0);
    // Points for killing one of their own team
    const uint32_t betrayalPoints = Load8(rules + 442);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 442, betrayalPoints);
    else
        Store8(out + 442, 0);
    // Who is the next VIP: 0 by chance, 1 who comes back next, 2 who kills next, 3 the same one
    const uint32_t nextVip = Load8(rules + 444);
    if (nextVip <= 3)
        Store8(out + 444, nextVip);
    else
        Store8(out + 444, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = Load8(rules + 445);
    if (placeMoves <= 10)
        Store8(out + 445, placeMoves);
    else
        Store8(out + 445, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrderGiven = Load8(rules + 446);
    const uint32_t placeOrder = placeOrderGiven > 1 ? 1 : placeOrderGiven;
    Store8(out + 446, placeOrder);
    // How far the help of the VIP reaches
    const uint32_t helpRadius = SignedShort(rules + 448);
    if (int32_t(helpRadius) >= 0 && int32_t(helpRadius) <= 50)
        Store16(out + 448, Load16(rules + 448));
    else
        Store16(out + 448, 0);
    // The abilities of the team of the VIP, of those near the VIP and of the VIP
    Call(ctx, base, player_traits_copy, out + 450, rules + 450, 1u);
    Call(ctx, base, player_traits_copy, out + 478, rules + 478, 1u);
    return Call(ctx, base, player_traits_copy, out + 506, rules + 506, 1u);
})

// Fills in the rules of VIP (each team has one important player) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226B240, vip_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 6u);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // Has only one team a VIP?
    const uint32_t flagsBeforeOneSided = Load16(out + 434);
    const uint32_t flagsWithOneSided = (Load32(set + 56) & 1) != 0 ? flagsBeforeOneSided | 1 : Signed16(flagsBeforeOneSided) & ~1u;
    Store16(out + 434, flagsWithOneSided);
    // Are there places that they must reach?
    const uint32_t flagsBeforePlaces = Load16(out + 434);
    const uint32_t flagsWithPlaces = ((Load32(set + 56) >> 1) & 1) != 0 ? flagsBeforePlaces | 2 : Signed16(flagsBeforePlaces) & 0xFFFFFFFD;
    Store16(out + 434, flagsWithPlaces);
    // Does the round end when they die?
    const uint32_t flagsBeforeEndsWithDeath = Load16(out + 434);
    const uint32_t flagsWithEndsWithDeath = ((Load32(set + 56) >> 2) & 1) != 0
        ? flagsBeforeEndsWithDeath | 4 : Signed16(flagsBeforeEndsWithDeath) & 0xFFFFFFFB;
    Store16(out + 434, flagsWithEndsWithDeath);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 60);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 500 ? 15 : uint32_t(Load16(set + 60));
    Store16(out + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPoints = Load8(set + 68);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 436, killPoints);
    else
        Store8(out + 436, 0);
    // Points for killing the VIP
    const uint32_t vipKillPoints = Load8(set + 69);
    if (int8_t(vipKillPoints) >= -10 && int8_t(vipKillPoints) <= 10)
        Store8(out + 437, vipKillPoints);
    else
        Store8(out + 437, 0);
    // Points for killing somebody as the VIP
    const uint32_t killAsVipPoints = Load8(set + 70);
    if (int8_t(killAsVipPoints) >= -10 && int8_t(killAsVipPoints) <= 10)
        Store8(out + 438, killAsVipPoints);
    else
        Store8(out + 438, 0);
    // Points for dying as the VIP
    const uint32_t vipDeathPoints = Load8(set + 71);
    if (int8_t(vipDeathPoints) >= -10 && int8_t(vipDeathPoints) <= 10)
        Store8(out + 439, vipDeathPoints);
    else
        Store8(out + 439, 0);
    // Points for reaching the place
    const uint32_t arrivalPoints = Load8(set + 72);
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(out + 440, arrivalPoints);
    else
        Store8(out + 440, 0);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(set + 73);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 441, suicidePoints);
    else
        Store8(out + 441, 0);
    // Points for killing their own VIP
    const uint32_t ownVipPoints = Load8(set + 74);
    if (int8_t(ownVipPoints) >= -10 && int8_t(ownVipPoints) <= 10)
        Store8(out + 443, ownVipPoints);
    else
        Store8(out + 443, 0);
    // Points for killing one of their own team
    const uint32_t betrayalPoints = Load8(set + 75);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 442, betrayalPoints);
    else
        Store8(out + 442, 0);
    // Who is the next VIP: 0 by chance, 1 who comes back next, 2 who kills next, 3 the same one
    const uint32_t nextVip = SignedShort(set + 62);
    if (nextVip <= 3)
        Store8(out + 444, nextVip);
    else
        Store8(out + 444, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = SignedShort(set + 64);
    if (placeMoves <= 10)
        Store8(out + 445, placeMoves);
    else
        Store8(out + 445, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrderGiven = SignedShort(set + 66);
    const uint32_t placeOrder = placeOrderGiven > 1 ? 1 : placeOrderGiven;
    Store8(out + 446, placeOrder);
    // How far the help of the VIP reaches
    const uint32_t helpRadius = Load8(set + 76);
    if (int8_t(helpRadius) >= 0 && int8_t(helpRadius) <= 50)
        Store16(out + 448, Signed8(helpRadius));
    else
        Store16(out + 448, 0);
    // The abilities of the team of the VIP, of those near the VIP and of the VIP
    const uint32_t traitSet1 = Call(ctx, base, game_engine_settings_find, Load32(set + 80));
    Call(ctx, base, player_traits_from_set, out + 450, traitSet1);
    const uint32_t traitSet2 = Call(ctx, base, game_engine_settings_find, Load32(set + 84));
    Call(ctx, base, player_traits_from_set, out + 478, traitSet2);
    const uint32_t traitSet3 = Call(ctx, base, game_engine_settings_find, Load32(set + 88));
    return Call(ctx, base, player_traits_from_set, out + 506, traitSet3);
})

// Writes the rules of VIP (each team has one important player) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226B508, vip_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Has only one team a VIP? Are there places that they must reach? Does the round end when they die? Points to win
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(rules + 434)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 434)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load16(rules + 434)) >> 2) & 1);
    const uint32_t points = CallMethod(ctx, base, rules, 28);
    Call(ctx, base, bitstream_write_bits, stream, points, 10u);
    // Points for killing somebody; points for killing the VIP; points for killing somebody as the VIP; points for dying as the
    // VIP
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 436)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 437)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 438)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 439)) & 0x1F, 5u);
    // Points for reaching the place; points for killing themself; points for killing their own VIP; points for killing one of
    // their own team
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 443)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    // Who is the next VIP; when the place moves; in which order; how far the help of the VIP reaches
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 444)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 445)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 446)), 1u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 448), 6u);
    // The abilities of the team of the VIP, of those near the VIP and of the VIP
    Call(ctx, base, player_traits_write, rules + 450, stream);
    Call(ctx, base, player_traits_write, rules + 478, stream);
    return Call(ctx, base, player_traits_write, rules + 506, stream);
})

// Reads the rules of VIP (each team has one important player) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226B668, vip_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Has only one team a VIP?
    const uint32_t isOneSided = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeOneSided = Load16(rules + 434);
    const uint32_t flagsWithOneSided = True(isOneSided) ? flagsBeforeOneSided | 1 : Signed16(flagsBeforeOneSided) & ~1u;
    Store16(rules + 434, flagsWithOneSided);
    // Are there places that they must reach?
    const uint32_t hasPlaces = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforePlaces = Load16(rules + 434);
    const uint32_t flagsWithPlaces = True(hasPlaces) ? flagsBeforePlaces | 2 : Signed16(flagsBeforePlaces) & 0xFFFFFFFD;
    Store16(rules + 434, flagsWithPlaces);
    // Does the round end when they die?
    const uint32_t endsWithDeath = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeEndsWithDeath = Load16(rules + 434);
    const uint32_t flagsWithEndsWithDeath = True(endsWithDeath) ? flagsBeforeEndsWithDeath | 4 : Signed16(flagsBeforeEndsWithDeath) & 0xFFFFFFFB;
    Store16(rules + 434, flagsWithEndsWithDeath);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 10u);
    const uint32_t pointsToWin = int16_t(uint32_t(uint16_t(pointsToWinGiven))) < 0
        || int16_t(uint32_t(uint16_t(pointsToWinGiven))) > 500 ? 15 : uint32_t(uint16_t(pointsToWinGiven));
    Store16(rules + 432, pointsToWin);
    // Points for killing somebody
    const uint32_t killPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killPoints = (killPointsGiven & 0x10) != 0 ? killPointsGiven | 0xFFFFFFE0 : killPointsGiven;
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(rules + 436, Signed8(killPoints));
    else
        Store8(rules + 436, 0);
    // Points for killing the VIP
    const uint32_t vipKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t vipKillPoints = (vipKillPointsGiven & 0x10) != 0 ? vipKillPointsGiven | 0xFFFFFFE0 : vipKillPointsGiven;
    if (int8_t(vipKillPoints) >= -10 && int8_t(vipKillPoints) <= 10)
        Store8(rules + 437, Signed8(vipKillPoints));
    else
        Store8(rules + 437, 0);
    // Points for killing somebody as the VIP
    const uint32_t killAsVipPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killAsVipPoints = (killAsVipPointsGiven & 0x10) != 0 ? killAsVipPointsGiven | 0xFFFFFFE0 : killAsVipPointsGiven;
    if (int8_t(killAsVipPoints) >= -10 && int8_t(killAsVipPoints) <= 10)
        Store8(rules + 438, Signed8(killAsVipPoints));
    else
        Store8(rules + 438, 0);
    // Points for dying as the VIP
    const uint32_t vipDeathPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t vipDeathPoints = (vipDeathPointsGiven & 0x10) != 0 ? vipDeathPointsGiven | 0xFFFFFFE0 : vipDeathPointsGiven;
    if (int8_t(vipDeathPoints) >= -10 && int8_t(vipDeathPoints) <= 10)
        Store8(rules + 439, Signed8(vipDeathPoints));
    else
        Store8(rules + 439, 0);
    // Points for reaching the place
    const uint32_t arrivalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t arrivalPoints = (arrivalPointsGiven & 0x10) != 0 ? arrivalPointsGiven | 0xFFFFFFE0 : arrivalPointsGiven;
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(rules + 440, Signed8(arrivalPoints));
    else
        Store8(rules + 440, 0);
    // Points for killing themself
    const uint32_t suicidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t suicidePoints = (suicidePointsGiven & 0x10) != 0 ? suicidePointsGiven | 0xFFFFFFE0 : suicidePointsGiven;
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(rules + 441, Signed8(suicidePoints));
    else
        Store8(rules + 441, 0);
    // Points for killing their own VIP
    const uint32_t ownVipPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t ownVipPoints = (ownVipPointsGiven & 0x10) != 0 ? ownVipPointsGiven | 0xFFFFFFE0 : ownVipPointsGiven;
    if (int8_t(ownVipPoints) >= -10 && int8_t(ownVipPoints) <= 10)
        Store8(rules + 443, Signed8(ownVipPoints));
    else
        Store8(rules + 443, 0);
    // Points for killing one of their own team
    const uint32_t betrayalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t betrayalPoints = (betrayalPointsGiven & 0x10) != 0 ? betrayalPointsGiven | 0xFFFFFFE0 : betrayalPointsGiven;
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(rules + 442, Signed8(betrayalPoints));
    else
        Store8(rules + 442, 0);
    // Who is the next VIP: 0 by chance, 1 who comes back next, 2 who kills next, 3 the same one
    const uint32_t nextVip = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (nextVip <= 3)
        Store8(rules + 444, nextVip);
    else
        Store8(rules + 444, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (placeMoves <= 10)
        Store8(rules + 445, placeMoves);
    else
        Store8(rules + 445, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrder = Call(ctx, base, bitstream_read_bits, stream, 1u);
    if (placeOrder <= 1)
        Store8(rules + 446, placeOrder);
    else
        Store8(rules + 446, 1);
    // How far the help of the VIP reaches
    const uint32_t helpRadius = Call(ctx, base, bitstream_read_bits, stream, 6u);
    if (int16_t(uint32_t(uint16_t(helpRadius))) >= 0 && int16_t(uint32_t(uint16_t(helpRadius))) <= 50)
        Store16(rules + 448, uint32_t(uint16_t(helpRadius)));
    else
        Store16(rules + 448, 0);
    // The abilities of the team of the VIP, of those near the VIP and of the VIP
    Call(ctx, base, player_traits_read, rules + 450, stream);
    Call(ctx, base, player_traits_read, rules + 478, stream);
    return Call(ctx, base, player_traits_read, rules + 506, stream);
})

// Replaces what isn't allowed in the rules of Juggernaut (one strong player against all): copies them to and fro, and the copying checks each
// number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226BB58, juggernaut_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CAE4;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 496);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, juggernaut_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, juggernaut_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Juggernaut (one strong player against all); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226BBB0, juggernaut_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) & ~1u);
    Store16(out + 434, 0);
    // Are all others one team?
    const uint32_t flagsWithOthersAreTeam = (uint32_t(Load8(rules + 438)) & 1) != 0 ? uint32_t(Load8(out + 438)) | 1
        : uint32_t(Load8(out + 438)) & ~1u;
    Store8(out + 438, flagsWithOthersAreTeam);
    // Do the players come back when there is only a juggernaut?
    const uint32_t flagsWithComeBackWhenAlone = (uint32_t(Load8(rules + 438)) & 2) != 0
        ? uint32_t(Load8(out + 438)) | 2 : uint32_t(Load8(out + 438)) & 0xFD;
    Store8(out + 438, flagsWithComeBackWhenAlone);
    // Are there places that they must reach?
    const uint32_t flagsWithPlaces = (uint32_t(Load8(rules + 438)) & 4) != 0 ? uint32_t(Load8(out + 438)) | 4 : uint32_t(Load8(out + 438)) & 0xFB;
    Store8(out + 438, flagsWithPlaces);
    // Points to win
    const uint32_t pointsToWinGiven = CallMethod(ctx, base, rules, 28);
    const uint32_t pointsToWin = int16_t(pointsToWinGiven) < 0 || int16_t(pointsToWinGiven) > 500 ? 15 : Signed16(pointsToWinGiven);
    Store16(out + 432, pointsToWin);
    // Who is the first juggernaut: 0 by chance, 1 who kills first, 2 who dies first
    const uint32_t firstJuggernaut = Load8(rules + 436);
    if (firstJuggernaut <= 2)
        Store8(out + 436, firstJuggernaut);
    else
        Store8(out + 436, 0);
    // Who is the next one: 0 who kills the juggernaut, 1 who was killed by it, 2 the same one, 3 by chance
    const uint32_t nextJuggernaut = Load8(rules + 437);
    if (nextJuggernaut <= 3)
        Store8(out + 437, nextJuggernaut);
    else
        Store8(out + 437, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = Load8(rules + 439);
    if (placeMoves <= 10)
        Store8(out + 439, placeMoves);
    else
        Store8(out + 439, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrder = Load8(rules + 440);
    if (placeOrder <= 1)
        Store8(out + 440, placeOrder);
    else
        Store8(out + 440, 1);
    // Points for killing somebody
    const uint32_t killPoints = Load8(rules + 441);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 441, killPoints);
    else
        Store8(out + 441, 0);
    // Points for killing the juggernaut
    const uint32_t juggernautKillPoints = Load8(rules + 442);
    if (int8_t(juggernautKillPoints) >= -10 && int8_t(juggernautKillPoints) <= 10)
        Store8(out + 442, juggernautKillPoints);
    else
        Store8(out + 442, 1);
    // Points for killing somebody as the juggernaut
    const uint32_t killAsJuggernautPoints = Load8(rules + 443);
    if (int8_t(killAsJuggernautPoints) >= -10 && int8_t(killAsJuggernautPoints) <= 10)
        Store8(out + 443, killAsJuggernautPoints);
    else
        Store8(out + 443, 1);
    // Points for reaching the place
    const uint32_t arrivalPoints = Load8(rules + 444);
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(out + 444, arrivalPoints);
    else
        Store8(out + 444, 1);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(rules + 445);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 445, suicidePoints);
    else
        Store8(out + 445, 1);
    // Points for killing one of their own side
    const uint32_t betrayalPoints = Load8(rules + 446);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 446, betrayalPoints);
    else
        Store8(out + 446, 1);
    // How many seconds until there is a new juggernaut
    const uint32_t juggernautDelay = Load8(rules + 447);
    if (juggernautDelay <= 10)
        Store8(out + 447, juggernautDelay);
    else
        Store8(out + 447, 0);
    // The abilities of the juggernaut
    return Call(ctx, base, player_traits_copy, out + 448, rules + 448, 1u);
})

// Fills in the rules of Juggernaut (one strong player against all) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226BDF8, juggernaut_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 7u);
    Store8(out + 256, uint32_t(Load8(out + 256)) & ~1u);
    Store16(out + 434, 0);
    // Are all others one team?
    const uint32_t flagsWithOthersAreTeam = (Load32(set + 56) & 1) != 0 ? uint32_t(Load8(out + 438)) | 1 : uint32_t(Load8(out + 438)) & ~1u;
    Store8(out + 438, flagsWithOthersAreTeam);
    // Do the players come back when there is only a juggernaut?
    const uint32_t flagsWithComeBackWhenAlone = ((Load32(set + 56) >> 1) & 1) != 0
        ? uint32_t(Load8(out + 438)) | 2 : uint32_t(Load8(out + 438)) & 0xFD;
    Store8(out + 438, flagsWithComeBackWhenAlone);
    // Are there places that they must reach?
    const uint32_t flagsWithPlaces = ((Load32(set + 56) >> 2) & 1) != 0 ? uint32_t(Load8(out + 438)) | 4 : uint32_t(Load8(out + 438)) & 0xFB;
    Store8(out + 438, flagsWithPlaces);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 68);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 500 ? 15 : uint32_t(Load16(set + 68));
    Store16(out + 432, pointsToWin);
    // Who is the first juggernaut: 0 by chance, 1 who kills first, 2 who dies first
    const uint32_t firstJuggernaut = SignedShort(set + 60);
    if (firstJuggernaut <= 2)
        Store8(out + 436, firstJuggernaut);
    else
        Store8(out + 436, 0);
    // Who is the next one: 0 who kills the juggernaut, 1 who was killed by it, 2 the same one, 3 by chance
    const uint32_t nextJuggernaut = SignedShort(set + 62);
    if (nextJuggernaut <= 3)
        Store8(out + 437, nextJuggernaut);
    else
        Store8(out + 437, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = SignedShort(set + 64);
    if (placeMoves <= 10)
        Store8(out + 439, placeMoves);
    else
        Store8(out + 439, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrder = SignedShort(set + 66);
    if (placeOrder <= 1)
        Store8(out + 440, placeOrder);
    else
        Store8(out + 440, 1);
    // Points for killing somebody
    const uint32_t killPoints = Load8(set + 70);
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(out + 441, killPoints);
    else
        Store8(out + 441, 0);
    // Points for killing the juggernaut
    const uint32_t juggernautKillPoints = Load8(set + 71);
    if (int8_t(juggernautKillPoints) >= -10 && int8_t(juggernautKillPoints) <= 10)
        Store8(out + 442, juggernautKillPoints);
    else
        Store8(out + 442, 1);
    // Points for killing somebody as the juggernaut
    const uint32_t killAsJuggernautPoints = Load8(set + 72);
    if (int8_t(killAsJuggernautPoints) >= -10 && int8_t(killAsJuggernautPoints) <= 10)
        Store8(out + 443, killAsJuggernautPoints);
    else
        Store8(out + 443, 1);
    // Points for reaching the place
    const uint32_t arrivalPoints = Load8(set + 73);
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(out + 444, arrivalPoints);
    else
        Store8(out + 444, 1);
    // Points for killing themself
    const uint32_t suicidePoints = Load8(set + 74);
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(out + 445, suicidePoints);
    else
        Store8(out + 445, 1);
    // Points for killing one of their own side
    const uint32_t betrayalPoints = Load8(set + 75);
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(out + 446, betrayalPoints);
    else
        Store8(out + 446, 1);
    // How many seconds until there is a new juggernaut
    const uint32_t juggernautDelay = Load8(set + 76);
    if (juggernautDelay <= 10)
        Store8(out + 447, juggernautDelay);
    else
        Store8(out + 447, 0);
    // The abilities of the juggernaut
    const uint32_t traitSet = Call(ctx, base, game_engine_settings_find, Load32(set + 80));
    return Call(ctx, base, player_traits_from_set, out + 448, traitSet);
})

// Writes the rules of Juggernaut (one strong player against all) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226C060, juggernaut_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Are all others one team? Do the players come back when there is only a juggernaut? Are there places that they must reach?
    // Points to win
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 438)) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 438)) >> 1) & 1);
    Call(ctx, base, bitstream_write_bool, stream, (uint32_t(Load8(rules + 438)) >> 2) & 1);
    const uint32_t points = CallMethod(ctx, base, rules, 28);
    Call(ctx, base, bitstream_write_bits, stream, points, 9u);
    // Who is the first juggernaut; who is the next one; when the place moves; in which order
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 436)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 437)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 439)), 4u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 440)), 1u);
    // Points for killing somebody; points for killing the juggernaut; points for killing somebody as the juggernaut; points for
    // reaching the place
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 441)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 442)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 443)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 444)) & 0x1F, 5u);
    // Points for killing themself; points for killing one of their own side; how many seconds until there is a new juggernaut
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 445)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 446)) & 0x1F, 5u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load8(rules + 447)), 4u);
    // The abilities of the juggernaut
    return Call(ctx, base, player_traits_write, rules + 448, stream);
})

// Reads the rules of Juggernaut (one strong player against all) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226C190, juggernaut_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Are all others one team?
    const uint32_t othersAreTeam = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsWithOthersAreTeam = True(othersAreTeam) ? uint32_t(Load8(rules + 438)) | 1 : uint32_t(Load8(rules + 438)) & ~1u;
    Store8(rules + 438, flagsWithOthersAreTeam);
    // Do the players come back when there is only a juggernaut?
    const uint32_t comeBackWhenAlone = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsWithComeBackWhenAlone = True(comeBackWhenAlone) ? uint32_t(Load8(rules + 438)) | 2 : uint32_t(Load8(rules + 438)) & 0xFD;
    Store8(rules + 438, flagsWithComeBackWhenAlone);
    // Are there places that they must reach?
    const uint32_t hasPlaces = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsWithPlaces = True(hasPlaces) ? uint32_t(Load8(rules + 438)) | 4 : uint32_t(Load8(rules + 438)) & 0xFB;
    Store8(rules + 438, flagsWithPlaces);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 9u);
    const uint32_t pointsToWin = int16_t(uint32_t(uint16_t(pointsToWinGiven))) < 0
        || int16_t(uint32_t(uint16_t(pointsToWinGiven))) > 500 ? 15 : uint32_t(uint16_t(pointsToWinGiven));
    Store16(rules + 432, pointsToWin);
    // Who is the first juggernaut: 0 by chance, 1 who kills first, 2 who dies first
    const uint32_t firstJuggernaut = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (firstJuggernaut <= 2)
        Store8(rules + 436, firstJuggernaut);
    else
        Store8(rules + 436, 0);
    // Who is the next one: 0 who kills the juggernaut, 1 who was killed by it, 2 the same one, 3 by chance
    const uint32_t nextJuggernaut = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (nextJuggernaut <= 3)
        Store8(rules + 437, nextJuggernaut);
    else
        Store8(rules + 437, 0);
    // When the place moves: 0 never, 1 to 8 after 10 seconds to 5 minutes, 9 when somebody arrives, 10 at each change
    const uint32_t placeMoves = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (placeMoves <= 10)
        Store8(rules + 439, placeMoves);
    else
        Store8(rules + 439, 0);
    // In which order: 0 by chance, 1 one after the other
    const uint32_t placeOrder = Call(ctx, base, bitstream_read_bits, stream, 1u);
    if (placeOrder <= 1)
        Store8(rules + 440, placeOrder);
    else
        Store8(rules + 440, 1);
    // Points for killing somebody
    const uint32_t killPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killPoints = (killPointsGiven & 0x10) != 0 ? killPointsGiven | 0xFFFFFFE0 : killPointsGiven;
    if (int8_t(killPoints) >= -10 && int8_t(killPoints) <= 10)
        Store8(rules + 441, Signed8(killPoints));
    else
        Store8(rules + 441, 0);
    // Points for killing the juggernaut
    const uint32_t juggernautKillPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t juggernautKillPoints = (juggernautKillPointsGiven & 0x10) != 0
        ? juggernautKillPointsGiven | 0xFFFFFFE0 : juggernautKillPointsGiven;
    if (int8_t(juggernautKillPoints) >= -10 && int8_t(juggernautKillPoints) <= 10)
        Store8(rules + 442, Signed8(juggernautKillPoints));
    else
        Store8(rules + 442, 1);
    // Points for killing somebody as the juggernaut
    const uint32_t killAsJuggernautPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t killAsJuggernautPoints = (killAsJuggernautPointsGiven & 0x10) != 0
        ? killAsJuggernautPointsGiven | 0xFFFFFFE0 : killAsJuggernautPointsGiven;
    if (int8_t(killAsJuggernautPoints) >= -10 && int8_t(killAsJuggernautPoints) <= 10)
        Store8(rules + 443, Signed8(killAsJuggernautPoints));
    else
        Store8(rules + 443, 1);
    // Points for reaching the place
    const uint32_t arrivalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t arrivalPoints = (arrivalPointsGiven & 0x10) != 0 ? arrivalPointsGiven | 0xFFFFFFE0 : arrivalPointsGiven;
    if (int8_t(arrivalPoints) >= -10 && int8_t(arrivalPoints) <= 10)
        Store8(rules + 444, Signed8(arrivalPoints));
    else
        Store8(rules + 444, 1);
    // Points for killing themself
    const uint32_t suicidePointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t suicidePoints = (suicidePointsGiven & 0x10) != 0 ? suicidePointsGiven | 0xFFFFFFE0 : suicidePointsGiven;
    if (int8_t(suicidePoints) >= -10 && int8_t(suicidePoints) <= 10)
        Store8(rules + 445, Signed8(suicidePoints));
    else
        Store8(rules + 445, 1);
    // Points for killing one of their own side
    const uint32_t betrayalPointsGiven = Call(ctx, base, bitstream_read_bits, stream, 5u);
    const uint32_t betrayalPoints = (betrayalPointsGiven & 0x10) != 0 ? betrayalPointsGiven | 0xFFFFFFE0 : betrayalPointsGiven;
    if (int8_t(betrayalPoints) >= -10 && int8_t(betrayalPoints) <= 10)
        Store8(rules + 446, Signed8(betrayalPoints));
    else
        Store8(rules + 446, 1);
    // How many seconds until there is a new juggernaut
    const uint32_t juggernautDelay = Call(ctx, base, bitstream_read_bits, stream, 4u);
    if (uint32_t(uint8_t(juggernautDelay)) > 10)
    {
        Store8(rules + 447, 0);
        // The abilities of the juggernaut
        return Call(ctx, base, player_traits_read, rules + 448, stream);
    }
    Store8(rules + 447, uint32_t(uint8_t(juggernautDelay)));
    return Call(ctx, base, player_traits_read, rules + 448, stream);
})

// Replaces what isn't allowed in the rules of Assault (bombs): copies them to and fro, and the copying checks each number.
//   In:  r3 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226C678, assault_rules_make_valid, {
    constexpr uint32_t kPlace = 0x8203CABC;
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 528);
    Store16(frame.Address(424), 0);
    Store32(frame.Address(0), kPlace);
    Call(ctx, base, assault_rules_copy_valid, frame.Address(0), rules);
    return Call(ctx, base, assault_rules_copy_valid, rules, frame.Address(0));
})

// Copies the rules of Assault (bombs); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226C8B0, assault_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // With one, two or a neutral bomb: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t bombKind = SignedShort(rules + 436);
    if (bombKind <= 2)
        Store16(out + 436, bombKind);
    else
        Store16(out + 436, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = SignedShort(rules + 434);
    if (comeBackKind <= 3)
        Store16(out + 434, comeBackKind);
    else
        Store16(out + 434, 0);
    // When the place of the enemy's bomb is shown: 0 never, 1 when no enemy carries it, 2 when it is armed, 3 always
    const uint32_t bombShownGiven = SignedShort(rules + 438);
    const uint32_t bombShown = bombShownGiven > 3 ? 1 : bombShownGiven;
    Store16(out + 438, bombShown);
    // Does the bomb go back when it was disarmed?
    const uint32_t flagsBeforeGoesBackDisarmed = Load16(out + 432);
    const uint32_t flagsWithGoesBackDisarmed = (uint32_t(Load16(rules + 432)) & 1) != 0
        ? flagsBeforeGoesBackDisarmed | 1 : Signed16(flagsBeforeGoesBackDisarmed) & ~1u;
    Store16(out + 432, flagsWithGoesBackDisarmed);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(rules + 440);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 50 ? 3 : uint32_t(Load16(rules + 440));
    Store16(out + 440, pointsToWin);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttack = SignedShort(rules + 442);
    if (int32_t(lastAttack) >= -1 && int32_t(lastAttack) <= 300)
        Store16(out + 442, Load16(rules + 442));
    else
        Store16(out + 442, 0);
    // How many seconds it takes to arm the bomb
    const uint32_t armTime = SignedShort(rules + 446);
    if (int32_t(armTime) >= 0 && int32_t(armTime) <= 30)
        Store16(out + 446, Load16(rules + 446));
    else
        Store16(out + 446, 5);
    // How many seconds it takes to disarm it
    const uint32_t disarmTime = SignedShort(rules + 448);
    if (int32_t(disarmTime) >= 0 && int32_t(disarmTime) <= 30)
        Store16(out + 448, Load16(rules + 448));
    else
        Store16(out + 448, 5);
    // How many seconds until it explodes
    const uint32_t fuseTime = SignedShort(rules + 450);
    if (int32_t(fuseTime) >= 0 && int32_t(fuseTime) <= 30)
        Store16(out + 450, Load16(rules + 450));
    else
        Store16(out + 450, 5);
    // How many seconds until a bomb that lies around goes back
    const uint32_t bombReturnGiven = SignedShort(rules + 444);
    const uint32_t bombReturn = int32_t(bombReturnGiven) < 0 || int32_t(bombReturnGiven) > 60 ? 30 : uint32_t(Load16(rules + 444));
    Store16(out + 444, bombReturn);
    // The abilities of the one with the bomb and of the one with an armed bomb
    Call(ctx, base, player_traits_copy, out + 452, rules + 452, 1u);
    return Call(ctx, base, player_traits_copy, out + 480, rules + 480, 1u);
})

// Fills in the rules of Assault (bombs) from a set in a tag. Numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the set
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226C6D0, assault_rules_from_set, {
    const uint32_t out = ctx.r3.u32, set = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, rules_read_general_part, out, set, 9u);
    Store8(out + 256, uint32_t(Load8(out + 256)) | 1);
    // With one, two or a neutral bomb: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t bombKind = SignedShort(set + 62);
    if (bombKind <= 2)
        Store16(out + 436, bombKind);
    else
        Store16(out + 436, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = SignedShort(set + 60);
    if (comeBackKind <= 3)
        Store16(out + 434, comeBackKind);
    else
        Store16(out + 434, 0);
    // When the place of the enemy's bomb is shown: 0 never, 1 when no enemy carries it, 2 when it is armed, 3 always
    const uint32_t bombShownGiven = SignedShort(set + 64);
    const uint32_t bombShown = bombShownGiven > 3 ? 1 : bombShownGiven;
    Store16(out + 438, bombShown);
    // Does the bomb go back when it was disarmed?
    const uint32_t flagsBeforeGoesBackDisarmed = Load16(out + 432);
    const uint32_t flagsWithGoesBackDisarmed = (Load32(set + 56) & 1) != 0
        ? flagsBeforeGoesBackDisarmed | 1 : Signed16(flagsBeforeGoesBackDisarmed) & ~1u;
    Store16(out + 432, flagsWithGoesBackDisarmed);
    // Points to win
    const uint32_t pointsToWinGiven = SignedShort(set + 68);
    const uint32_t pointsToWin = int32_t(pointsToWinGiven) < 0 || int32_t(pointsToWinGiven) > 50 ? 3 : uint32_t(Load16(set + 68));
    Store16(out + 440, pointsToWin);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackChoice = SignedShort(set + 66);
    const uint32_t lastAttackOffset = lastAttackChoice << 1;
    const uint32_t lastAttack = SignedShort(kReturnTimes + lastAttackOffset);
    if (int32_t(lastAttack) >= -1 && int32_t(lastAttack) <= 300)
        Store16(out + 442, Load16(kReturnTimes + lastAttackOffset));
    else
        Store16(out + 442, 0);
    // How many seconds it takes to arm the bomb
    const uint32_t armTime = SignedShort(set + 72);
    if (int32_t(armTime) >= 0 && int32_t(armTime) <= 30)
        Store16(out + 446, Load16(set + 72));
    else
        Store16(out + 446, 5);
    // How many seconds it takes to disarm it
    const uint32_t disarmTime = SignedShort(set + 74);
    if (int32_t(disarmTime) >= 0 && int32_t(disarmTime) <= 30)
        Store16(out + 448, Load16(set + 74));
    else
        Store16(out + 448, 5);
    // How many seconds until it explodes
    const uint32_t fuseTime = SignedShort(set + 76);
    if (int32_t(fuseTime) >= 0 && int32_t(fuseTime) <= 30)
        Store16(out + 450, Load16(set + 76));
    else
        Store16(out + 450, 5);
    // How many seconds until a bomb that lies around goes back
    const uint32_t bombReturnGiven = SignedShort(set + 70);
    const uint32_t bombReturn = int32_t(bombReturnGiven) < 0 || int32_t(bombReturnGiven) > 60 ? 30 : uint32_t(Load16(set + 70));
    Store16(out + 444, bombReturn);
    // The abilities of the one with the bomb and of the one with an armed bomb
    const uint32_t traitSet1 = Call(ctx, base, game_engine_settings_find, Load32(set + 80));
    Call(ctx, base, player_traits_from_set, out + 452, traitSet1);
    const uint32_t traitSet2 = Call(ctx, base, game_engine_settings_find, Load32(set + 84));
    return Call(ctx, base, player_traits_from_set, out + 480, traitSet2);
})

// Writes the rules of Assault (bombs) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226CA60, assault_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Does the bomb go back when it was disarmed? With one, two or a neutral bomb; when the players come back after a point;
    // when the place of the enemy's bomb is shown
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load16(rules + 432)) & 1);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 436), 2u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 434), 3u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 438), 3u);
    // Points to win; how many seconds the last attack may still take; how many seconds it takes to arm the bomb; how many
    // seconds it takes to disarm it
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 440), 6u);
    Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(rules + 442)) & 0x1FF, 9u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 446), 5u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 448), 5u);
    // How many seconds until it explodes; how many seconds until a bomb that lies around goes back
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 450), 5u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 444), 6u);
    // The abilities of the one with the bomb and of the one with an armed bomb
    Call(ctx, base, player_traits_write, rules + 452, stream);
    return Call(ctx, base, player_traits_write, rules + 480, stream);
})

// Reads the rules of Assault (bombs) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226CB50, assault_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with the usual rules, then the settings that all kinds of games have
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Does the bomb go back when it was disarmed?
    const uint32_t goesBackDisarmed = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeGoesBackDisarmed = Load16(rules + 432);
    const uint32_t flagsWithGoesBackDisarmed = True(goesBackDisarmed)
        ? flagsBeforeGoesBackDisarmed | 1 : Signed16(flagsBeforeGoesBackDisarmed) & ~1u;
    Store16(rules + 432, flagsWithGoesBackDisarmed);
    // With one, two or a neutral bomb: 0 each team has one, 1 only one team, 2 one for all
    const uint32_t bombKind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (bombKind <= 2)
        Store16(rules + 436, bombKind);
    else
        Store16(rules + 436, 0);
    // When the players come back after a point: 0 as always, 1 their own team, 2 the enemies, 3 all
    const uint32_t comeBackKind = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (comeBackKind <= 3)
        Store16(rules + 434, comeBackKind);
    else
        Store16(rules + 434, 0);
    // When the place of the enemy's bomb is shown: 0 never, 1 when no enemy carries it, 2 when it is armed, 3 always
    const uint32_t bombShown = Call(ctx, base, bitstream_read_bits, stream, 3u);
    if (bombShown <= 3)
        Store16(rules + 438, bombShown);
    else
        Store16(rules + 438, 1);
    // Points to win
    const uint32_t pointsToWinGiven = Call(ctx, base, bitstream_read_bits, stream, 6u);
    const uint32_t pointsToWin = int16_t(uint32_t(uint16_t(pointsToWinGiven))) < 0
        || int16_t(uint32_t(uint16_t(pointsToWinGiven))) > 50 ? 3 : uint32_t(uint16_t(pointsToWinGiven));
    Store16(rules + 440, pointsToWin);
    // How many seconds the last attack may still take: 0 none, -1 without an end
    const uint32_t lastAttackGiven = Call(ctx, base, bitstream_read_bits, stream, 9u);
    const uint32_t lastAttack = (lastAttackGiven & 0x100) != 0 ? lastAttackGiven | 0xFFFFFE00 : lastAttackGiven;
    if (int16_t(lastAttack) >= -1 && int16_t(lastAttack) <= 300)
        Store16(rules + 442, lastAttack);
    else
        Store16(rules + 442, 0);
    // How many seconds it takes to arm the bomb
    const uint32_t armTime = Call(ctx, base, bitstream_read_bits, stream, 5u);
    if (int16_t(uint32_t(uint16_t(armTime))) >= 0 && int16_t(uint32_t(uint16_t(armTime))) <= 30)
        Store16(rules + 446, uint32_t(uint16_t(armTime)));
    else
        Store16(rules + 446, 5);
    // How many seconds it takes to disarm it
    const uint32_t disarmTime = Call(ctx, base, bitstream_read_bits, stream, 5u);
    if (int16_t(uint32_t(uint16_t(disarmTime))) >= 0 && int16_t(uint32_t(uint16_t(disarmTime))) <= 30)
        Store16(rules + 448, uint32_t(uint16_t(disarmTime)));
    else
        Store16(rules + 448, 5);
    // How many seconds until it explodes
    const uint32_t fuseTime = Call(ctx, base, bitstream_read_bits, stream, 5u);
    if (int16_t(uint32_t(uint16_t(fuseTime))) >= 0 && int16_t(uint32_t(uint16_t(fuseTime))) <= 30)
        Store16(rules + 450, uint32_t(uint16_t(fuseTime)));
    else
        Store16(rules + 450, 5);
    // How many seconds until a bomb that lies around goes back
    const uint32_t bombReturnGiven = Call(ctx, base, bitstream_read_bits, stream, 6u);
    const uint32_t bombReturn = int16_t(uint32_t(uint16_t(bombReturnGiven))) < 0
        || int16_t(uint32_t(uint16_t(bombReturnGiven))) > 60 ? 30 : uint32_t(uint16_t(bombReturnGiven));
    Store16(rules + 444, bombReturn);
    // The abilities of the one with the bomb and of the one with an armed bomb
    Call(ctx, base, player_traits_read, rules + 452, stream);
    return Call(ctx, base, player_traits_read, rules + 480, stream);
})

// Copies the rules of Forge (building a map); numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 out: gets the rules
//        r4 the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226CE50, forge_rules_copy_valid, {
    const uint32_t out = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_copy, out, rules);
    // Who may change the map: 0 all, 1 only the leader of the group
    const uint32_t whoBuilds = Load8(rules + 433);
    const uint32_t whoBuildsNow = Signed8(whoBuilds) > 1 ? 0 : Signed8(whoBuilds);
    Store8(out + 433, whoBuildsNow);
    // How many seconds until a player comes back
    const uint32_t comeBackTimeGiven = SignedShort(rules + 434);
    const uint32_t comeBackTime = int32_t(comeBackTimeGiven) < 0 || int32_t(comeBackTimeGiven) > 60 ? 5 : uint32_t(Load16(rules + 434));
    Store16(out + 434, comeBackTime);
    // Can all always hear each other? And the abilities of all players
    const uint32_t flags = Load8(out + 432);
    if ((uint32_t(Load8(rules + 432)) & 1) != 0)
    {
        Store8(out + 432, flags | 1);
        return Call(ctx, base, player_traits_copy, out + 436, rules + 436, 1u);
    }
    Store8(out + 432, Signed8(flags) & ~1u);
    return Call(ctx, base, player_traits_copy, out + 436, rules + 436, 1u);
})

// Writes the rules of Forge (building a map) into a message, each number with as many bits as it needs.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226CEF8, forge_rules_write, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_settings_write, rules, stream);
    // Can all always hear each other? Who may change the map; how many seconds until a player comes back
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(rules + 432)) & 1);
    Call(ctx, base, bitstream_write_bits, stream, Signed8(Load8(rules + 433)), 2u);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(rules + 434), 6u);
    // The abilities of all players
    return Call(ctx, base, player_traits_write, rules + 436, stream);
})

// Reads the rules of Forge (building a map) from a message; numbers that aren't allowed are replaced by the usual ones.
//   In:  r3 the rules
//        r4 stream: the message
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226CF70, forge_rules_read, {
    const uint32_t rules = ctx.r3.u32, stream = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    CallMethod(ctx, base, rules, 8);
    Call(ctx, base, game_settings_read, rules, stream);
    // Can all always hear each other?
    const uint32_t allHearAll = Call(ctx, base, bitstream_read_bool, stream);
    const uint32_t flagsBeforeAllHearAll = Load8(rules + 432);
    const uint32_t flagsWithAllHearAll = True(allHearAll) ? flagsBeforeAllHearAll | 1 : Signed8(flagsBeforeAllHearAll) & ~1u;
    Store8(rules + 432, flagsWithAllHearAll);
    // Who may change the map: 0 all, 1 only the leader of the group
    const uint32_t whoBuilds = Call(ctx, base, bitstream_read_bits, stream, 2u);
    if (whoBuilds <= 1)
        Store8(rules + 433, whoBuilds);
    else
        Store8(rules + 433, 0);
    // How many seconds until a player comes back
    const uint32_t comeBackTimeGiven = Call(ctx, base, bitstream_read_bits, stream, 6u);
    const uint32_t comeBackTime = int16_t(uint32_t(uint16_t(comeBackTimeGiven))) < 0
        || int16_t(uint32_t(uint16_t(comeBackTimeGiven))) > 60 ? 5 : uint32_t(uint16_t(comeBackTimeGiven));
    Store16(rules + 434, comeBackTime);
    // The abilities of all players
    return Call(ctx, base, player_traits_read, rules + 436, stream);
})

// Tells the leading console that nobody holds a thing any more.
//   In:  r3 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D0D8, forge_send_let_go, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero);
    // 24 bytes of settings for a thing (+40), all empty: only a request for new settings uses them
    StoreFloat(frame.Address(60), zero);
    Store16(frame.Address(40), 0);
    StoreFloat(frame.Address(56), zero);
    Store8(frame.Address(47), 0);
    StoreFloat(frame.Address(52), zero);
    Store8(frame.Address(45), 0);
    StoreFloat(frame.Address(48), zero);
    Store8(frame.Address(44), 0);
    Store8(frame.Address(42), 12);
    Store8(frame.Address(46), 0);
    Store8(frame.Address(43), 9);
    // The other 64 bytes
    SetToZero(frame.Address(0), 64);
    StoreFloat(frame.Address(16), zero);
    // Request 4: let go of the thing with the number at +8
    Store32(frame.Address(0), 4);
    Store32(frame.Address(8), SignedShort(Data(ctx, object) + 24));
    return Call(ctx, base, simulation_queue_add_forge_change, frame.Address(0));
})

// Forgets for all players that they hold a certain thing.
//   In:  r3 index: the number of the thing on the map
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D2F8, forge_forget_held_index, {
    const uint32_t index = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t player = 0; player < forge::kPlayerCount; ++player)
        if (Load32(forge::HeldAt(ctx, player)) == index)
        {
            Store32(forge::HeldAt(ctx, player), kNone);
            Call(ctx, base, engine_state_note_change, forge::kHeldHasChanged);
        }
    return ctx.r3.u32;
})

// Lets a thing that somebody holds be moved by the physics, also a piece of scenery that otherwise never moves, or ends that.
//   In:  r3 object: the thing
//        r4 isOn: 1 or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D358, forge_set_movable, {
    const uint32_t object = ctx.r3.u32, isOn = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectData = Data(ctx, object);
    const uint32_t modelTag = Load32(TagData(Load32(objectData)) + 64);
    // Only with a model that has a body for the physics (+60 of the model's tag)
    if (modelTag == kNone)
        return object;
    if (Load32(TagData(modelTag) + 60) == kNone)
        return object;
    const uint32_t isDone = Call(ctx, base, object_set_movable, object, isOn);
    if (Load32(objectData + 160) != kNone)
        return isDone;
    // It has no body yet (+160): make one, and then do it again
    Call(ctx, base, object_reconnect_physics, object, 1u, 1u);
    return Call(ctx, base, object_set_movable, object, isOn);
})

// A player who builds takes hold of a thing; notes how far it is away from them.
//   In:  r3 builder: the player who builds
//        r4 index: the number of the thing on the map
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D3F8, forge_player_take_hold, {
    constexpr uint32_t kFarthest = 0x82022850, kNearest = 0x820242D8;  // 10 and 2 world units
    constexpr uint32_t kVehicle = 1, kGetOut = 13;                     // a type of object, a task for a character
    const uint32_t builder = ctx.r3.u32, index = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    if (!forge::IsRunning(ctx) || builder == kNone)
        return builder;
    const uint32_t entry = frame.Address(48);
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, forge::Match(ctx) + forge::kMap, index, entry);
    const uint32_t object = Load32(entry + forge::object::kHandle);
    if (object == kNone)
        return ctx.r3.u32;

    // Whoever sits in a vehicle has to get out before
    if (Load8(Data(ctx, object) + 154) == kVehicle)
    {
        const uint32_t driver = frame.Address(0);
        Store32(driver, kNone);
        if (Call(ctx, base, object_find_player_inside, object, driver, 1u) != kNone)
            Call(ctx, base, unit_begin_plain_task, Load32(driver), kGetOut);
    }
    Call(ctx, base, forge_begin_to_hold, builder, object);

    // How far away is it? From the head of the player's character to the middle of the thing
    const uint32_t toMiddle = frame.Address(8), head = frame.Address(24);
    Call(ctx, base, unit_get_head_position, Load32(TlsElement(ctx, kPlayers, builder, 880) + 40), head);
    Call(ctx, base, forge_get_offset_to_center, object, toMiddle);
    const uint32_t place = forge::Match(ctx) + forge::kMiddle + (builder & 0xFFFF) * 12;
    const auto Away = [&](uint32_t axis) { return Single(Single(Real(place + axis) + Real(toMiddle + axis)) - Real(head + axis)); };
    const double x = Away(0), y = Away(4), z = Away(8);
    const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    // It stays there, but not nearer than 2 and not farther than 10
    const double nearest = Real(kNearest), farthest = Real(kFarthest);
    StoreFloat(forge::ReachAt(ctx, builder), distance > nearest ? (distance < farthest ? distance : farthest) : nearest);

    // Let the physics move it from now on
    return Call(ctx, base, forge_set_movable, object, 1u);
})

// Lets go of a thing that a player holds.
//   In:  r3 index: the number of the thing on the map
//        r5 staysInPlace: 1: the thing doesn't fall
//        f1 speed: how fast it flies away
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D5E0, forge_let_go_of_index, {
    const uint32_t index = ctx.r3.u32, staysInPlace = ctx.r5.u32;
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (!forge::IsRunning(ctx))
        return index;
    // Which object is it, and is it still one of the map's things?
    const uint32_t entry = frame.Address(0);
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, forge::Match(ctx) + forge::kMap, index, entry);
    const uint32_t object = Load32(entry + forge::object::kHandle);
    if (object == kNone)
        return object;
    const uint32_t data = Data(ctx, object);
    if (Load16(data + 24) == 0xFFFF)
        return object;
    // Who holds it?
    const uint32_t holder = Call(ctx, base, object_get_rules_player, object);
    if (holder == kNone)
        return holder;
    ctx.f1.f64 = speed;
    Call(ctx, base, forge_let_go, holder, 0u, staysInPlace);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    // This console leads the game: nobody holds it now, and the next thing will be held at the usual distance
    Call(ctx, base, forge_forget_held_index, SignedShort(data + 24));
    StoreFloat(forge::ReachAt(ctx, holder), Real(kUsualDistance));
    return ctx.r3.u32;
})

// Tells whether the game that runs is about building a map.
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8226D7E8, forge_is_running, {
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (EngineOfMatch(ctx) == 0 || Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return 0;
    uint32_t rules = 0;
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        const uint32_t gameRules = TlsSlot(ctx, kGame) + 568;
        if (gameRules != 0)
            rules = Signed16(Load32(TlsSlot(ctx, kGame) + 568));
    }
    if (int16_t(rules) == 5)
        return 1;
    return 0;
})

// Sets how many of a kind of thing the map has at least and at most, within what it already has and what it may cost. If another console
// leads the game it is asked.
//   In:  r3 builder: the player who builds
//        r4 tag: the kind of thing
//        r5 most: at most
//        r6 least: at least
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226D880, forge_set_quota, {
    using namespace forge;
    const uint32_t builder = ctx.r3.u32, tag = ctx.r4.u32, most = ctx.r5.u32, least = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t which = Call(ctx, base, map_variant_find_quota, Match(ctx) + kMap, tag);
    const uint32_t entry = Match(ctx) + kQuotas + which * kQuotaSize;
    if (Load8(entry + quota::kLeast) == least && Load8(entry + quota::kMost) == most)
        return ctx.r3.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        const uint32_t request = frame.Address(16);
        request::Begin(request, request::kSetQuota, builder);
        Store32(request + request::kNumber, tag);
        Store8(request + request::kLeast, least);
        Store8(request + request::kMost, most);
        return Call(ctx, base, player_ask_host_for_change, request);
    }

    // More things than before: is there enough money left?
    const int32_t oldMost = Load8(entry + quota::kMost);
    int32_t mostNow = int32_t(most);
    if (mostNow > oldMost)
    {
        const double cost = Real(entry + quota::kCost), spent = Real(Match(ctx) + kSpent), money = Real(Match(ctx) + kMoney);
        if (!(Single(ToReal(uint32_t(mostNow - oldMost)) * cost + spent) < money))
            mostNow = oldMost;
    }
    // Not fewer than are standing on the map already, and not more than the level allows
    const int32_t placed = Load8(entry + quota::kPlaced), allowed = Load8(entry + quota::kAllowed);
    Store8(entry + quota::kMost, uint32_t(std::min(std::max(mostNow, placed), allowed)));
    Store8(entry + quota::kLeast, uint32_t(std::min(std::max(int32_t(least), 0), placed)));

    // Tell the other consoles, by the last object of this kind
    uint32_t object = kNone;
    const uint32_t match = Match(ctx);
    for (uint32_t i = 0; int32_t(i) < Short(match + kObjectCount); ++i)
        if (Load32(match + kObjects + i * kObjectSize + object::kQuota) == which)
            object = i;
    if (object != kNone)
        Call(ctx, base, network_note_map_place_change, object, kObjectHasChanged, 0u);
    // Count anew what all things cost
    Call(ctx, base, map_variant_count_money, Match(ctx) + kMap);
    return Call(ctx, base, engine_state_note_change, kMoneyHasChanged);
})

// Sends new settings of a thing on the map to the leading console, if they differ from the old ones.
//   In:  r3 builder: the player who builds
//        r4 index: the number of the thing on the map
//        r5 settings: 24 bytes of settings
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226DA98, forge_send_object_settings, {
    constexpr uint32_t kSettingsSize = 24, kChangeSize = 64, kSetsSettings = 5;
    const uint32_t builder = ctx.r3.u32, index = ctx.r4.u32, settings = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // (A small mistake of the game: it compares them with the first 24 bytes of the entry, but the settings are at +60 there. So they always
    // seem to be different)
    const uint32_t entry = frame.Address(0);
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, forge::Match(ctx) + forge::kMap, index, entry);
    if (CompareBytes(settings, entry, kSettingsSize) == 0)
        return ctx.r3.u32;
    // {what changes, .., +8 the number of the thing, +12 the player, .., +40 the settings}
    const uint32_t change = frame.Address(0);
    SetToZero(change, kChangeSize);
    Store32(change, kSetsSettings);
    Store32(change + 8, index);
    Store32(change + 12, builder & 0xFFFF);
    Copy(change + 40, settings, kSettingsSize);
    return Call(ctx, base, simulation_queue_add_forge_change, change);
})

// Sets a number of the map; if another console leads the game it is asked.
//   In:  r3 builder: the player who builds
//        r4 setting: the number
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226DBA8, forge_set_map_setting, {
    constexpr uint32_t kMapSetting = 404, kMapHasChanged = 22;  // in the state of the match; why a round ends
    const uint32_t builder = ctx.r3.u32, setting = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        // This console leads the game: set it here. The round ends, and nobody has won
        Store32(forge::Match(ctx) + kMapSetting, setting);
        Call(ctx, base, engine_state_note_change, forge::kMapSettingHasChanged);
        return Call(ctx, base, round_end, kNone, 0u, kMapHasChanged);
    }
    if (builder == kNone)
        return builder;
    const uint32_t request = frame.Address(0);
    forge::request::Begin(request, forge::request::kSetMapSetting, builder);
    Store32(request + forge::request::kMapSetting, setting);
    return Call(ctx, base, player_ask_host_for_change, request);
})

// Gives a thing on the map other settings; if another console leads the game it is asked.
//   In:  r3 builder: the player who builds
//        r4 index: the number of the thing on the map
//        r5 settings: 24 bytes of settings
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226DCA0, forge_set_object_settings, {
    constexpr uint32_t kSettingsSize = 24;
    const uint32_t builder = ctx.r3.u32, index = ctx.r4.u32, settings = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        const uint32_t request = frame.Address(0);
        forge::request::Begin(request, forge::request::kSetObject, builder);
        Store32(request + forge::request::kNumber, index);
        Copy(request + forge::request::kSettings, settings, kSettingsSize);
        return Call(ctx, base, player_ask_host_for_change, request);
    }
    // This console leads the game: change the entry in the map
    const uint32_t entry = frame.Address(0), entrySettings = entry + forge::object::kSettings;
    Call(ctx, base, map_placement_construct, entry);
    uint32_t map = forge::Match(ctx) + forge::kMap;
    Call(ctx, base, map_variant_get_object, map, index, entry);
    Copy(entrySettings, settings, kSettingsSize);
    Call(ctx, base, map_variant_set_entry, map, index, entry, 1u);
    // And the thing itself, when it is there
    Call(ctx, base, map_placement_construct, entry);
    map = forge::Match(ctx) + forge::kMap;
    Call(ctx, base, map_variant_get_object, map, index, entry);
    if (const uint32_t object = Load32(entry + forge::object::kHandle); object != kNone)
        Call(ctx, base, object_set_multiplayer_settings, map, entrySettings, object);
    return Call(ctx, base, network_note_map_place_change, index, forge::kSettingsHaveChanged, 0u);
})

// A player changes between building and playing.
//   In:  r3 builder: the player who builds
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226DE28, forge_player_change_mode, {
    const uint32_t builder = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Nobody
    if (builder == kNone)
        return builder;
    // They have no character in the level now
    if (Load32(TlsElement(ctx, kPlayers, builder, 880) + 40) == kNone)
        return builder;
    const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
    // It isn't a multiplayer game
    if (engine == 0)
        return 0;
    return Call(ctx, base, forge_ask_for_mode, engine, builder);
})

// Puts a new thing on the map and lets the player take hold of it; if another console leads the game it is asked. If there is no room, a
// message says so.
//   In:  r3 tag: the kind of thing
//        r4 builder: the player who builds
//        r5 position: where, or 0 (a console that doesn't lead the game needs it)
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226DE88, forge_place_object, {
    using namespace forge;
    constexpr uint32_t kHoldButtonIsUsed = 0x829E75F7, kInputSize = 256;  // for each signed-in user
    constexpr uint32_t kControllers = 116;                                // for each player: their controller
    constexpr uint32_t kIsNoRoom = 55, kAreTooMany = 56;                  // messages
    const uint32_t tag = ctx.r3.u32, builder = ctx.r4.u32, position = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    // Shows a message to the player
    const auto Tell = [&](uint32_t event, uint32_t message) {
        match_news::Send(ctx, base, event, { .kind = match_news::kMedals, .which = message, .player = builder });
    };
    const auto Place = [&] {
        Store32(Match(ctx) + kPlacedLast, tag);
        const uint32_t place = frame.Address(32);
        if (position != 0)
            Copy(place, position, 12);
        if (!True(Call(ctx, base, forge_find_room_for_object, tag, place)))
            return Tell(frame.Address(96), kIsNoRoom);
        // The last arguments are on the stack: its type, its settings, and more bits
        Store32(frame.Address(4), kNone);
        Store32(frame.Address(12), 0);
        Store16(frame.Address(22), 0);
        const uint32_t made = Call(ctx, base, map_variant_place_object, Match(ctx) + kMap, tag, 0u, kNone, place, 0u, 0u, kNone);
        if (made == kNone)
            return Tell(frame.Address(48), kAreTooMany);
        // It is there: the player holds it at once, and one less is left of this kind
        const uint32_t data = Data(ctx, made), index = SignedShort(data + 24);
        if (index == kNone)
            return;
        Call(ctx, base, forge_player_take_hold, builder, index);
        const uint32_t map = Match(ctx) + kMap, quota = Call(ctx, base, map_variant_find_quota, map, Load32(data));
        if (quota == kNone)
            return;
        Call(ctx, base, map_variant_count_kind, map, quota, 1u);
        Call(ctx, base, network_note_map_place_change, SignedShort(data + 24), kObjectHasChanged, 0u);
    };
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        Place();
    else
    {
        const uint32_t request = frame.Address(144);
        request::Begin(request, request::kPlace, builder);
        Store32(request + request::kNumber, tag);
        Copy(request + request::kObjectPlace, position, 12);
        Call(ctx, base, player_ask_host_for_change, request);
    }

    // The press of the button that placed it is used up, and so is the one of the button that holds a thing: it does nothing else
    if (builder == kNone)
        return ctx.r3.u32;
    const uint32_t controller = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kControllers + (builder & 0xFFFF) * 4);
    if (controller == kNone || True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    if (const uint32_t user = Call(ctx, base, signed_in_user_find, controller); user != kNone)
        for (const uint32_t button : { kButtonAIsUsed, kHoldButtonIsUsed })
            Store8(button + user * kInputSize, Load8(button + user * kInputSize) | 1);
    return ctx.r3.u32;
})

// Tells whether a thing in Forge stays where it is put. If not, it is loose: it can fall and be pushed.
//   In:  r3 object: the thing
//   Out: r3 = 1 when it stays, 0 when it is loose
// (name unconfirmed)
H3_REPLACE_INT(8226E160, forge_object_is_fixed, {
    constexpr uint32_t kKindsWithPhysics = 0x1CDF, kBodySize = 144, kPartSize = 72;
    enum : uint32_t { kMovedByProgram = 6, kFixed = 7 };  // how a part of a body moves; names unconfirmed
    // Without a body in the physics nothing moves it
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if ((ShiftBit(Signed8(Load8(data + 154))) & kKindsWithPhysics) == 0 || ((Load32(data + 172) >> 7) & 1) == 0
        || Load32(data + 160) == kNone)
        return 1;
    // One part that doesn't move freely is enough
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + uint32_t(uint16_t(Load32(data + 160))) * kBodySize;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 36)); ++i)
    {
        const uint32_t moves = Load8(Load32(Load32(body + 32) + i * kPartSize + 64) + 168);
        if (moves == kFixed || moves == kMovedByProgram || ((Load32(body + 4) >> 7) & 1) != 0)
            return 1;
    }
    return 0;
})

// When a console joins: sends what each building player holds.
//   In:  r3 first: given back
//        r4 event: only 2 counts
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226E270, forge_note_monitors, {
    const uint32_t first = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return first;
    // 2: a console has come
    if (event != 2)
        return first;
    Store32(frame.Address(28), kNone);
    Store32(frame.Address(24), kNone);
    Store32(frame.Address(20), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use and take part
    const uint32_t isThere = Call(ctx, base, players_iterator_next_active, frame.Address(16));
    if (!True(isThere))
        return isThere;
    while (true)
    {
        const uint32_t player = Load32(frame.Address(24));
        Store32(frame.Address(0), kNone);
        const uint32_t isMonitor = Call(ctx, base, player_is_forge_monitor, player, frame.Address(0), 0u);
        // Only somebody who builds can hold a thing, and it has to be given up
        if (True(isMonitor))
        {
            const uint32_t held = Load32(frame.Address(0));
            if (held != kNone)
                Call(ctx, base, forge_send_let_go, held);
        }
        const uint32_t isNext = Call(ctx, base, players_iterator_next_active, frame.Address(16));
        if (!True(isNext))
            break;
    }
    return ctx.r3.u32;
})

// Moves and turns the thing that a player holds, as their movements say: by the physics if it is loose, else directly.
//   In:  r4 builder: the player who builds
//        r5 object: the thing
//        f1 turnUp: how far they turn it, around the direction up
//        f2 turnSide: around the direction to the side
//        f3 turnForward: around the direction in which the player looks
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226E350, forge_move_held_object, {
    constexpr uint32_t kTurnOfOneTick = 0x82022DBC, kLooseStrength = 0x82024264;  // a tenth, and 5
    constexpr uint32_t kDirections = 58264;                                       // where each player looks, 12 bytes each
    const double turnUp = ctx.f1.f64, turnSide = ctx.f2.f64, turnForward = ctx.f3.f64;
    const uint32_t builder = ctx.r4.u32, object = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    // How is it turned now?
    const uint32_t objectForward = frame.Address(48), objectUp = frame.Address(64);
    Call(ctx, base, forge_push_held_object, builder, object);
    Call(ctx, base, object_get_orientation, object, objectForward, objectUp);

    // Three directions from where the player looks: to the side (at a right angle to it, and flat), up and forward
    const uint32_t side = frame.Address(0), up = frame.Address(16), forward = frame.Address(32);
    const uint32_t looks = TlsSlot(ctx, tls::kGameEngineGlobals) + kDirections + uint32_t(uint16_t(builder)) * 12;
    const double zero = Real(kZero);
    const double x = Real(looks), y = Real(looks + 4), z = Real(looks + 8), flat = Single(z * zero);
    StoreFloat(side + 8, Single(y * zero - Single(x * zero)));
    StoreFloat(side, Single(flat - y));
    StoreFloat(side + 4, Single(x - flat));
    Call(ctx, base, vector3d_normalize, side);
    const double sides[3] = {Real(side), Real(side + 4), Real(side + 8)};
    const double looksX = Real(looks), looksY = Real(looks + 4), looksZ = Real(looks + 8);
    StoreFloat(up, Single(looksZ * sides[1] - Single(looksY * sides[2])));
    StoreFloat(up + 4, Single(looksX * sides[2] - Single(looksZ * sides[0])));
    StoreFloat(up + 8, Single(looksY * sides[0] - Single(looksX * sides[1])));
    Call(ctx, base, vector3d_normalize, up);
    Copy(forward, looks, 12);
    Call(ctx, base, vector3d_normalize, forward);

    if (!True(Call(ctx, base, forge_object_is_fixed, object)))
    {
        // A loose thing gets a turning speed; how fast it moves stays. Twice the movement turns four times as fast
        const uint32_t speed = frame.Address(48), turning = frame.Address(0);
        Call(ctx, base, object_get_velocities, object, speed, turning);
        const double strength = Real(kLooseStrength);
        const auto Fast = [&](double turn) { return Single(Single(std::fabs(turn) * turn) * strength); };
        const double fastUp = Fast(turnUp), fastSide = Fast(turnSide), fastForward = Fast(turnForward);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(turning + i * 4, Single(Single(Single(fastUp * Real(up + i * 4)) + Single(sides[i] * fastSide))
                + Single(Real(forward + i * 4) * fastForward)));
        return Call(ctx, base, object_set_velocities_and_wake, object, speed, turning);
    }
    // Another one is turned right away, around one direction after the other
    const auto MakeTurn = [&](double turn, uint32_t axis, uint32_t matrix) {
        const double angle = Single(turn * Real(kTurnOfOneTick));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, matrix4x3_from_axis_angle, matrix, axis);
    };
    const uint32_t allTurns = frame.Address(80), aroundUp = frame.Address(144), aroundSide = frame.Address(208), aroundForward = frame.Address(272);
    MakeTurn(turnSide, side, aroundSide);
    MakeTurn(turnUp, up, aroundUp);
    MakeTurn(turnForward, forward, aroundForward);
    // All three together, and put it there
    Call(ctx, base, matrix4x3_multiply, aroundSide, aroundUp, allTurns);
    Call(ctx, base, matrix4x3_multiply, allTurns, aroundForward, allTurns);
    Call(ctx, base, matrix4x3_transform_vector, allTurns, objectForward, objectForward);
    Call(ctx, base, matrix4x3_transform_vector, allTurns, objectUp, objectUp);
    return Call(ctx, base, forge_set_object_place, 0u, object, 0u, objectForward, objectUp);
})

// Notes that a player holds a thing: takes it off what it hangs on, stops it, and tells all consoles.
//   In:  r3 builder: the player who builds
//        r4 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226EC98, forge_begin_to_hold, {
    constexpr uint32_t kMostPlayers = 16, kStandsStill = 6, kIsAttached = 0x04000000, kMovement = 2048, kHangsOnSomething = 0x300;
    const uint32_t builder = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    if (object == kNone || !True(Call(ctx, base, player_has_starting_character, builder)))
        return ctx.r3.u32;
    // It must be one of the map's things, and nobody else holds it
    const uint32_t data = Data(ctx, object), index = SignedShort(data + 24);
    bool isFree = index != kNone;
    for (uint32_t player = 0; player < kMostPlayers; ++player)
        if (Load32(forge::HeldAt(ctx, player)) == index)
        {
            isFree = false;
            break;
        }
    if (!isFree)
        return ctx.r3.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return Call(ctx, base, player_ask_host_for_number, builder, 0u, 0u, index);

    // This console leads the game. What is the outermost thing that it hangs on?
    const uint32_t entry = frame.Address(0);
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, forge::Match(ctx) + forge::kMap, index, entry);
    uint32_t outermost = object;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        outermost = next;
    // Take it off, if it moves already, or if it hangs on something that moves by itself, such as a lift
    const uint32_t dataNow = Data(ctx, object);
    if (((Load32(dataNow + 172) & kStandsStill) != 0 && Load32(dataNow + 164) != kNone)
        || True(Call(ctx, base, object_is_early_mover, outermost, 0u)))
    {
        if (outermost != object)
        {
            Call(ctx, base, objects_detach, object);
            Store32(data + 4, Load32(data + 4) & ~kIsAttached);
            Call(ctx, base, object_changed, object, kMovement);
        }
        // In the map it hangs on nothing any more
        const uint32_t hangsOn = entry + forge::object::kHangsOn;
        Store16(entry + forge::object::kBits, Load16(entry + forge::object::kBits) & ~kHangsOnSomething);
        Store32(hangsOn, kNone);
        Store16(hangsOn + 4, kNone);
        Store8(hangsOn + 6, kNone);
        Store8(hangsOn + 7, kNone);
        Call(ctx, base, map_variant_set_entry, forge::Match(ctx) + forge::kMap, index, entry, 1u);
        Call(ctx, base, network_note_map_place_change, index, forge::kPlaceHasChanged, 0u);
    }
    // From now on this player holds it
    Call(ctx, base, forge_note_object_place, 0u, object);
    Store32(forge::HeldAt(ctx, builder), index);
    Call(ctx, base, engine_state_note_change, forge::kHeldHasChanged);
    return Call(ctx, base, forge_remove_loose_object, object, kNone);
})

// Deletes a thing from the map; if another console leads the game it is asked.
//   In:  r3 builder: the player who builds
//        r4 index: the number of the thing on the map
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226EEB8, forge_delete_object, {
    constexpr uint32_t kIsThere = 0x3FF, kIsDeleted = 0x20, kByBuilder = 2;
    const uint32_t builder = ctx.r3.u32, index = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (index == kNone)
        return builder;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        // Another console leads the game: ask it
        const uint32_t request = frame.Address(0);
        forge::request::Begin(request, forge::request::kDelete, builder);
        Store32(request + forge::request::kNumber, index);
        return Call(ctx, base, player_ask_host_for_change, request);
    }
    // This console leads the game: let go of the thing, take it out of the map and delete it
    Call(ctx, base, forge_forget_held_index, index);
    const uint32_t entry = frame.Address(0);
    Call(ctx, base, map_placement_construct, entry);
    const uint32_t map = forge::Match(ctx) + forge::kMap;
    Call(ctx, base, map_variant_get_object, map, index, entry);
    const uint32_t bits = Load16(entry + forge::object::kBits);
    if ((bits & kIsThere) == 0 || (bits & kIsDeleted) != 0)
        return ctx.r3.u32;
    if (const uint32_t object = forge::ObjectOf(ctx, index); object != kNone)
    {
        Call(ctx, base, map_variant_remove_object, map, index, kByBuilder);
        Call(ctx, base, object_delete, object);
    }
    return Call(ctx, base, network_note_map_place_change, index, forge::kObjectHasChanged, 0u);
})

// Changes a player between building and playing; if another console leads the game it is asked, with the places of the player and of
// what they hold.
//   In:  r3 engine: the kind of game
//        r4 builder: the player who builds
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226F008, forge_ask_for_mode, {
    using namespace forge;
    const uint32_t engine = ctx.r3.u32, builder = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // This console leads the game: change between playing and building at once
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        return Call(ctx, base, forge_set_mode, engine, builder,
            True(Call(ctx, base, player_has_starting_character, builder)) ? 1u : 0u);
    const uint32_t unit = Load32(TlsElement(ctx, kPlayers, builder, 880) + 40);
    if (unit == kNone)
        return engine;
    // Else put a request together: where the player is, how the player moves, and what the player wants
    const uint32_t data = Data(ctx, unit), request = frame.Address(0);
    request::Begin(request, request::kChangeMode, builder);
    const bool isBuilding = True(Call(ctx, base, player_has_starting_character, builder));
    Store8(request + request::kBuilds, isBuilding ? 0 : 1);
    Call(ctx, base, object_get_origin, unit, request + request::kUnitPlace);
    Copy(request + request::kUnitForward, data + 96, 24);  // its two directions, forward and up
    // And where the thing is that the player holds
    if (const uint32_t held = Load32(HeldAt(ctx, builder)); held != kNone)
        if (const uint32_t object = ObjectOf(ctx, held); object != kNone)
        {
            Call(ctx, base, object_get_origin, object, request + request::kObjectPlace);
            Call(ctx, base, object_get_orientation, object, request + request::kObjectForward, request + request::kObjectUp);
        }
    return Call(ctx, base, player_ask_host_for_change, request);
})

// Tells which of the players who want to build or to play may change to that now. Who does it already isn't among them.
//   In:  r3 wished: one bit for each player: 1 wants to build, 0 wants to play
//   Out: r3 = one bit for each player who changes
// (name unconfirmed)
H3_REPLACE_INT(8226F1F8, forge_allowed_builders, {
    const uint32_t wished = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t players = frame.Address(0);
    Store32(players + 12, kNone);
    Store32(players + 8, kNone);
    Store32(players + 4, TlsSlot(ctx, kPlayers));
    uint32_t allowed = 0;
    // All players who have a character
    while (True(Call(ctx, base, iterator_next_skipping_unowned, players)))
    {
        const uint32_t player = Load32(players + 8), bit = ShiftBit(Signed16(player));
        const bool wantsToBuild = (wished & 0xFFFF & bit) != 0, isBuilder = True(Call(ctx, base, player_has_starting_character, player));
        if (wantsToBuild == isBuilder)
            continue;
        // Can they become a builder, or a fighter?
        const uint32_t mayChange =
            wantsToBuild ? Call(ctx, base, forge_player_become_builder, player) : Call(ctx, base, forge_player_become_fighter, player);
        allowed = (True(mayChange) ? allowed | bit : allowed & ~bit) & 0xFFFF;
    }
    return allowed;
})

// Changes a player between building and playing, if that is possible now.
//   In:  r3 engine: the kind of game
//        r4 builder: the player who builds
//        r5 stopsBuilding: 0 to build, 1 to play
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226F308, forge_set_mode, {
    constexpr uint32_t kCloseWindows = 232;  // one of the functions of a kind of game
    const uint32_t engine = ctx.r3.u32, builder = ctx.r4.u32, stopsBuilding = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t builders = Load16(forge::Match(ctx) + forge::kBuilders);
    // It is so already
    const bool isBuilding = True(Call(ctx, base, player_has_starting_character, builder));
    if ((isBuilding ? 0u : 1u) == stopsBuilding)
        return ctx.r3.u32;

    // Is that possible now? For example, there must be room where they are
    const uint32_t bit = ShiftBit(builder & 0xFFFF);
    const uint32_t wished = stopsBuilding == 0 ? (builders | bit) & 0xFFFF : builders & ~bit;
    if ((Call(ctx, base, forge_allowed_builders, wished) & 0xFFFF & bit) == 0)
        return ctx.r3.u32;
    Store16(forge::Match(ctx) + forge::kBuilders, wished);
    Call(ctx, base, engine_state_note_change, forge::kBuildersHaveChanged);

    if (stopsBuilding != 1)
    {
        // A builder holds things at the usual distance, and sees the markers that show where each thing belongs
        StoreFloat(forge::ReachAt(ctx, builder), Real(kUsualDistance));
        return Call(ctx, base, map_variant_show_markers, forge::Match(ctx) + forge::kMap, 1u);
    }
    // They want to play: close the windows that they have open, for each controller that plays for them
    if (builder != kNone)
        for (uint32_t last = kNone;;)
        {
            const uint32_t controller = Call(ctx, base, player_next_user_get, builder, last);
            if (controller == kNone)
                break;
            CallMethod(ctx, base, engine, kCloseWindows, controller);
            last = controller;
        }
    // And let go of what they hold, and hide the markers
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, forge_let_go, builder, 0u, 0u);
    return Call(ctx, base, map_variant_show_markers, forge::Match(ctx) + forge::kMap, 0u);
})

// Forgets a thing that is gone: nobody holds it any more, and nobody looks at it.
//   In:  r4 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226F448, forge_object_is_gone, {
    const uint32_t object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The leading console tells the others who holds what, so here only they change it
    const uint32_t holder = Call(ctx, base, object_get_rules_player, object);
    if (holder != kNone && Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        Store32(forge::HeldAt(ctx, holder), kNone);
    // Nobody looks at it any more
    for (uint32_t player = 0; player < forge::kPlayerCount; ++player)
    {
        const uint32_t lookedAt = forge::Match(ctx) + forge::kLookedAt + player * 4;
        if (Load32(lookedAt) == object)
            Store32(lookedAt, kNone);
    }
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return holder;
    return Call(ctx, base, forge_object_came_to_rest, object, kNone, 1u);
})

// Forgets the rules for building when the game ends.
// (name unconfirmed)
H3_REPLACE_INT(8226F958, forge_end, {
    Store32(kForgeRules, 0);
    return ctx.r3.u32;
})

// Prepares a game about building a map: nobody builds, nobody holds anything.
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8226F968, forge_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t forge = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE18C;
    if (forge != 0)
    {
        // Nothing is chosen, and nothing is shown
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59582, 0);
        Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 59580, 0);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59582, 0);
        const double zero = Real(kZero);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59582, 8);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59582, 12);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59587, 0);
        StoreFloat(TlsSlot(ctx, tls::kGameEngineGlobals) + 59600, zero);
        StoreFloat(TlsSlot(ctx, tls::kGameEngineGlobals) + 59596, zero);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59585, 0);
        StoreFloat(TlsSlot(ctx, tls::kGameEngineGlobals) + 59592, zero);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59584, 0);
        StoreFloat(TlsSlot(ctx, tls::kGameEngineGlobals) + 59588, zero);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59583, 9);
        Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59586, 0);
    }
    Call(ctx, base, memory_fill, forge, 0u, 1864u);
    // The rules of Forge
    const uint32_t rules = RulesOfMatch(ctx);
    CallMethod(ctx, base, rules + 4, 32, 5u, kForgeRules);
    // Nobody builds yet, and nobody holds anything or looks at anything
    Store16(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748, 0);
    // Nothing is noted yet in any of the 16 places
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE198, kNone, 16);
    // Nothing is noted yet in any of the 16 places
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE458, kNone, 16);
    SetToZero(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE498, 16);
    // No loose things
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE4A8, kNone, 64);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59560, 0);
    Store8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59572, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59576, kNone);
    // Everything is held in the usual distance
    for (uint32_t i = 0, distanceAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE1D8; i < 16; ++i, distanceAt += 4)
        StoreFloat(distanceAt, Real(kUsualDistance));
    // How much memory all things of a map may use
    const uint32_t rulesNow = Load32(kGameGlobalsTag);
    if (rulesNow == 0)
        return 1;
    const uint32_t multiplayer = TagData(Load32(rulesNow + 416));
    if (multiplayer == 0)
        return 1;
    const uint32_t universal = Load32(multiplayer + 16);
    if (universal == 0)
        return 1;
    const uint32_t sandbox = Load32(universal + 280);
    if (sandbox == 0)
        return 1;
    Store32(kLookedAtEffect, Load32(sandbox + 464));
    return 1;
})

// Prepares a round of building.
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8226FB80, forge_begin_round, {
    GuestFrame frame(ctx, base, 32);
    // This console leads the game: make all things of the map, and count what they cost (256 tells it to the others)
    if (!(Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient))
    {
        Call(ctx, base, map_variant_make_missing_objects, TlsSlot(ctx, tls::kGameEngineGlobals) + 120);
        Call(ctx, base, map_variant_count_money, TlsSlot(ctx, tls::kGameEngineGlobals) + 120);
        Call(ctx, base, engine_state_note_change, 256u);
    }
    Call(ctx, base, map_variant_show_markers, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, 0u);
    // Nothing is noted yet in any of the 64 places
    // 64 loose things (+58536), +59560 how many there are, +59576 the thing whose limits are shown
    FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 0xE4A8, kNone, 64);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59560, 0);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59576, kNone);
    return 1;
})

// Hands the changed map on when a player joins.
//   Out: r3 = where the map is
// (name unconfirmed)
H3_REPLACE_INT(8226FC58, forge_new_player_map, {
    const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + 380;
    Call(ctx, base, level_get_box, map);
    return map;
})

// Puts all things on the map back, unless a film is shown.
//   In:  r3 engine: the kind of game
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226FC70, forge_reset_objects, {
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    // The film tells itself what happens
    if (True(isFilm))
        return isFilm;
    // Function 58 closes the windows of all players (kNone)
    const uint32_t done = CallMethod(ctx, base, engine, 232, kNone);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return done;
    if (Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 372) <= 0)
        return done;
    uint32_t markAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 424;
    for (uint32_t thing = 0; int32_t(thing) < Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 372); ++thing)
    {
        const uint32_t marks = Load16(markAt);
        // 84 bytes for each thing. What the bits 2 and 64 together mean isn't known. 8 tells the others what stands in this place
        if (((marks >> 6) & 1) != 0 && ((marks >> 1) & 1) != 0)
            Call(ctx, base, network_note_map_place_change, thing, 1u, 0u);
        Call(ctx, base, network_note_map_place_change, thing, 8u, 0u);
        markAt = markAt + 84;
    }
    return ctx.r3.u32;
})

// Lets a player begin to play when they waited for that.
//   In:  r3 engine: the kind of game
//        r4 builder: the player who builds
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226FD60, forge_player_is_ready, {
    const uint32_t engine = ctx.r3.u32, builder = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // +57748: one bit for each player who builds
    if ((ShiftBit(uint32_t(uint16_t(builder))) & SignedShort(TlsSlot(ctx, tls::kGameEngineGlobals) + 57748)) == 0)
        return engine;
    // The leading console decides that
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    const uint32_t mayNot = Call(ctx, base, forge_player_become_builder, builder);
    // They could become a builder after all, so they stay one
    if (True(mayNot))
        return mayNot;
    return Call(ctx, base, forge_set_mode, engine, builder, 1u);
})

// Ends the building of a player.
//   In:  r3 engine: the kind of game
//        r4 builder: the player who builds
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226FE18, forge_player_leaves_mode, {
    const uint32_t engine = ctx.r3.u32, builder = ctx.r4.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return engine;
    return Call(ctx, base, forge_set_mode, engine, builder, 1u);
})

// Does nothing.
H3_REPLACE_INT(8226FE4C, do_nothing_8226fe4c, {
    return ctx.r3.u32;
})

// One step for a player: moves what they hold, and brings back what they left behind.
//   In:  r3 engine: the kind of game
//        r4 builder: the player who builds
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82270F60, forge_update_player, {
    const uint32_t engine = ctx.r3.u32, builder = ctx.r4.u32;
    constexpr uint32_t kUnit = 40, kUsersOfPlayers = 116, kParent = 16, kVehicle = 1;
    constexpr uint32_t kSpecialBits = 872, kCantBeHurt = 1, kIsHidden = 1, kBodyBits = 172, kHasBodies = 1 << 7;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = Call(ctx, base, match_update_player, engine, builder);
    // Is the player in the level? Then see what they look at. Do they play at this console? Then look at their buttons
    if (Load32(TlsElement(ctx, kPlayers, builder, 880) + kUnit) != kNone)
    {
        answer = Call(ctx, base, forge_update_looked_at, engine, builder);
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kUsersOfPlayers + (builder & 0xFFFF) * 4) != kNone)
            answer = Call(ctx, base, forge_update_buttons, engine, builder);
    }
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return answer;
    // This console leads the game. Whoever builds flies around as a small eye; their body has to stay hidden for that time
    answer = Call(ctx, base, player_has_starting_character, builder);
    if (!True(answer))
        return answer;
    const uint32_t body = Call(ctx, base, player_find_hidden_body, builder);
    if (body == kNone)
        return body;
    // It leaves what it hangs on, or gets out of the vehicle
    uint32_t top = body;
    while (Load32(Data(ctx, top) + kParent) != kNone)
        top = Load32(Data(ctx, top) + kParent);
    answer = body;
    if (top != body)
        answer = Load8(ObjectEntry(ctx, top) + 3) == kVehicle ? Call(ctx, base, unit_begin_plain_task, body, actions::kVehicleExitImmediate)
            : Call(ctx, base, objects_detach, body);
    // It can't be hurt, isn't seen and doesn't move
    const uint32_t data = Data(ctx, body);
    if ((Load8(data + kSpecialBits) & kCantBeHurt) == 0)
    {
        Store8(data + kSpecialBits, Load8(data + kSpecialBits) | kCantBeHurt);
        answer = Call(ctx, base, object_changed, body, 0x40000000u);
    }
    if ((Load32(data + 4) & kIsHidden) == 0)
        answer = Call(ctx, base, object_set_hidden, body, 1u);
    if ((Load8(ObjectEntry(ctx, body) + 2) & 1) != 0)
        answer = Call(ctx, base, object_deactivate, body, 0u);
    return (Load32(data + kBodyBits) & kHasBodies) != 0 ? Call(ctx, base, object_remove_bodies_from_world, body) : answer;
})

// On consoles that don't lead the game: stops the things that others hold when they are too far from where they should be. And on all
// consoles: draws the area of the thing that somebody looks at.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271120, forge_update_held_objects, {
    using namespace forge;
    // The cosine of 18 degrees, 0.95; once as a float, once as a double
    constexpr uint32_t kSameDirection = 0x8202215C, kSameDirectionDouble = 0x82058C40, kWhite = 0x8203AC90;
    constexpr uint32_t kMostObjects = 640, kIsMovable = 1u << 20;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    // First what happens to the things of the map
    Call(ctx, base, map_variant_update_each_tick, Match(ctx) + kMap);
    const bool isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;

    // A times B, for two directions: 1 if they are the same, 0 for a right angle
    const auto Dot = [](uint32_t a, uint32_t b) {
        return Single(Real(a) * Real(b) + Single(Real(a + 4) * Real(b + 4) + Single(Real(a + 8) * Real(b + 8))));
    };
    // Compares where the thing is with where the leading console says that it is. If it is far away from there, it doesn't fly on
    const auto StopIfFarAway = [&](uint32_t object, uint32_t data) {
        const uint32_t turning = frame.Address(0), velocity = frame.Address(16), forward = frame.Address(32), place = frame.Address(48),
                       up = frame.Address(64);
        Call(ctx, base, object_get_origin, object, place);
        Call(ctx, base, object_get_orientation, object, forward, up);
        const uint32_t index = SignedShort(data + 24);
        if (index == kNone)
            return;
        const uint32_t entry = index < kMostObjects ? Match(ctx) + kObjects + index * kObjectSize : 0;
        const uint32_t wantedPlace = entry + 16, wantedForward = entry + 28, wantedUp = entry + 40;
        Call(ctx, base, object_definition_get_bounding_radius, Load32(data));
        const double size = ctx.f1.f64;
        const double x = Single(Real(wantedPlace) - Real(place)), y = Single(Real(wantedPlace + 4) - Real(place + 4)),
                     z = Single(Real(wantedPlace + 8) - Real(place + 8));
        const double sameForward = Dot(wantedForward, forward), sameUp = Dot(wantedUp, up);
        Call(ctx, base, object_get_velocities, object, velocity, turning);
        // More than half its size away from there
        if (Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) > Single(size * Real(kHalf)))
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(velocity + axis, Real(kZero));
        // Turned away by more than 18 degrees
        if (sameForward < Real(kSameDirection) || sameUp < std::bit_cast<double>(Load64(kSameDirectionDouble)))
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(turning + axis, Real(kZero));
        Call(ctx, base, object_set_velocities_and_wake, object, velocity, turning);
    };
    for (uint32_t player = 0; isClient && player < kPlayerCount; ++player)
    {
        const uint32_t held = Load32(HeldAt(ctx, player));
        if (held == kNone)
            continue;
        const uint32_t object = ObjectOf(ctx, held);
        if (object == kNone)
            continue;
        const uint32_t data = Data(ctx, object), handle = PlayerHandle(ctx, player);
        if ((Load32(data + 172) & kIsMovable) == 0)
            Call(ctx, base, forge_set_movable, object, 1u);
        // What the players at this console hold is moved by this console itself
        if (!True(Call(ctx, base, player_belongs_to_this_console, handle)))
            StopIfFarAway(object, data);
    }

    // Draw the area of the thing that somebody looks at, such as the ball around a flag's stand
    const uint32_t shownAt = Match(ctx) + kShownArea, map = Match(ctx) + kMap, shown = Load32(shownAt);
    if (shown == kNone)
        return ctx.r3.u32;
    const uint32_t shownData = Call(ctx, base, object_try_and_get_and_verify_type, shown, kNone);
    if (shownData == 0)
        return 0;
    // It has no settings for matches, and so no area
    if (Load16(Data(ctx, shown) + 340) == 0xFFFF)
    {
        Store32(shownAt, kNone);
        return shownData;
    }
    if (Load16(shownData + 24) == 0xFFFF)
        return shownData;
    const uint32_t entry = frame.Address(80), shapeOfArea = entry + object::kSettings + 7;
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, map, SignedShort(shownData + 24), entry);
    if (Load8(shapeOfArea) == 0)
        return ctx.r3.u32;
    const uint32_t area = frame.Address(80);
    Call(ctx, base, unit_describe_body, shown, area);
    return Call(ctx, base, area_show, area, kWhite, shown);
})

// Fills in the state of building that is sent to a console: nobody holds anything.
//   In:  r3 engine: the kind of game
//        r5 out: gets the state
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271458, forge_state_begin, {
    const uint32_t engine = ctx.r3.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, out, 0u, 136u);
    const uint32_t done = CallMethod(ctx, base, engine, 248, out);
    Store16(out + 54, 0);
    // Nothing is noted yet in any of the 16 places
    FillWords(out + 56, kNone, forge::kPlayerCount);
    Store32(out + 120, kNone);
    Store16(out + 52, 0);
    Store32(out + 132, 10);
    return done;
})

// Takes over the state of building from the leading console; only the parts that have changed.
//   In:  r3 engine: the kind of game
//        r4 changes: one bit for each part
//        r6 state: the new state: what all kinds of games share, +52 the money spent, +54 who builds, +56 what each player holds,
//             +128 how many things there are, +132 the setting of the map
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822716B8, forge_state_receive, {
    constexpr uint32_t kSharedByAll = 0x3F, kReceive = 256;  // the first six bits; one of the functions of a kind of game
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    uint32_t hasWorked = 1;
    if ((changes & kSharedByAll) != 0)
        hasWorked = True(CallMethod(ctx, base, engine, kReceive, changes & kSharedByAll, state, state)) ? 1 : 0;

    if ((changes & forge::kBuildersHaveChanged) != 0)
        if (const uint32_t builders = Load16(state + 54); builders != SignedShort(forge::Match(ctx) + forge::kBuilders))
            Store16(forge::Match(ctx) + forge::kBuilders, builders);

    if ((changes & forge::kHeldHasChanged) != 0)
        for (uint32_t player = 0; player < forge::kPlayerCount; ++player)
        {
            const uint32_t heldAt = state + 56 + player * 4, held = Load32(heldAt);
            if (Load32(forge::HeldAt(ctx, player)) == held)
                continue;
            // A player at this console has let go: the next thing is held in the usual distance again
            if (held == kNone && True(Call(ctx, base, player_belongs_to_this_console, forge::PlayerHandle(ctx, player))))
                StoreFloat(forge::ReachAt(ctx, player), Real(kUsualDistance));
            Store32(forge::HeldAt(ctx, player), Load32(heldAt));
        }

    // Only whole numbers are sent, so the exact one stays as long as it fits
    if ((changes & forge::kMoneyHasChanged) != 0)
        if (const uint32_t spent = SignedShort(state + 52); spent != Signed16(ToWhole(Real(forge::Match(ctx) + forge::kSpent))))
            StoreFloat(forge::Match(ctx) + forge::kSpent, ToReal(spent));
    if ((changes & forge::kObjectCountHasChanged) != 0)
        Store16(forge::Match(ctx) + forge::kObjectCount, Load32(state + 128));
    if ((changes & forge::kMapSettingHasChanged) != 0)
        Store32(forge::Match(ctx) + forge::kMapSetting, Load32(state + 132));
    return hasWorked;
})

// Gives what a building player can do.
//   In:  r3 first: given back
//        r4 builder: the player who builds
//        r5 out: gets the settings
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271890, forge_player_traits, {
    const uint32_t first = ctx.r3.u32, builder = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return first;
    const uint32_t isBuilding = Call(ctx, base, player_has_starting_character, builder);
    if (!True(isBuilding))
        return isBuilding;
    // Builders have the abilities that the rules of Forge give them (+436)
    return Call(ctx, base, player_traits_copy, out, Load32(kForgeRules) + 436, 0u);
})

// Tidies up after the map was made anew: makes what is missing, lets players who built play again, and forgets things that are gone.
//   In:  r3 engine: the kind of game
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271910, forge_objects_are_replaced, {
    using namespace forge;
    constexpr uint32_t kCharacters = 1 << 0;  // a type of object
    constexpr uint32_t kIsGone = 2;           // a mark of a player
    const uint32_t engine = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // Parts of the map that no other console knows yet
    for (uint32_t part = 0; part < kPartCount; ++part)
        if (Load32(Match(ctx) + kSharedParts + part * 4) == kNone)
            Call(ctx, base, map_variant_share_part, part);
    // Things that the map has but that aren't there
    Call(ctx, base, map_variant_make_missing_objects, Match(ctx) + kMap);
    for (uint32_t index = 0; int32_t(index) < Short(Match(ctx) + kObjectCount); ++index)
        Call(ctx, base, network_note_map_place_change, index, kObjectHasChanged, 0u);

    // Go through all players. While someone builds, their own character waits hidden somewhere
    const uint32_t search = frame.Address(0);  // {the entry, the table, the handle, the number}
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, search)))
    {
        const uint32_t player = Load32(search + 8);
        const uint32_t hiddenBody = Call(ctx, base, player_find_hidden_body, player);
        const bool isBuilding = True(Call(ctx, base, player_has_starting_character, player)), hasHiddenBody = hiddenBody != kNone;
        if (isBuilding && hasHiddenBody)
        {
            // As it should be: go back into that character
            Call(ctx, base, forge_set_mode, engine, player, 1u);
            continue;
        }
        if (!isBuilding && !hasHiddenBody)
            continue;
        // The two don't fit together. Delete what they have, they come back as a new character that doesn't build
        if (hasHiddenBody)
            Call(ctx, base, object_delete, hiddenBody);
        if (const uint32_t unit = Load32(Load32(search) + 40); unit != kNone)
        {
            Call(ctx, base, player_set_unit, player, kNone);
            Call(ctx, base, object_delete, unit);
            if (!hasHiddenBody)
                Call(ctx, base, object_delete_simulation_entity, unit);
        }
        const uint32_t builders = Match(ctx) + kBuilders;
        Store16(builders, Load16(builders) & ~ShiftBit(Signed16(player)));
        Call(ctx, base, engine_state_note_change, kBuildersHaveChanged);
    }

    // Characters that belong to nobody, now (+380) and before (+384), and are hidden are taken away
    BeginObjectSearch(search, kCharacters);
    while (True(Call(ctx, base, object_iterator_next, search)))
        if (const uint32_t data = Load32(search); Load32(data + 380) == kNone && Load32(data + 384) == kNone)
            if (const uint32_t object = Load32(search + 20); True(Call(ctx, base, object_or_parent_is_hidden, object)))
                Call(ctx, base, object_delete, object);

    // Nobody holds a thing without a character, or after leaving the game
    for (uint32_t player = 0; player < kPlayerCount; ++player)
        if (const uint32_t heldAt = HeldAt(ctx, player); Load32(heldAt) != kNone)
            if (const uint32_t data = TlsElement(ctx, kPlayers, player, 880); Load32(data + 40) == kNone || (Load32(data + 4) & kIsGone) != 0)
                Store32(heldAt, kNone);
    Call(ctx, base, engine_state_note_change, kHeldHasChanged);
    Store32(Match(ctx) + kShownArea, kNone);
    return ctx.r3.u32;
})
