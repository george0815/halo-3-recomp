// Functions for the rules of a match (marks above players and balls), and for things that are attached to others, hit or placed in the
// level.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820CC528, named_lock_remove_from_list);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E8BF0, object_animation_graph_has_mode);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(82108278, light_get_marker_matrix);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(821EC830, data_array_connect);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(822DFE08, memory_store_take);
H3_GAME_FUNCTION(822E0008, memory_store_free);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E9190, oddball_update_ball_return);
H3_GAME_FUNCTION(822E9370, engine_objective_update);
H3_GAME_FUNCTION(822FC828, nodes_compose);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231ABC8, object_disconnect_from_map);
H3_GAME_FUNCTION(8231B138, object_axes_orthonormalize);
H3_GAME_FUNCTION(8231B248, object_place_on_marker);
H3_GAME_FUNCTION(8231B438, object_attach_to_node);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(82321558, unit_apply_placement);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(82327E80, unit_give_starting_weapons);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82329148, unit_has_weapon);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82337350, object_hit_from_outside);
H3_GAME_FUNCTION(823376A8, object_ask_children_to_break);
H3_GAME_FUNCTION(8233C260, damage_pass_to_riders);
H3_GAME_FUNCTION(8233D538, object_region_get_point);
H3_GAME_FUNCTION(8233E310, positions_weight_at_point);
H3_GAME_FUNCTION(8234D358, weapon_barrel_ask_for_shot);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234E2F8, weapon_trigger_reset);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235D0A8, item_set_size_for_holder);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(8250CA68, reference_frame_attach_object);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_8260C370);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::RulesOfMatch;
    namespace actions = h3::native::actions;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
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
    constexpr uint32_t kMinusZero = 0x82000AA8;  // -0.0: the number that the turned-over axes get in their first part
    constexpr uint32_t kBaseFunctions = 0x82001990;  // the list of functions that is left of the object at the end
    constexpr uint32_t kNowhereX = 0x82029720;  // what a place is when there is none
    constexpr uint32_t kNowhereY = 0x82029724;
    constexpr uint32_t kNowhereZ = 0x82029728;
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kUnmoved = 0x8203AAC8;  // a matrix that changes nothing: size 1, not turned, not moved
    constexpr uint32_t kUpX = 0x8203AAE4;  // the direction up
    constexpr uint32_t kUpY = 0x8203AAE8;
    constexpr uint32_t kUpZ = 0x8203AAEC;
    constexpr uint32_t kFarSquared = 0x82058C2C;  // 0.80999994: a distance, multiplied by itself
    constexpr uint32_t kFreeMemory = 0x827244E4;  // the function that gives memory back

    constexpr uint32_t kIsHole = 0x800000, kIsGround = 0x400000;  // in an object's flags: what it is for the AI's map of ways

    // What the AI's map of ways does with an object that stands in the level: it is a hole in the map, a part of the ground, something that is
    // avoided
    // while it moves about, or nothing at all
    enum Policy : uint32_t { kHole = 0, kGround = 1, kAvoided = 2, kNothing = 3 };

    // Sets the two flags for that. Gives nothing back; a part of the ground also brings ways of its own, but only a crate does that here
    void SetPolicyFlags(uint32_t flagsAt, uint32_t policy)
    {
        if (policy == kHole || policy == kNothing)
            Store32(flagsAt, Load32(flagsAt) | kIsHole);
    }
}

// A character changes the way it moves. If a body of the physics has carried it until now, its object is put where that body is; and the push
// with which the character goes away is taken out of the speed of the body, so that nothing gets faster than before.
//   In:  r3 movement: the data of the new way to move: {.., +24 the push, a direction with a length}
//        r4 object: the character
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822DF868, movement_take_push_from_body, {
    const uint32_t movement = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kBody = 160, kParent = 16, kBodySize = 144, kPush = 24;
    const auto BodyData = [&](uint32_t body) { return (body & 0xFFFF) * kBodySize + Load32(Load32(kPhysicsBodies) + 68); };
    const uint32_t data = Data(ctx, object), body = Load32(data + kBody);
    uint32_t last = movement;
    if (body != kNone)
    {
        // Where is the body? The place stands at the end of the matrix
        const uint32_t matrix = frame.Address(16), place = matrix + 40;
        last = Call(ctx, base, light_get_marker_matrix, BodyData(body), matrix);
        // Only something that isn't attached to something else can be moved there
        if (Load32(Data(ctx, object) + kParent) == kNone)
            last = Call(ctx, base, object_move_and_tell, object, place, 0u, 0u, 0u, 0u);
    }
    const uint32_t bodyNow = Load32(data + kBody);
    if (bodyNow == kNone)
        return last;
    // How strong is the push? Up to 1, the body keeps its speed
    const uint32_t bodyData = BodyData(bodyNow), push = movement + kPush;
    Call(ctx, base, vector3d_normalize, push);
    const double strength = ctx.f1.f64, one = Real(kOne);
    if (!(strength > one))
        return push;
    // How fast does the body already move that way?
    const uint32_t speed = frame.Address(0);
    Call(ctx, base, physics_body_part_get_velocity, bodyData, 0u, speed);
    const double along = Single(Real(push) * Real(speed) + Single(Real(push + 4) * Real(speed + 4) + Single(Real(push + 8) * Real(speed + 8))));
    if (!(along > one))
        return bodyData;
    // Take away what is above 1, but not more than it has
    const double above = Single(strength - one), taken = along > above ? above : along;
    for (const uint32_t axis : {0u, 4u, 8u})
        StoreFloat(speed + axis, Single(Real(speed + axis) - Single(Real(push + axis) * taken)));
    return Call(ctx, base, body_part_set_speed, bodyData, 0u, speed);
})

// Takes memory for the physics engine. The physics engine calls it through its list of memory functions.
//   In:  r3 store: the store of memory
//        r4 size: how many bytes
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(822DFCD0, memory_store_take_for_physics, {
    const uint32_t store = ctx.r3.u32, size = ctx.r4.u32;
    return Call(ctx, base, memory_store_take, store, 0u, size);
})

// Gives back memory of the physics engine.
//   In:  r3 store: the store of memory
//        r4 memory: what is given back
// (name unconfirmed)
H3_REPLACE_INT(822DFCE0, memory_store_free_for_physics, {
    const uint32_t store = ctx.r3.u32, memory = ctx.r4.u32;
    return Call(ctx, base, memory_store_free, store, memory);
})

// Asks an object of the physics library to do its work for each entry of a list, one after the other (library code).
//   In:  r3 worker: the object; its fifth function does the work
//        r4 list: the entries, 4 bytes each
//        r5 count: how many
//        r6 second: something that the function gets each time
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822DFDA8, shapes_call_for_each, {
    const uint32_t worker = ctx.r3.u32, list = ctx.r4.u32, count = ctx.r5.u32, second = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kWork = 16;
    if (int32_t(count) <= 0)
        return worker;
    // (The 0 at the end is where the original counts on, for the function's third argument)
    for (uint32_t i = 0; i < count; ++i)
        CallMethod(ctx, base, worker, kWork, Load32(list + i * 4), second, 0u);
    return ctx.r3.u32;
})

// Ends the object that looks after the memory of the physics engine: takes its lock off the list of locks and tidies up its parts.
//   In:  r3 memory: the object
//        r4 flags: bit 0: give its own memory back too
// (name unconfirmed)
H3_REPLACE_INT(822E04D0, physics_memory_destroy, {
    const uint32_t memory = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(memory, kBaseFunctions);
    Call(ctx, base, named_lock_remove_from_list, memory + 0x384D50);
    Call(ctx, base, sub_8260C370, memory);
    // The caller may own the memory itself
    if ((flags & 1) == 0)
        return memory;
    CallIndirect(ctx, base, Load32(kFreeMemory), memory);
    return memory;
})

// Tells how many points are needed to win, for the kinds of matches that only look into their rules for that (nine of the ten).
//   In:  r3 the kind of match: not used
//   Out: r3 = the number, 0 outside of a match
// (name unconfirmed)
H3_REPLACE_INT(822E0F20, match_kind_get_points_to_win, {
    constexpr uint32_t kFunctionsOfRules = 4, kPointsOfRules = 28;
    const uint32_t rules = RulesOfMatch(ctx);
    return rules == 0 ? 0 : CallMethod(ctx, base, rules + kFunctionsOfRules, kPointsOfRules);
})

// Works out for one seat at the screen which players get a mark on the display (the arrow or name above their head), and puts the marks
// into the seat's list. The rules of the match decide who gets one, and what it looks like.
//   In:  r3 rules: the rules of the match (an object with functions)
//        r4 seat: the number of the seat
//        r5 ownPlayer: the player whose view it is
// (name unconfirmed)
H3_REPLACE_INT(822E11E0, match_draw_player_marks, {
    const uint32_t rules = ctx.r3.u32, seat = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    uint32_t answer = 0;
    // Nobody sits there: nothing to do
    if (seat == kNone)
        return rules;
    const uint32_t seatPlayer = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((seat + 46) << 2));
    if (seatPlayer == kNone)
        return rules;
    // Go through all players
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    const uint32_t found = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    if (!True(found))
        return found;
    do
    {
        const uint32_t player = Load32(frame.Address(8));
        // The rules' function 24 says whether this player's mark is to be seen, function 23 describes the mark
        const uint32_t isShown = CallMethod(ctx, base, rules, 96, seat, player);
        if (True(isShown))
        {
            const uint32_t hasMark = CallMethod(ctx, base, rules, 92, seat, player, ownPlayer,
                (uint32_t(uint8_t(isShown)) == 0 ? 1u : 0u), frame.Address(16));
            if (True(hasMark))
                marks::ShowMark(ctx, base, seat, frame.Address(16));
        }
        // When someone else is watched, that player's mark is asked for too
        else if (player == ownPlayer && ownPlayer != seatPlayer)
        {
            const uint32_t hasOwnMark = CallMethod(ctx, base, rules, 92, seat, player, ownPlayer,
                (uint32_t(uint8_t(isShown)) == 0 ? 1u : 0u), frame.Address(16));
            if (True(hasOwnMark))
                marks::ShowMark(ctx, base, seat, frame.Address(16));
        }
        answer = Call(ctx, base, players_iterator_next_active, frame.Address(0));
    } while (True(answer));
    return answer;
})

// Tells whether the mark above a player is shown to someone: always for friends, whose marks are seen through walls, but only in some
// states of the player.
//   In:  r3 rules: the rules of the match
//        r4 seat: the number of the seat at the screen
//        r5 player: the player who may get a mark
//   Out: r3 = 1 if the mark is shown
// (name unconfirmed)
H3_REPLACE_INT(822E16A8, match_player_mark_is_shown, {
    const uint32_t rules = ctx.r3.u32, seat = ctx.r4.u32, player = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Who sits there? Nobody sees a mark above themselves
    const uint32_t viewer = seat != kNone ? Load32(((seat + 46) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals)) : kNone;
    if (viewer == kNone)
        return 0;
    if (viewer == player)
        return 0;
    const uint32_t functions = Load32(rules);
    const uint32_t areEnemiesAt = Load32(functions + 180);
    const uint32_t viewerData = TlsElement(ctx, kPlayers, viewer, 880);
    const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
    // Ask the rules about the two teams
    const uint32_t areEnemies = CallIndirect(ctx, base, areEnemiesAt, rules, Load32(viewerData + 312), Load32(playerData + 312), functions,
        areEnemiesAt, rules, uint32_t(uint16_t(player)) * 880, viewerData);
    // Friends, and players without a body
    if (uint32_t(uint8_t(areEnemies)) == 0 || Load32(playerData + 40) != kNone)
    {
        const uint32_t markState = Load8(playerData + 741);
        if (markState == 3)
            return 1;
        if (uint32_t(uint8_t(areEnemies)) == 0 && markState == 2)
            return 1;
    }
    return 0;
})

// Copies the traits (speed, health, weapons ..) that every player has in this match from the settings of the rules.
//   In:  r5 traits: where they go
// (name unconfirmed)
H3_REPLACE_INT(822E1A38, match_get_base_traits, {
    const uint32_t traits = ctx.r5.u32;
    const uint32_t variant = RulesOfMatch(ctx);
    return Call(ctx, base, player_traits_copy, traits, variant + 308, 0u);
})

// Asks something about the team of a player.
//   In:  r4 the player
// (name unconfirmed)
H3_REPLACE_INT(822E1A70, match_team_ask_of_player, {
    const uint32_t player = ctx.r4.u32;
    return Call(ctx, base, team_get_role, Load32(TlsElement(ctx, kPlayers, player, 880) + 312));
})

// Finds the number of the text that belongs to the kind of game that is played, in the game's list for matches.
//   In:  r3 rules: what the rules of the match can do (a list of functions); the first one tells which kind of game it is
//   Out: r3 = what is in the list
// (name unconfirmed)
H3_REPLACE_INT(822E1DE8, match_get_text_for_event, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kMatchTag = 416, kKinds = 16, kKindSize = 16, kText = 360;
    const uint32_t getKind = Load32(Load32(rules)), definition = TagData(Load32(Load32(kGameGlobalsTag) + kMatchTag));
    // There is a row for each kind of game
    const uint32_t rows = Load32(definition + kKinds);
    return Load32(rows + CallIndirect(ctx, base, getKind, rules) * kKindSize + kText);
})

// Puts a mark on the display for each ball of an Oddball match that lies around, and then the marks above the players.
//   In:  r3 rules: the rules of the match
//        r4 seat: the number of the seat at the screen
//        r5 player: the player whose view it is
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822E7EE8, oddball_draw_ball_marks, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kMostBalls = 5, kIsHeld = 353, kHolder = 364, kMiddle = 32;
    const uint32_t rules = ctx.r3.u32, seat = ctx.r4.u32, player = ctx.r5.u32;
    const uint32_t mark = frame.Address(0), place = mark + marks::kPlace;
    for (uint32_t i = 0; i < kMostBalls; ++i)
    {
        // {which object, .., +12 who carries it}. One that somebody carries gets no mark of its own
        const uint32_t record = Call(ctx, base, engine_record_find, i);
        const uint32_t ball = record != 0 ? Load32(record) : kNone;
        if (ball == kNone || Load32(record + 12) != kNone)
            continue;
        Store32(mark + marks::kObject, ball);
        Store32(mark + marks::kKind, marks::kThingOrPlace);
        Store32(mark + marks::kPicture, marks::kBall);
        Store32(mark + marks::kWhose, marks::kNobodys);
        Store32(mark + marks::kBits, 65);
        StoreFloat(mark + marks::kHowClear, Real(kOne));
        Store16(mark + marks::kLetters, 0);
        // If somebody holds it after all, over their head, otherwise at its middle
        const uint32_t data = Data(ctx, ball);
        if (Load8(data + kIsHeld) == 0)
            Copy(place, data + kMiddle, 12);
        else
            Call(ctx, base, object_get_head_position, Load32(data + kHolder), place);
        marks::ShowMark(ctx, base, seat, mark);
    }
    // The players' marks are the same as in other kinds of matches
    return Call(ctx, base, match_draw_player_marks, rules, seat, player);
})

// If a player carries the ball, the traits that the settings give to the carrier are laid over their own.
//   In:  r4 the player
//        r5 traits: the player's traits
// (name unconfirmed)
H3_REPLACE_INT(822E8178, oddball_get_carrier_traits, {
    const uint32_t player = ctx.r4.u32, traits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t weaponOfType = Call(ctx, base, player_find_weapon_of_type, player, 2u);
    if (weaponOfType == kNone)
        return weaponOfType;
    return Call(ctx, base, player_traits_copy, traits, Load32(kOddballRules) + 448, 0u);
})

// Each tick: looks after every ball of an Oddball match, puts lost ones back and keeps up the marks for where to go.
// (name unconfirmed)
H3_REPLACE_INT(822E81D0, oddball_update_balls, {
    const uint32_t argument1 = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Not in this kind of game
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return argument1;
    const uint32_t ballCount = Load8(Load32(kOddballRules) + 443);
    if (int8_t(ballCount) <= 0)
        return argument1;
    for (uint32_t index = 0; int32_t(index) < int8_t(ballCount); ++index)
    {
        Call(ctx, base, oddball_update_ball_return, index);
        Call(ctx, base, engine_objective_update, index);
    }
    return ctx.r3.u32;
})

// Mirrors a part of a character's skeleton, for the view through the character's own eyes: the bones from one on are turned over and
// then put together again. This makes a left hand out of a right one.
//   In:  r3 model: the bones: +20 how many, +24 the list, 32 bytes each (+8 the bone that it hangs on)
//        r4 matrices: the place of each bone, 52 bytes each
//        r5 pose: the turns of the bones
//        r6 root: the place that all hang on
//        r7 bone: the bone that is turned over
//        r8 lastBone: a bone further out; it shows which axis the part lies along
// (name unconfirmed)
H3_REPLACE_INT(822FC8D0, nodes_turn_over_part, {
    const uint32_t model = ctx.r3.u32, matrices = ctx.r4.u32, pose = ctx.r5.u32, root = ctx.r6.u32, bone = ctx.r7.u32, lastBone = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    // First put the bones together as they are, up to the furthest one
    const uint32_t furthest = int32_t(bone) <= int32_t(lastBone) ? lastBone : bone;
    Call(ctx, base, nodes_compose, model, 0u, furthest + 1, matrices, pose, root);
    const uint32_t boneMatrix = bone * 52 + matrices, lastMatrix = lastBone * 52 + matrices;
    const uint32_t parent = SignedShort((bone << 5) + Load32(model + 24) + 8);
    const uint32_t parentMatrix = bone != 0 && parent != kNone ? parent * 52 + matrices : root;

    // A matrix has its three directions at +4 (forward), +16 (left) and +28 (up). Turns one of them over. The first number is given: these
    // directions come from a matrix that changes nothing, so it is known
    const double minusOne = Real(kMinusOne), minusZero = Real(kMinusZero);
    const auto turnOver = [&](uint32_t direction, double first)
    {
        const double second = Real(direction + 4), third = Real(direction + 8);
        StoreFloat(direction, first);
        StoreFloat(direction + 4, Single(second * minusOne));
        StoreFloat(direction + 8, Single(third * minusOne));
    };

    // How does the bone lie, seen from the one that it hangs on?
    const uint32_t mirrored = frame.Address(0), work = frame.Address(64), fromLast = frame.Address(128);
    Call(ctx, base, matrix4x3_inverse, parentMatrix, mirrored);
    Call(ctx, base, matrix4x3_multiply, mirrored, boneMatrix, work);
    // The outer bone with left and right exchanged, and from there the bone itself again
    Call(ctx, base, memory_copy, mirrored, kUnmoved, 52u);
    turnOver(mirrored + 16, minusZero);
    Call(ctx, base, matrix4x3_multiply, lastMatrix, mirrored, fromLast);
    Call(ctx, base, matrix4x3_multiply, fromLast, work, mirrored);

    // Along which direction of the bone does the outer one's left lie? The square of how much of it lies along one, so that the sign
    // doesn't matter
    const double leftX = Real(lastMatrix + 16), leftY = Real(lastMatrix + 20), leftZ = Real(lastMatrix + 24);
    const auto getShare = [&](uint32_t direction)
    {
        const double share = Single(leftX * Real(direction)
            + Single(leftY * Real(direction + 4) + Single(leftZ * Real(direction + 8))));
        return Single(share * share);
    };
    const double forwardShare = getShare(mirrored + 4), leftShare = getShare(mirrored + 16), upShare = getShare(mirrored + 28);

    // Turn over that one, so that the part keeps its direction
    Call(ctx, base, memory_copy, work, kUnmoved, 52u);
    if (!(forwardShare < leftShare) && !(forwardShare < upShare))
        turnOver(work + 4, minusOne);
    else if (!(leftShare < forwardShare) && !(leftShare < upShare))
        turnOver(work + 16, minusZero);
    else
        turnOver(work + 28, minusZero);
    // Put the bone back, and let the rest of the bones follow
    Call(ctx, base, matrix4x3_multiply, mirrored, work, boneMatrix);
    return Call(ctx, base, nodes_compose, model, bone + 1, (Load32(model + 20) - bone) - 1, matrices, pose, root);
})

// Empties a record of 92 bytes before it is used: no numbers (NONE), all counters 0, and strength 1.
//   In:  r3 the record
// (name unconfirmed)
H3_REPLACE_INT(822FD4F8, blank_record_84_begin, {
    const uint32_t record = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(record, kNone);
    Store32(record + 4, kNone);
    Store16(record + 8, kNone);
    Store16(record + 10, kNone);
    Store16(record + 12, 0);
    Store8(record + 14, 0);
    // Nine words
    SetToZero(record + 28, 36);
    // Two more that point at nothing, and the fractions
    Store32(record + 64, kNone);
    Store32(record + 68, kNone);
    const double zero = Real(kZero);
    StoreFloat(record + 72, zero);
    Store16(record + 84, 0);
    Store16(record + 86, 0);
    // Then small counters, and four numbers of 2 bytes that say NONE
    const double one = Real(kOne);
    Store16(record + 88, 0);
    Store8(record + 91, 0);
    Store8(record + 90, 0);
    Store16(record + 20, kNone);
    Store16(record + 22, kNone);
    Store16(record + 24, kNone);
    Store16(record + 26, kNone);
    StoreFloat(record + 76, zero);
    StoreFloat(record + 80, one);
    return ctx.r3.u32;
})

// Attaches a thing to another one so that a marked spot of the one lies on a marked spot of the other, for example a weapon in a hand.
//   In:  r3 holder: what it is attached to
//        r4 holderMarker: the name of the spot there
//        r5 object: the thing
//        r6 objectMarker: the name of the spot on the thing; none means its middle
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231AF60, object_attach_marker_to_marker, {
    const uint32_t holder = ctx.r3.u32, holderMarker = ctx.r4.u32, object = ctx.r5.u32, objectMarker = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    constexpr uint32_t kFlags = 4, kIsOnMap = 0x100;
    // A spot: {(2 bytes) the bone, +4 where it lies in the object, +56 where it lies in the world}. The last two are matrices: {size, +4 the
    // directions
    // forward, left and up, +40 the place}
    constexpr uint32_t kInObject = 4, kInWorld = 56, kForward = 4, kUp = 28, kPlace = 40;
    const uint32_t holderSpot = frame.Address(128), ownSpot = frame.Address(240), data = Data(ctx, object);
    // Take it out of the physics and off the map for now
    Call(ctx, base, object_deactivate, object, 1u);
    if ((Load32(data + kFlags) & kIsOnMap) != 0)
        Call(ctx, base, object_disconnect_from_map, object, 1u);
    Call(ctx, base, object_markers_get, holder, holderMarker, holderSpot, 1u, 0u);
    Call(ctx, base, object_markers_get, object, objectMarker, ownSpot, 1u, 0u);
    if (objectMarker != kNone && objectMarker != 0)
        // With a spot of its own it is turned so that the two lie together
        Call(ctx, base, object_place_on_marker, object, ownSpot, holderSpot + kInWorld);
    else
    {
        // Otherwise look at the holder's spot in the way of the thing's middle: that is where the thing has to be, and how it is turned
        const uint32_t back = frame.Address(48), place = frame.Address(104), forward = frame.Address(16), up = frame.Address(32);
        const uint32_t wanted = holderSpot + kInWorld;
        Call(ctx, base, matrix4x3_inverse, ownSpot + kInObject, back);
        Call(ctx, base, matrix4x3_transform_point, back, wanted + kPlace, place);
        // Turns a direction. The three parts are added in different orders, because that changes the last digit
        const auto Part = [&](uint32_t direction, uint32_t from, uint32_t axis) {
            return Real(direction + from * 4) * Real(back + kForward + from * 12 + axis);
        };
        const auto Sum = [](double first, double second, double third) { return Single(first + Single(second + Single(third))); };
        const uint32_t itsForward = wanted + kForward, itsUp = wanted + kUp;
        StoreFloat(forward, Sum(Part(itsForward, 0, 0), Part(itsForward, 1, 0), Part(itsForward, 2, 0)));
        for (const uint32_t axis : {4u, 8u})
            StoreFloat(forward + axis, Sum(Part(itsForward, 2, axis), Part(itsForward, 0, axis), Part(itsForward, 1, axis)));
        for (const uint32_t axis : {0u, 4u, 8u})
            StoreFloat(up + axis, Sum(Part(itsUp, 0, axis), Part(itsUp, 2, axis), Part(itsUp, 1, axis)));
        Call(ctx, base, object_axes_orthonormalize, object, forward, up);
        Store8(frame.Address(7), 0);
        Call(ctx, base, object_set_place, object, place, forward, up, 0u, 1u, 1u, 0u);
    }
    // From now on it moves with that bone
    return Call(ctx, base, object_attach_to_node, holder, object, uint32_t(Load16(holderSpot)));
})

// Moves a thing so that a marked spot of it lies exactly on a given place.
//   In:  r3 object: the thing
//        r4 marker: the spot on it (+56 its matrix)
// (name unconfirmed)
H3_REPLACE_INT(8231B248, object_place_on_marker, {
    const uint32_t object = ctx.r3.u32, marker = ctx.r4.u32, argument3 = ctx.r5.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t data = Data(ctx, object);
    // How the thing lies now
    Call(ctx, base, matrix4x3_from_forward_and_up, frame.Address(48), data + 96, data + 108);
    Store32(frame.Address(88), Load32(data + 84));
    const uint32_t value = Load32(data + 92);
    Store32(frame.Address(92), Load32(data + 88));
    Store32(frame.Address(96), value);
    // How it lies seen from the spot; from there comes the new place of the whole thing
    Call(ctx, base, matrix4x3_inverse, frame.Address(48), frame.Address(112));
    Call(ctx, base, matrix4x3_multiply, frame.Address(112), marker + 56, frame.Address(176));
    Call(ctx, base, matrix4x3_inverse, frame.Address(176), frame.Address(112));
    Call(ctx, base, matrix4x3_multiply, argument3, frame.Address(112), frame.Address(48));
    // Its forward and up directions, made exact again
    Store32(frame.Address(32), Load32(frame.Address(52)));
    Store32(frame.Address(36), Load32(frame.Address(56)));
    Store32(frame.Address(40), Load32(frame.Address(60)));
    Store32(frame.Address(16), Load32(frame.Address(76)));
    Store32(frame.Address(20), Load32(frame.Address(80)));
    Store32(frame.Address(24), Load32(frame.Address(84)));
    Call(ctx, base, object_axes_orthonormalize, object, frame.Address(32), frame.Address(16));
    Store8(frame.Address(7), 0);
    return Call(ctx, base, object_set_place, object, frame.Address(88), frame.Address(32), frame.Address(16), 0u, 1u, 1u, 0u);
})

// After a unit was made: gives it its weapons, starts its usual task, and finds out who drives and who shoots if it is a vehicle.
//   In:  r3 the unit
H3_REPLACE_INT(823216A8, unit_create_children, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, unit_give_starting_weapons, unit);
    Call(ctx, base, unit_begin_plain_task, unit, actions::kPrimaryWeaponSwitch);
    return Call(ctx, base, unit_find_driver_and_gunner, unit);
})

// Tells whether something can take a seat of a vehicle: its model must have animations for that seat. Another vehicle needs none.
//   In:  r3 unit: who wants to get in
//        r4 the vehicle
//        r5 seat: the number of the seat
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(823244B8, unit_may_use_seat_animations, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t definition = TagData(Load32(Data(ctx, vehicle)));
    // Is there such a seat?
    if (int16_t(seat) < 0 || int16_t(seat) >= int32_t(Load32(definition + 672)))
        return 0;
    // Kind 1: a vehicle, which is only hung up there
    if (Load8(Data(ctx, unit) + 154) == 1)
        return 1;
    const uint32_t hasMode = Call(ctx, base, object_animation_graph_has_mode, unit,
        Load32(Signed16(seat) * 228 + Load32(definition + 676) + 4));
    if (True(hasMode))
        return 1;
    return 0;
})

// Makes the weapons that a kind of unit has from the start (for example the gun of a tank), and puts them into its hands.
//   In:  r3 the unit
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82327E80, unit_give_starting_weapons, {
    constexpr uint32_t kWeaponCount = 660, kWeapons = 664, kEntrySize = 16, kWeaponTag = 12;  // in the unit's tag
    constexpr uint32_t kMatch = 2, kIntoHands = 1;
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 464);
    const uint32_t description = frame.Address(0), tag = TagData(Load32(Data(ctx, unit)));
    uint32_t result = unit;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(tag + kWeaponCount)); ++i)
    {
        const uint32_t weaponTag = Load32(Load32(tag + kWeapons) + i * kEntrySize + kWeaponTag);
        if (weaponTag == kNone)
            continue;
        // Make the weapon. (What the two numbers in the description mean isn't known)
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, weaponTag, unit, 0u);
        const uint32_t weapon = result = Call(ctx, base, object_new, description);
        if (weapon == kNone)
            continue;
        // In a match nobody gets two weapons of the same kind
        const bool hasItAlready = Load32(TlsSlot(ctx, kGame) + 16) == kMatch
            && True(Call(ctx, base, unit_has_weapon, unit, Load32(Data(ctx, weapon))));
        if (!hasItAlready)
            result = Call(ctx, base, unit_give_weapon, unit, weapon, kIntoHands);
        // Nobody can hold it: throw it away
        if (hasItAlready || !True(result))
            result = Call(ctx, base, object_delete, weapon);
    }
    return result;
})

// Lets a vehicle close itself (the cover over a seat goes down) after someone got into or out of a seat that needs it.
//   In:  r3 the vehicle
//        r4 seat: the number of the seat
//        r7 isSpecial: whether the caller asks for the seats with one of two special flags
// (name unconfirmed)
H3_REPLACE_INT(8232E0E0, vehicle_close_for_seat, {
    const uint32_t vehicle = ctx.r3.u32, seat = ctx.r4.u32, isSpecial = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    if (vehicle == kNone)
        return vehicle;
    if (seat == kNone)
        return vehicle;
    // Does the vehicle close for this seat (flag 15)?
    const uint32_t seatFlags = Load32((Load32(TagData(Load32(Data(ctx, vehicle))) + 676)) + seat * 228);
    if (((seatFlags >> 15) & 1) == 0)
        return vehicle;
    const uint32_t hasSpecialFlag = ((seatFlags >> 25) & 1) != 0 || ((seatFlags >> 28) & 1) != 0 ? 1u : 0u;
    if (hasSpecialFlag != uint32_t(uint8_t(isSpecial)))
        return vehicle;
    // An empty order, 52 bytes; the game clears it twice
    SetToZero(frame.Address(0), 52);
    SetToZero(frame.Address(0), 52);
    // Order 19: close
    Store8(frame.Address(4), 0);
    Store8(frame.Address(5), 0);
    Store32(frame.Address(0), 19);
    return Call(ctx, base, object_submit_action, vehicle, frame.Address(0));
})

// Gives the health of a unit as a share, for scripts: 1 is full.
//   In:  r3 object: the unit
//   Out: f1 = the health, 0 if it is dead, -1 if there is no such object
H3_REPLACE_DOUBLE(823301B0, unit_get_health_share, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kUnitBits = 276, kIsDead = 4, kHealth = 248;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return Real(kMinusOne);
    // A dead one can have a rest of health
    return (Load32(data + kUnitBits) & kIsDead) != 0 ? Real(kZero) : Real(data + kHealth);
})

// Goes through everything that is attached to an object, and to those things in turn, before the object breaks. A thing whose kind has a
// function for this case can look after itself; then what is attached to it is left alone.
//   In:  r3 the object
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823376A8, object_ask_children_to_break, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kFirstChild = 12, kNext = 8, kKind = 154, kParts = 172, kBeforeBreaking = 132;
    uint32_t child = Load32(Data(ctx, object) + kFirstChild);
    if (child == kNone)
        return object;
    while (child != kNone)
    {
        const uint32_t data = Data(ctx, child), next = Load32(data + kNext), kind = Load32(kObjectTypes + Signed8(Load8(data + kKind)) * 4);
        bool looksAfterItself = false;
        // A kind of object is put together from others (a biped is a unit, and a unit is an object). Ask each of these
        for (uint32_t i = 0; Load32(kind + kParts + i * 4) != 0; ++i)
            if (const uint32_t function = Load32(Load32(kind + kParts + i * 4) + kBeforeBreaking); function != 0
                && True(CallIndirect(ctx, base, function, child)))
                looksAfterItself = true;
        // Nobody took care of it: go on with what is attached to it
        if (!looksAfterItself)
            Call(ctx, base, object_ask_children_to_break, child);
        child = next;
    }
    return ctx.r3.u32;
})

// Does damage around a marked spot of an object, for example when a part of it blows up.
//   In:  r3 damage: which damage (a tag)
//        r4 the object
//        r5 owner: who gets the blame: player, object and team
//        r6 marker: the name of the spot
//        r7 flag: goes into the description
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233A668, object_do_damage_at_marker, {
    const uint32_t damage = ctx.r3.u32, object = ctx.r4.u32, owner = ctx.r5.u32, marker = ctx.r6.u32, flag = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t spot = frame.Address(160), count = Call(ctx, base, object_markers_get, object, marker, spot, 1u, 0u);
    if (marker != kNone && marker != 0 && int16_t(count) == 0)
        return count;
    // The description of the damage: {.., +8 the owner, .., +24 the object, .., +32 in which room, +36 where it comes from, +48 where it hits, +60
    // the
    // direction, .., +84 how strong, .., +128 (2 bytes) which bone, .., +136 (byte) the flag}
    const uint32_t description = frame.Address(0);
    Store16(description + 128, kNone);
    Call(ctx, base, object_placement_data_initialize, description, damage);
    Store8(description + 136, flag);
    Copy(description + 8, owner, 12);
    StoreFloat(description + 84, Real(kOne));
    Call(ctx, base, object_get_root_location, object, description + 32);
    Store32(description + 24, object);
    // The spot in the world: its forward direction, and its place
    const uint32_t inWorld = spot + 56, forward = inWorld + 4, place = inWorld + 40;
    Copy(description + 48, place, 12);
    Copy(description + 36, place, 12);
    Copy(description + 60, forward, 12);
    return Call(ctx, base, damage_area, description, kNone, kNone);
})

// When a vehicle is hit, the people in it are hurt too. How much depends on the seat: the vehicle's data has an entry for each kind of
// seat that says how well it protects.
//   In:  r3 damage: the description of the damage, 148 bytes
//        r4 object: the vehicle that was hit
// (name unconfirmed)
H3_REPLACE_INT(8233C260, damage_pass_to_riders, {
    // Bits of the definition of a damage (+20), and one of the vehicle's data about damage (+0) and of the damage itself (+4)
    constexpr uint32_t kNotToSource = 1, kOnlyToEnemies = 8, kSharesAreFixed = 0x800;
    constexpr uint32_t kFullShareNear = 0x4000, kIsNotPassedOn = 0x4000, kWasPassedOn = 0x200;
    const uint32_t damage = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t definition = TagData(Load32(damage));
    const uint32_t data = Data(ctx, object);
    const uint32_t vehicle = TagData(Load32(data));
    const uint32_t damageInfo = Call(ctx, base, object_get_damage_info, object);
    // A copy of the damage for the riders, marked as passed on
    const uint32_t passed = frame.Address(48), amountAt = passed + 92;
    Call(ctx, base, memory_copy, passed, damage, 148u);
    const uint32_t bitsAt136 = Load8(damage + 136);
    // To go through everyone who sits in it: +0 the vehicle, +4 who it is now, +12 the next one
    const uint32_t riders = frame.Address(0);
    Store32(riders, object);
    Store32(riders + 4, kNone);
    Store16(riders + 8, kNone);
    Store32(riders + 12, Load32(Data(ctx, object) + 12));
    Store32(passed + 4, Load32(passed + 4) | kWasPassedOn);
    Store8(passed + 136, bitsAt136 & 0xFC);
    const double one = Real(kOne);

    // Hurts a rider. The entry says how well their seat protects them: +0 the name of the seat, +8 the reach of a blow
    const auto hurt = [&](uint32_t rider, uint32_t riderData, uint32_t entry, double distanceSquared)
    {
        // How much gets through to this seat: +4 of a blow that is near, +8 of one that is far away
        const uint32_t shares = frame.Address(16);
        Call(ctx, base, object_region_get_point, object, entry, shares);
        const uint32_t weightPlaces = Load32(damage + 140);
        if (weightPlaces != 0)
        {
            // The damage has places with a weight for each: that says how much of it reaches them
            Call(ctx, base, positions_weight_at_point, weightPlaces, riderData + 32, frame.Address(32), amountAt);
        }
        else
        {
            const bool isFullNear = (Load32(damageInfo) & kFullShareNear) != 0;
            const bool isFixed = (Load32(definition + 20) & kSharesAreFixed) != 0 && !isFullNear;
            const double reach = Real(entry + 8);
            double share = 0;
            if (!isFixed && Single(reach * reach) > distanceSquared)
                share = Single(Real(shares + 4) * (isFullNear ? one : Real(definition + 72)));
            else
                share = Single(Real(definition + 76) * Real(shares + 8));
            StoreFloat(amountAt, Single(Real(amountAt) * share));
        }
        Call(ctx, base, object_cause_damage, passed, rider, kNone, kNone, kNone, 0u);
    };

    while (Call(ctx, base, unit_child_iterator_next, riders) != 0)
    {
        // How far are they from the place that was hit? (The square of it)
        const uint32_t rider = Load32(riders + 4);
        const uint32_t riderData = Data(ctx, rider);
        const double x = Single(Real(riderData + 32) - Real(damage + 48));
        const double y = Single(Real(riderData + 36) - Real(damage + 52));
        const double z = Single(Real(riderData + 40) - Real(damage + 56));
        const double distanceSquared = Single(x * x + Single(z * z + Single(y * y)));
        // Only who sits in a seat, and not the one who was hit directly
        if (Load16(riderData + 582) == 0xFFFF || rider == Load32(damage + 24))
            continue;
        const uint32_t flags = Load32(definition + 20);
        if ((flags & kNotToSource) != 0 && rider == Load32(damage + 12))
            continue;
        if ((flags & kOnlyToEnemies) != 0
            && !True(Call(ctx, base, teams_are_enemies, Load32(riderData + 376), Signed8(Load8(damage + 16)))))
            continue;
        // Find the entry for the kind of seat that they sit in. A seat without one protects them from everything
        const uint32_t entryCount = Load32(damageInfo + 232);
        if (int32_t(entryCount) <= 0)
            continue;
        const uint32_t seatName = Load32(SignedShort(riderData + 582) * 228 + Load32(vehicle + 676) + 4);
        const uint32_t entries = Load32(damageInfo + 236);
        for (uint32_t i = 0; i < entryCount; i++)
        {
            if (Load32(entries + i * 32) == seatName)
            {
                hurt(rider, riderData, entries + i * 32, distanceSquared);
                break;
            }
        }
    }

    // Then the vehicles that hang on it, such as a turret: they pass it on in the same way. Not if their definition forbids it (bit 19 of
    // +248), if the damage may not be passed on, or if they have no data about damage with an entry for a seat
    uint32_t answer = 0, childData = 0;
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(childData + 8))
    {
        childData = Data(ctx, child);  // the next one is read from this place too, even if the damage has moved the data
        if ((ShiftBit(Signed8(Load8(childData + 154))) & 2) == 0)
            continue;
        const uint32_t childDefinition = TagData(Load32(childData));
        if (((Load32(childDefinition + 248) >> 19) & 1) != 0 || (Load32(damage + 4) & kIsNotPassedOn) != 0)
            continue;
        const uint32_t modelTag = Load32(childDefinition + 64);
        if (modelTag == kNone)
            continue;
        const uint32_t model = TagData(modelTag);
        if (int32_t(Load32(model + 136)) > 0 && Load32(model + 140) != 0)
            answer = Call(ctx, base, damage_pass_to_riders, passed, child);
    }
    return answer;
})

// Tells how much of some damage gets through to a person who sits in a vehicle.
//   In:  r3 damage: the description of the damage
//        r4 rider: the person
//        r5 the vehicle
//   Out: f1 = the share, 1 if nothing protects them
// (name unconfirmed)
H3_REPLACE_DOUBLE(8233D3F0, damage_get_seat_share, {
    const uint32_t damage = ctx.r3.u32, rider = ctx.r4.u32, vehicle = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kUnitKinds = 0x1003, kKind = 154, kSeat = 582, kGoesThrough = 0x2000, kDamageShare = 68;
    constexpr uint32_t kProtections = 232, kProtectionSize = 32, kSeats = 676, kSeatSize = 228;
    const uint32_t definition = TagData(Load32(damage)), riderData = Data(ctx, rider), vehicleData = Data(ctx, vehicle);
    const double all = Real(kOne);
    const uint32_t damageInfo = Call(ctx, base, object_get_damage_info, vehicle);
    if (damageInfo == 0)
        return all;
    const auto IsUnit = [](uint32_t data) { return (ShiftBit(Signed8(Load8(data + kKind))) & kUnitKinds) != 0; };
    // Both must be characters or vehicles, and some damage goes through everything
    if (!IsUnit(riderData) || !IsUnit(vehicleData) || (Load32(definition + 20) & kGoesThrough) != 0)
        return all;
    const uint32_t seat = SignedShort(riderData + kSeat);
    if (seat == kNone)
        return all;
    // The vehicle's list says which seats are protected, by their names
    const uint32_t seats = Load32(TagData(Load32(vehicleData)) + kSeats), count = Load32(damageInfo + kProtections);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t protection = Load32(damageInfo + kProtections + 4) + i * kProtectionSize;
        if (Load32(protection) != Load32(seats + seat * kSeatSize + 4))
            continue;
        // The damage's own number times what this seat lets through
        const uint32_t share = frame.Address(0);
        Call(ctx, base, object_region_get_point, rider, protection, share);
        return Single(Real(definition + kDamageShare) * Real(share));
    }
    return all;
})

// Puts a character of the level into the state that the level's maker has set for it.
//   In:  r3 biped: the character
//        r4 placement: its entry in the level; +108 is the part for units
H3_REPLACE_INT(823451D0, biped_place, {
    const uint32_t biped = ctx.r3.u32, placement = ctx.r4.u32;
    return Call(ctx, base, unit_apply_placement, biped, placement + 108);
})

// The load of a trigger comes out: a weapon that was loaded up (such as a plasma pistol) is let go. Plays the effect for that, and lets the barrel
// that belongs to the trigger fire: at once, or for the time that the weapon's file says ("spew time"). A sword has no shot: its holder strikes.
//   In:  r3 the weapon
//        r4 trigger: which trigger. Its part of the weapon's file: {.., +6 (2 bytes) its kind, 7 for a sword, .., +10 (2 bytes) the barrel, ..,
//          +44 the time in seconds, .., +112 the effect, .., +128 what it does to things nearby}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8234D090, weapon_trigger_release_charge, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    constexpr uint32_t kTriggers = 1108, kTriggerSize = 144, kKind = 6, kBarrel = 10, kSpewTime = 44, kEffect = 112, kNearbyDamage = 128, kSword = 7;
    // in the weapon, for each trigger: {(byte) its state, +4 (2 bytes) its time}
    constexpr uint32_t kTriggerStates = 540, kStateSize = 12, kSpews = 4;
    constexpr uint32_t kIsHeld = 353, kHolder = 364, kAimedAt = 536, kAimStrength = 544, kUnitKinds = 4099;
    const uint32_t file = Load32(TagData(Load32(Data(ctx, weapon))) + kTriggers) + Signed16(trigger) * kTriggerSize;
    const double zero = Real(kZero);
    uint32_t last = weapon;
    if (const uint32_t effect = Load32(file + kEffect); effect != kNone)
    {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = zero;
        last = Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, effect);
    }
    if (const uint32_t damage = Load32(file + kNearbyDamage); damage != kNone)
        last = Call(ctx, base, object_hit_from_outside, weapon, damage);
    // It takes a while: note for how long, in ticks, rounded. The weapon's update lets it fire during that time
    if (const double seconds = Real(file + kSpewTime); seconds > zero)
    {
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), state = Data(ctx, weapon) + kTriggerStates
            + Signed16(trigger) * kStateSize;
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store8(state, kSpews);
        const uint32_t ticks = ToWhole(Single((ToReal(ticksPerSecond) * seconds) + Real(kHalf)));
        Store32(frame.Address(0), ticks);
        Store16(state + 4, ticks);
        return last;
    }
    // Otherwise it fires at once
    if (const uint32_t barrel = Load16(file + kBarrel); barrel != 0xFFFF)
        Call(ctx, base, weapon_barrel_ask_for_shot, weapon, barrel, 1u);
    const uint32_t data = Data(ctx, weapon), holder = Load16(file + kKind) == kSword && Load8(data + kIsHeld) != 0 ? Load32(data + kHolder) : kNone;
    if (holder == kNone)
        return Call(ctx, base, weapon_trigger_reset, weapon, trigger, 1u);
    // A sword: does the holder aim at a character or a vehicle, and is that far away?
    const uint32_t holderData = Data(ctx, holder);
    uint32_t target = kNone;
    bool isFar = false;
    if (Real(holderData + kAimStrength) > zero)
    {
        if (Call(ctx, base, object_try_and_get_2, Load32(holderData + kAimedAt), kUnitKinds) != 0)
        {
            const uint32_t there = frame.Address(0), here = frame.Address(16);
            target = Load32(holderData + kAimedAt);
            Call(ctx, base, object_get_origin, target, there);
            Call(ctx, base, object_get_origin, holder, here);
            // The square of the distance is enough to compare it
            const auto Way = [&](uint32_t axis) { return Single(Real(here + axis) - Real(there + axis)); };
            const double x = Way(0), y = Way(4), z = Way(8);
            isFar = Single(y * y + Single(z * z + Single(x * x))) > Real(kFarSquared);
        }
    }
    // The order to strike: {which action, +4 (2 bytes) 1 a usual blow or 2 a lunge, +6 (2 bytes) 2 the player is here, .., +12 whom}. (The original
    // empties it twice)
    constexpr uint32_t kOrderSize = 52, kStrike = 60, kIsHere = 2;
    const uint32_t order = frame.Address(32);
    SetToZero(order, kOrderSize);
    SetToZero(order, kOrderSize);
    Store32(order + 12, target);
    Store32(order, kStrike);
    Store16(order + 4, isFar ? 2 : 1);
    Store16(order + 6, isFar && True(Call(ctx, base, object_player_is_here_on_client, holder, 0u)) ? kIsHere : 0);
    Call(ctx, base, object_submit_action, holder, order);
    return Call(ctx, base, weapon_trigger_reset, weapon, trigger, 1u);
})

// Tells whether a trigger of a weapon can work: its barrel isn't busy and the battery has something left.
//   In:  r3 the weapon
//        r4 trigger: the number of the trigger
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8234E3D8, weapon_trigger_may_fire, {
    const uint32_t weapon = ctx.r3.u32, trigger = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t definition = TagData(Load32(data));
    const uint32_t barrel = SignedShort(Signed16(trigger) * 144 + Load32(definition + 1108) + 10);
    const uint32_t mayFire = barrel != kNone && int32_t(barrel) < int32_t(Load32(definition + 1116))
        && Load8(barrel * 52 + data + 437) != 0 ? 0u : 1u;
    const uint32_t isEmpty = Call(ctx, base, weapon_battery_is_empty, weapon);
    // The barrel says that it can't at the moment
    if (True(isEmpty))
        return 0;
    return mayFire;
})

// Sets up the data for the way a vehicle moves. Each of the ten kinds keeps its own things in the same 96 bytes.
//   In:  r3 state: the vehicle's data for its movement; +96 the kind
//        r4 the vehicle
//   Out: r3 = the kind
// (name unconfirmed)
H3_REPLACE_INT(823535B8, vehicle_physics_state_begin, {
    // The kinds with the game's own names. They have the same order as the blocks in the tag of a vehicle (vehicle_physics_types_struct)
    enum VehicleKind : uint32_t
    {
        kHumanTank, kHumanJeep, kHumanPlane, kAlienScout, kAlienFighter, kTurret, kMantis, kVtol, kChopper, kGuardian
    };
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t physicsType = Call(ctx, base, vehicle_get_physics_type, vehicle);
    Store8(state + 96, physicsType);
    // Empty it first
    Call(ctx, base, memory_fill, state, 0u, 96u);
    const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    const double zero = Real(kZero);

    // Write the same value into several fields; "none" is -1
    const auto storeZeros = [&](std::initializer_list<uint32_t> offsets) { for (uint32_t at : offsets) StoreFloat(state + at, zero); };
    const auto storeNone16 = [&](std::initializer_list<uint32_t> offsets) { for (uint32_t at : offsets) Store16(state + at, kNone); };
    const auto storeNone32 = [&](std::initializer_list<uint32_t> offsets) { for (uint32_t at : offsets) Store32(state + at, kNone); };
    const auto storeVector = [&](uint32_t at, uint32_t x, uint32_t y, uint32_t z)
    {
        Store32(state + at, Load32(x));
        Store32(state + at + 4, Load32(y));
        Store32(state + at + 8, Load32(z));
    };
    // For all that drive: no gear is in, no track or wheel touches the ground, and the first two have no place on the ground
    const auto beginWheels = [&]()
    {
        for (uint32_t offset = 0; offset < 20; offset += 4)
            Store32(state + offset, 0);
        Store8(state + 12, kNone);
        Store8(state + 13, uint32_t(-2));
        storeNone16({ 20, 22 });
    };

    switch (kind)
    {
    case kHumanTank:
        beginWheels();
        Store8(state + 36, 254);
        break;
    case kHumanJeep:
        // The next four places on the ground are empty, too; the jeep stands upright
        beginWheels();
        storeNone16({ 24, 26, 28, 30 });
        Store8(state + 56, 254);
        Store8(state + 57, 0);
        storeVector(32, kUpX, kUpY, kUpZ);
        break;
    case kHumanPlane:
        storeZeros({ 12, 16 });
        storeNone16({ 20, 22 });
        break;
    case kAlienScout:
        // The Ghost
        storeNone16({ 28, 30 });
        storeZeros({ 20, 12, 24 });
        break;
    case kAlienFighter:
        // The Banshee: no trick is going on
        storeZeros({ 20 });
        storeNone16({ 0, 2 });
        Store8(state + 25, 255);
        Store8(state + 24, 0);
        break;
    case kTurret:
        // It doesn't shoot and hasn't touched anything; no seat, no target, and no bone to turn
        Store8(state + 28, 0);
        storeVector(16, kNowhereX, kNowhereY, kNowhereZ);
        storeZeros({ 36, 40, 44 });
        storeNone32({ 32, 0, 4, 8, 12 });
        break;
    case kMantis:
        // A walker (there is none in the game): it stands upright
        storeNone32({ 44 });
        Store8(state + 40, 0);
        storeVector(4, kUpX, kUpY, kUpZ);
        break;
    case kVtol:
        // The Hornet, which takes off straight up
        storeNone16({ 84, 86, 88, 90 });
        storeZeros({ 92 });
        break;
    case kChopper:
        // The same as the jeep with fewer wheels
        beginWheels();
        storeNone16({ 24, 26 });
        Store8(state + 56, 254);
        Store8(state + 57, 0);
        break;
    default:
        // The guardian: it doesn't turn, and has no target yet
        storeZeros({ 0, 44, 48, 52 });
        Store8(state + 36, 0);
        storeVector(24, kNowhereX, kNowhereY, kNowhereZ);
        storeNone32({ 40, 8, 12, 16, 20 });
        break;
    }
    return kind;
})

// After an item was attached to somebody it gets the size that fits its holder.
//   In:  r3 holder: who has it now
//        r5 the item
H3_REPLACE_INT(8235C360, item_attach, {
    const uint32_t holder = ctx.r3.u32, item = ctx.r5.u32;
    return Call(ctx, base, item_set_size_for_holder, item, holder);
})

// After an item was taken from somebody it gets a size that fits again.
//   In:  r3 holder: who had it
//        r4 the item
H3_REPLACE_INT(8235C370, item_detach, {
    const uint32_t holder = ctx.r3.u32, item = ctx.r4.u32;
    return Call(ctx, base, item_set_size_for_holder, item, holder);
})

// Gives an item the size that it has when nobody holds it.
//   In:  r3 the item
// (name unconfirmed)
H3_REPLACE_INT(8235C380, item_reset_size, {
    const uint32_t item = ctx.r3.u32;
    return Call(ctx, base, item_set_size_for_holder, item, kNone);
})

// Sets up a crate that stands in the level from the start: what the AI's map of ways does with it.
//   In:  r3 the crate
//        r4 placement: its entry in the level: {.., +108 (2 bytes) the choice of the level's makers}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235D3F0, crate_place, {
    const uint32_t crate = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kFlags = 4, kChoice = 108;
    const uint32_t flags = Data(ctx, crate) + kFlags, old = Load32(flags);
    Store32(flags, old & ~kIsGround);
    Store32(flags, old & ~(kIsGround | kIsHole));
    // The makers' choices have other numbers: 0 as usual, 1 it is avoided, 2 a hole, 3 ground, 4 nothing
    constexpr uint32_t kPolicies[] = {kAvoided, kAvoided, kHole, kGround, kNothing};
    const uint32_t choice = SignedShort(placement + kChoice), policy = choice < std::size(kPolicies) ? kPolicies[choice] : kNone;
    if (policy == kGround)
    {
        // A part of the ground brings ways of its own
        Store32(flags, Load32(flags) | kIsGround);
        Call(ctx, base, reference_frame_attach_object, crate);
        Store32(flags, Load32(flags) | kIsHole);
    }
    SetPolicyFlags(flags, policy);
    return Call(ctx, base, object_refresh_clusters, crate);
})

// Sets up a piece of scenery that stands in the level from the start: what the AI's map of ways does with it.
//   In:  r3 scenery: the piece
//        r4 placement: its entry in the level: {.., +108 (2 bytes) the choice of the level's makers}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82360FB0, scenery_place, {
    const uint32_t scenery = ctx.r3.u32, placement = ctx.r4.u32;
    constexpr uint32_t kFlags = 4, kChoice = 108, kOwnPolicy = 356, kUsualPolicy = 248;
    const uint32_t data = Data(ctx, scenery), flags = data + kFlags, old = Load32(flags), tag = Load32(data);
    // Both flags off at first
    Store32(flags, old & ~kIsGround);
    Store32(flags, old & ~(kIsGround | kIsHole));
    // The makers' choices have other numbers: 1 it is avoided, 2 a hole, 3 ground, others nothing. With 0 its definition decides
    uint32_t policy = kNothing;
    if (tag != kNone)
        switch (SignedShort(placement + kChoice))
        {
        case 0:
            policy = Load16(TagData(tag) + kUsualPolicy);
            break;
        case 1:
            policy = kAvoided;
            break;
        case 2:
            policy = kHole;
            break;
        case 3:
            policy = kGround;
            break;
        default:
            break;
        }
    // Keep it, and set the two flags for it.
    Store16(data + kOwnPolicy, policy);
    if (policy == kGround)
    {
        Store32(flags, Load32(flags) | kIsGround);
        Store32(flags, Load32(flags) | kIsHole);
    }
    SetPolicyFlags(flags, policy);
    return Call(ctx, base, object_refresh_clusters, scenery);
})

// Connects a table of the game to its data. The place for the table's address is in the thread's own list.
//   In:  r3 the table
//   Out: r3 = where its address is
// (name unconfirmed)
H3_REPLACE_INT(82362CF0, thread_list_240_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kRecyclingGroups + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})
