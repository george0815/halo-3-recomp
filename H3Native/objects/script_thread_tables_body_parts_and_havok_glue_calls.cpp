// Functions that connect the tables of the script threads, that look for models of players, that keep the parts of a body, and small
// ones of the Havok physics library.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F6988, physics_shapes_prepare);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82195998, vehicle_is_controlled);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(8224EEC0, script_runtime_take_state);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(82251820, physics_body_is_moved_elsewhere);
H3_GAME_FUNCTION(82259B80, group_touching_counts);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225F618, double_object_destroy);
H3_GAME_FUNCTION(8225F908, havok_level_shape_add_pieces_near_ball);
H3_GAME_FUNCTION(8225FE38, physics_maintenance_delete);  // hkDefaultWorldMaintenanceMgr__vf12_helper
H3_GAME_FUNCTION(82260618, physics_named_lock_delete);
H3_GAME_FUNCTION(82260748, physics_world_border_delete);  // hkBroadPhaseBorder__vf0
H3_GAME_FUNCTION(82262D08, physics_object_delete_82262d08);
H3_GAME_FUNCTION(82262E98, havok_bvtree_shape_create);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(822E0678, physics_memory_part_in_use);
H3_GAME_FUNCTION(824932C8, text_replace_special_characters);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(82610EE0, havok_quaternion_from_axis_and_angle);
PPC_EXTERN_FUNC(sub_8260C370);
PPC_EXTERN_FUNC(sub_826126C0);
PPC_EXTERN_FUNC(sub_826205E0);  // hkMoppBvTreeShape__vf8
H3_GAME_FUNCTION(82620618, havok_shape_dispose);
H3_GAME_FUNCTION(82620A10, havok_mopp_shape_construct);
PPC_EXTERN_FUNC(sub_826206E0);  // hkMoppBvTreeShape__vf9
PPC_EXTERN_FUNC(sub_8264C3A8);  // hkSpatialRigidBodyDeactivator__vf2
PPC_EXTERN_FUNC(sub_8264C448);  // hkSpatialRigidBodyDeactivator__vf3

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    namespace wishes = h3::native::ai::wishes;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kDecideAll = 0x8275DD24;  // not 0 when this console decides everything
}

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224EBA0, script_threads_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kScriptThreads + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of 12 bytes for each thread of a script, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EBC0, script_small_threads_take_state, {
    constexpr uint32_t kTableConnectSlot652 = 0x8224B9E0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kTrackedScriptThreads, kTableConnectSlot652);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224EC60, script_small_threads_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kTrackedScriptThreads + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of four more threads of scripts, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EC80, script_four_threads_take_state, {
    constexpr uint32_t kTableConnectSlot708 = 0x8224B9F8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kOtherScriptThreads, kTableConnectSlot708);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224ED20, script_four_threads_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kOtherScriptThreads + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of numbers that scripts keep, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224ED40, script_globals_take_state, {
    constexpr uint32_t kTableConnectSlot456 = 0x8224BA10;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kHsGlobals, kTableConnectSlot456);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224EDE0, script_globals_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kHsGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of entries in lists of objects, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EE00, script_object_lists_take_state, {
    constexpr uint32_t kTableConnectSlot648 = 0x8224BA28;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kSharedScriptGlobals, kTableConnectSlot648);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224EEA0, script_object_lists_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kSharedScriptGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(taken + 4));
})

// Takes a piece of the game state for the state of the scripts.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EEC0, script_runtime_take_state, {
    constexpr uint32_t kGameStateSetHsRuntimeGlobals = 0x8224BA40;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kScriptRuntime, kGameStateSetHsRuntimeGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8224EF60, script_runtime_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, script_runtime_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8224EF78, script_runtime_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kScriptRuntime + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Compares a text with a piece of another one whose length is known.
//   In:  r3 the text, with a 0 at its end
//        r4 the piece
//        r5 length: how long the piece is
//   Out: r3 = less than 0, 0, or more than 0
H3_REPLACE_INT(8224F120, text_compare_with_length, {
    const uint32_t text = ctx.r3.u32, piece = ctx.r4.u32, length = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t textLength = Call(ctx, base, ustrlen, text);
    // First only as many letters as the piece has
    const uint32_t order = Call(ctx, base, game_wcsncmp, text, piece, length);
    if (order != 0)
        return order;
    if (length == textLength)
        return order;
    // So far they are the same: then the longer one comes later
    const uint32_t longer = length - textLength;
    if (longer == 0)
        return 0;
    if (int32_t(longer) < 0)
        return kNone;
    return 1;
})

// Writes the name of a player for a text on the screen, 255 letters at most.
//   In:  r3 the player, or kNone
//        r4 out: gets the name; empty if there is no such player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224FB40, player_copy_name, {
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32, number = player & 0xFFFF;
    constexpr uint32_t kLetters = 256;
    GuestFrame frame(ctx, base, 2592);
    // The lower half of a handle is the number in the table; the upper half is a mark that tells whether the entry still belongs to this player
    const uint32_t table = TlsSlot(ctx, kPlayers);
    const uint32_t entry = player != kNone && int32_t(number) < int32_t(Load32(table + 56)) ? Load32(table + 68) + number * Load32(table + 36) : 0;
    if (entry == 0 || Load16(entry) == 0 || Load16(entry) != player >> 16)
    {
        Store16(out, 0);
        return player;
    }
    // Take the name {.., +280 the name}, but no more letters than there is room for
    const uint32_t name = frame.Address(0), whole = frame.Address(512);
    Store16(whole, 0);
    Call(ctx, base, wchar_string_copy_1024, whole, entry + 280);
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(whole + i * 2);
        Store16(name + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(name + (kLetters - 1) * 2, 0);
    // Signs that the game would take for something else (such as pictures of buttons) are replaced
    Call(ctx, base, text_replace_special_characters, kNone, name, kLetters);
    Call(ctx, base, wchar_string_copy_1024, whole, name);
    Call(ctx, base, wide_string_copy_256, out, whole);
    return out;
})

// Tells which vehicle belongs to a place of the map: a certain one, the one that the place asks for, or a random one.
//   In:  r3 wish: which one; -1 the one of the place, -3 any
//        r4 place: the place of the map
//   Out: r3 = the tag, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8224FE90, multiplayer_vehicle_for_place, {
    const uint32_t wish = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr int32_t kOfPlace = -1, kAny = -3;
    constexpr uint32_t kVehicleSize = 24, kPlaceSize = 20, kMostTries = 100;
    // The list of vehicles for matches is in a tag of its own
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0 || Load32(globals + 416) == kNone)
        return kNone;
    const uint32_t definition = TagData(Load32(globals + 416));
    if (definition == 0 || int32_t(Load32(definition)) <= 0)
        return kNone;
    // {.., +104 how many vehicles, +108 24 bytes for each {.., +4 how likely, .., +20 the tag}}
    const uint32_t universal = Load32(definition + 4), count = Load32(universal + 104);
    const auto Vehicle = [&](uint32_t which) { return Load32(universal + 108) + which * kVehicleSize; };
    uint32_t which = Signed16(wish);
    if (int16_t(wish) == kAny)
    {
        // By chance, until one comes that may appear. The random numbers come from the game's own row, so that they are the same on all
        // consoles
        for (uint32_t tries = 0; tries < kMostTries; ++tries)
        {
            which = Signed16((NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16) * Signed16(count) >> 16);
            if (Load32(Vehicle(which) + 20) != kNone && Real(Vehicle(which) + 4) > Real(kZero))
                break;
        }
    }
    else if (int16_t(wish) == kOfPlace)
    {
        // Look for the kind that the maker of the level has put at this place
        const uint32_t scenario = Load32(kScenario), places = Load32(scenario + 588);
        if (int32_t(Load32(scenario + 584)) > 0 && places != 0)
            for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
                if (Load32(Vehicle(i) + 20) == Load32(places + place * kPlaceSize + 52))
                {
                    which = Signed16(i);
                    break;
                }
    }
    return int32_t(which) < 0 || int32_t(which) >= int32_t(count) ? kNone : Load32(Vehicle(which) + 20);
})

// Gives the tag of a thing that a kind of game needs.
//   In:  r3 which: 0 the body of a player who builds in Forge, 1 the marker for a thing in Forge, 2 the ball, 3 the flag, 4 the bomb,
//        5 the area around a VIP
//   Out: r3 = the tag, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82250040, multiplayer_mode_object_tag, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t runs = Call(ctx, base, game_engine_is_running);
    if (!True(runs))
        return kNone;
    const uint32_t globals = Load32(kGameGlobalsTag);
    if (globals == 0)
        return kNone;
    // The things of the kinds of games are in the tag for matches
    const uint32_t multiplayerTag = Load32(globals + 416);
    if (multiplayerTag == kNone)
        return kNone;
    const uint32_t definition = TagData(multiplayerTag);
    if (definition == 0)
        return kNone;
    // The list of things that all matches share
    const uint32_t universal = Load32(definition + 16);
    // Six things, 16 bytes each; the tag is the last word of an entry
    if (which == 0)
        return Load32(universal + 12);
    if (which != 1)
    {
        if (which == 2)
            return Load32(universal + 60);
        if (which == 3)
            return Load32(universal + 44);
        if (which == 4)
            return Load32(universal + 76);
        return Load32(universal + 92);
    }
    return Load32(universal + 28);
})

// Gives the rules of the multiplayer game.
//   Out: r3 = where they are, or 0 if this isn't one
H3_REPLACE_INT(82250160, game_get_rules, {
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
        return TlsSlot(ctx, kGame) + 568;
    return 0;
})

// Tells how many points a player has, or their team if there are teams.
//   In:  r3 the player
//   Out: r3 = the points
H3_REPLACE_INT(82250230, engine_get_points_of_player, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Only while a match runs. There are ten kinds of it
    const uint32_t points = EngineOfMatch(ctx) != 0 ? TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8 : 0;
    if (points == 0)
        return 0;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (True(hasTeams))
    {
        // With teams: 24 bytes for each team, behind the players
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
        if (team == kNone)
            return 0;
        return SignedShort(team * 24 + points + 832);
    }
    // Without teams: 52 bytes for each player
    return SignedShort(uint32_t(uint16_t(player)) * 52 + points);
})

// Ends that a figure under a script goes near something.
//   In:  r3 script: the number of the script
H3_REPLACE_INT(820B71F8, cs_approach_stop, {
    const uint32_t script = ctx.r3.u32;
    const uint32_t entry = TlsElement(ctx, tls::kCommandScripts, script, 392);
    // It isn't going near anything
    if (Load8(entry + 372) == 0 && Load32(entry + 376) == kNone)
        return ctx.r3.u32;
    // Forget where to, and stop the walk that belongs to it
    Store8(entry + 372, 0);
    Store32(entry + 376, kNone);
    Store8(entry + 373, 0);
    Store8(entry + 302, 0);
    Store8(entry + 288, 0);
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820BF00C, do_nothing_820bf00c, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820C04FC, do_nothing_820c04fc, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820C05E0, do_nothing_820c05e0, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820C88DC, do_nothing_820c88dc, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(820C8958, do_nothing_820c8958, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(8225BFAC, do_nothing_8225bfac, {
    return ctx.r3.u32;
})

// One step of the behavior "go around the enemy": where to look, and how long the enemy has watched the actor.
//   In:  r3 actorHandle: the actor {.., +1196 its enemy, .., +1828 (2 bytes) how far on its way}
//        r4 state: what the behavior remembers {.., +38 (2 bytes) counts}
//   Out: r3 as it came
H3_REPLACE_INT(820C2848, behavior_flank_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, actorHandle);
    constexpr uint32_t kLongestUnseen = 0x820226CC;  // 0.7
    constexpr uint32_t kIsThere = 2, kPropBytes = 60, kTrackingBytes = 256;
    ppc::FlushModeOff flushModeOff(ctx);
    // Look where it goes, and at the enemy once it is there
    wishes::LookAt(actor, wishes::kAimsAndTurns, Load16(actor + 1828) == kIsThere ? wishes::kEnemy : wishes::kWayAhead);
    // What does it know about how the enemy looks at it {.., +168 (byte) how sure the enemy is, .., +180 how far off the enemy looks}?
    const uint32_t trackingHandle = Load32(TlsElement(ctx, kProps, Load32(actor + 1196), kPropBytes) + 20);
    const uint32_t tracking = TlsElement(ctx, kTrackings, trackingHandle, kTrackingBytes);
    const bool isUnseen = trackingHandle != kNone && tracking != 0 && Real(tracking + 180) > Real(kLongestUnseen)
        && int8_t(Load8(tracking + 168)) < 2;
    // Count up as long as it isn't seen, and down again otherwise
    const uint32_t counted = Load16(state + 38);
    if (isUnseen)
        Store16(state + 38, counted + 1);
    else if (int16_t(counted) > 0)
        Store16(state + 38, counted - 1);
    return actorHandle;
})

// Tells the physics whether two things may touch, after the game has had its say.
//   In:  r3 out: gets 1 byte: 0 no
//        r4 first: the one body
//        r5 second: the other
// (name unconfirmed)
H3_REPLACE_INT(82251568, physics_filter_allows_contact, {
    const uint32_t out = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Bodies that something else moves don't push others
    const uint32_t isForbidden = Call(ctx, base, physics_body_is_moved_elsewhere, first);
    if (True(isForbidden))
    {
        Store8(out, 0);
        return out;
    }
    // Otherwise the library's own rules count
    Call(ctx, base, sub_8264C3A8, frame.Address(1), first, second);
    Store8(out, Load8(frame.Address(1)));
    return out;
})

// The same as the function before with another question to the physics.
//   In:  r3 out: gets 1 byte: 0 no
//        r4 first: the one body
//        r5 second: the other
// (name unconfirmed)
H3_REPLACE_INT(822515D8, physics_filter_allows_ray, {
    const uint32_t out = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Bodies that something else moves aren't found
    const uint32_t isForbidden = Call(ctx, base, physics_body_is_moved_elsewhere, first);
    if (True(isForbidden))
    {
        Store8(out, 0);
        return out;
    }
    // Otherwise the library's own rules count
    Call(ctx, base, sub_8264C448, frame.Address(1), first, second);
    Store8(out, Load8(frame.Address(1)));
    return out;
})

// Tells whether the object of a body is moved by something else than the physics here.
//   In:  r3 the body
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82251820, physics_body_is_moved_elsewhere, {
    const uint32_t body = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t object = Load32(body + 112);
    // Which kind of object is it? 0 is a character, 1 a vehicle
    const uint32_t kind = Load8(ObjectEntry(ctx, object) + 3);
    if (kind >= 1)
    {
        if (kind != 1)
            return Load8(kDecideAll) != 0 ? 1 : 0;
        // Vehicles: does somebody else drive it?
        const uint32_t isControlled = Call(ctx, base, vehicle_is_controlled, Data(ctx, object) + 1112, object);
        return Load8(kDecideAll) != 0 || True(isControlled) ? 1 : 0;
    }
    // Characters: ask what they do now
    const uint32_t owner = Call(ctx, base, unit_state_ask_at_32, object);
    uint32_t isAway = 0;
    if (int16_t(owner) != 1)
    {
        const uint32_t objectToo = Load32(body + 112);
        // (+1218: the character moves in a way of its own, for example on a wall)
        if (Load8(Data(ctx, objectToo) + 1218) == 1)
            isAway = Call(ctx, base, unit_state_ask_at_28, objectToo);
    }
    return Load8(kDecideAll) != 0 || True(isAway) ? 1 : 0;
})

// Notes the places and the speeds of all bodies of an object, each under the number of its part, before the object is changed.
//   In:  r3 component: the bodies of the object {.., +32 the bodies, 72 bytes each {.., +12 the numbers of its parts, +16 how many}, +36 how
//          many bodies}
//        r4 out: filled in here {8 bytes: one bit for each part that is there, +8 places, 52 bytes for each part, +3336 speeds and +4104 how
//          fast it turns, 12 bytes for each}
//   Out: r3 = the bodies
H3_REPLACE_INT(82252220, object_bodies_store_motion, {
    const uint32_t component = ctx.r3.u32, out = ctx.r4.u32;
    constexpr uint32_t kBodyBytes = 72, kPlaces = 8, kPlaceBytes = 52, kSpeeds = 3336, kTurnings = 4104;
    constexpr uint32_t kMostParts = 64;
    GuestFrame frame(ctx, base, 48);
    Store32(out, 0);
    Store32(out + 4, 0);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(component + 36)); ++i)
    {
        const uint32_t body = Load32(component + 32) + i * kBodyBytes;
        if (int32_t(Load32(body + 16)) <= 0)
            continue;
        // Its first part stands for the body
        const uint32_t part = Signed8(Load8(Load32(body + 12))), word = out + (part >> 5) * 4;
        if (part >= kMostParts)  // (or -1: it has none)
            continue;
        Store32(word, Load32(word) | ShiftBit(part & 31));
        Call(ctx, base, body_part_get_place, component, i, out + kPlaces + part * kPlaceBytes);
        Call(ctx, base, physics_body_part_get_velocity, component, i, out + kSpeeds + part * 12);
        Call(ctx, base, physics_body_part_get_angular_velocity, component, i, out + kTurnings + part * 12);
    }
    return component;
})

// Gives the bodies of an object their places and speeds back, as far as the parts are the same.
//   In:  r3 component: the bodies of the object, see object_bodies_store_motion
//        r4 stored: what that function has noted
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822522F0, object_bodies_restore_motion, {
    const uint32_t component = ctx.r3.u32, stored = ctx.r4.u32;
    constexpr uint32_t kBodyBytes = 72, kPlaces = 8, kPlaceBytes = 52, kSpeeds = 3336, kTurnings = 4104;
    constexpr uint32_t kMostParts = 64;
    GuestFrame frame(ctx, base, 128);
    uint32_t last = component;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(component + 36)); ++i)
    {
        const uint32_t body = Load32(component + 32) + i * kBodyBytes;
        if (int32_t(Load32(body + 16)) <= 0)
            continue;
        // Was something noted for its first part?
        const uint32_t part = Signed8(Load8(Load32(body + 12))), place = frame.Address(0);
        if (part >= kMostParts || (Load32(stored + (part >> 5) * 4) & ShiftBit(part & 31)) == 0)
            continue;
        // Put it back to that place, and give it its speed and its turning
        Call(ctx, base, placed_thing_get_transform, place, stored + kPlaces + part * kPlaceBytes);
        Call(ctx, base, group_place_body, component, i, place);
        Call(ctx, base, body_part_set_speed, component, i, stored + kSpeeds + part * 12);
        last = Call(ctx, base, body_part_push, component, i, stored + kTurnings + part * 12);
    }
    return last;
})

// Notes an object that a body touches in a list, if it isn't in it yet.
//   In:  r3 collector: {.., +8 the list, +12 the object that asks, +16 how many fit, +20 where the number of entries is}
//        r4 hit: the thing that was touched
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822529D8, physics_collect_touching_object, {
    const uint32_t collector = ctx.r3.u32, hit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kBodySize = 144, kEntrySize = 16, kAnyPart = 0xFF;
    // Go up to the body itself. It lies so many bytes in front of or behind the uppermost part
    uint32_t root = hit;
    while (Load32(root + 12) != 0)
        root = Load32(root + 12);
    const uint32_t shape = Load32(hit), havokBody = root + Signed8(Load8(root + 16));
    const uint32_t other = Call(ctx, base, havok_body_get_object, havokBody);
    if (other == kNone)
        return other;
    const uint32_t otherBody = Load32(Load32(kPhysicsBodies) + 68) + (other & 0xFFFF) * kBodySize;
    const uint32_t part = Call(ctx, base, havok_body_get_index, havokBody);
    // Is there room in the list, and may the two touch at all?
    const uint32_t count = Load32(Load32(collector + 20)), asker = Load32(collector + 12), key = Load32(shape + 8);
    if (int32_t(count) >= int32_t(Load32(collector + 16)))
        return part;
    const uint32_t mayTouch = Call(ctx, base, group_touching_counts, other, Load32(Data(ctx, asker) + 160), 0u, key);
    if (!True(mayTouch))
        return mayTouch;
    // Is the same pair in the list already? {(bytes) the shape, 255, the part, .., +4 who asks, +8 how many parts touch, +12 the other object}
    const uint32_t list = Load32(collector + 8);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t entry = list + i * kEntrySize;
        if (Signed8(Load8(entry)) == key && Load8(entry + 1) == kAnyPart && Signed8(Load8(entry + 2)) == part && Load32(entry + 4) == asker
            && Load32(entry + 12) == Load32(otherBody + 8))
            return mayTouch;
    }
    // No: add it
    const uint32_t countAt = Load32(collector + 20), entry = list + Load32(countAt) * kEntrySize;
    Store32(countAt, Load32(countAt) + 1);
    Store8(entry, key);
    Store8(entry + 1, kAnyPart);
    Store8(entry + 2, part);
    Store32(entry + 4, asker);
    Store32(entry + 8, 1);
    Store32(entry + 12, Load32(otherBody + 8));
    return mayTouch;
})

// Looks which part of a giant's or vehicle's physics joins two of its bones: only parts of kind 6 have such a list of bones.
//   In:  r3 out: gets which part, and which pair in its list; kNone if there is none
//        r4 component: the bodies of the object {.., +8 the object, .., +116 its parts, 12 bytes each: {.., +1 kind, +2 which list}, +120 how many}
//        r5 first: the one bone
//        r6 second: the next one
// (name unconfirmed)
H3_REPLACE_INT(82253D00, vehicle_find_wheel_of_part, {
    const uint32_t out = ctx.r3.u32, component = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32;
    constexpr uint32_t kHasBoneList = 6;
    Store16(out, kNone);
    Store16(out + 2, kNone);
    // The object's tag, its model, and the model's physics {.., +68 the lists of bones, 24 bytes each: {how many, +4 the bones, 2 bytes each}}
    const uint32_t model = TagData(Load32(TagData(Load32(Data(ctx, Load32(component + 8)))) + 64)), physics = TagData(Load32(model + 60));
    const int32_t count = int32_t(Load32(component + 120));
    for (int32_t part = 0; part < count; ++part)
    {
        const uint32_t entry = Load32(component + 116) + uint32_t(part) * 12;
        if (Load8(entry + 1) != kHasBoneList)
            continue;
        const uint32_t list = Load32(physics + 68) + uint32_t(Byte(entry + 2)) * 24, bones = Load32(list + 4);
        // Two neighbours in the list are a pair
        for (int32_t pair = 0; pair < int32_t(Load32(list) - 1); ++pair)
        {
            if (SignedShort(bones + uint32_t(pair) * 2) == first && SignedShort(bones + uint32_t(pair) * 2 + 2) == second)
            {
                Store16(out, uint32_t(part));
                Store16(out + 2, uint32_t(pair));
                break;
            }
        }
    }
    return ctx.r3.u32;
})

// Works out a square root.
//   In:  f1 value: the number
//   Out: f1 = the root
H3_REPLACE_DOUBLE(82259CA8, havok_square_root, {
    const double value = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    return Single(std::sqrt(value));
})

// Hands on to another function.
//   In:  r3 object: the thing
//        r4 second: the second value
// (name unconfirmed)
H3_REPLACE_INT(82259D38, havok_call_82610ee0, {
    const uint32_t object = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, havok_quaternion_from_axis_and_angle, object, second);
    return object;
})

// Takes the first piece out of a list of free memory.
//   In:  r3 list: {first piece, how many}
//   Out: r3 = the piece, or 0
H3_REPLACE_INT(82259D68, havok_free_list_take, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t piece = Load32(list);
    if (piece == 0)
        return 0;
    Store32(list + 4, Load32(list + 4) - 1);
    Store32(list, Load32(piece));
    return piece;
})

// Destroys an object of the physics library.
//   In:  r3 the object
//        r4 flags: 1 to give its memory back as well
H3_REPLACE_INT(8225BE10, hkRayHitCollector__vf1, {
    constexpr uint32_t kPlace = 0x82015F84;
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The object belongs to the most basic kind of its family now, as C++ does it at the end of an object's life
    Store32(object, kPlace);
    if ((flags & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Counts how much memory the parts of the physics use.
//   In:  r3 out: gets the numbers, 276 bytes: {the memory for bodies: its size, +4 and +12 how many of two kinds fit, +8 and +16 how many
//          there are, +20 which part is used, .., +220 16, then for each of three stacks its size, how much is used, and how many blocks: +224
//          the threads, +240 the part that solves the forces, +256 the usual one}
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8225E978, physics_get_memory_use, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPhysicsStoreStack = 0x82DEEA84;
    constexpr uint32_t kNumbersSize = 276, kStackSize = 2672, kThreadStackSize = 153216, kBodiesSize = 3690000;
    constexpr uint32_t kMostBodies = 450, kMostOthers = 8192;
    Call(ctx, base, memory_fill, out, 0u, kNumbersSize);
    if (Load8(kPhysicsMemory) == 0)
        return ctx.r3.u32;
    // A kind of memory that is given out like a stack {.., +2608 where the notes about its blocks are, +2612 how large they are, +2616 how
    // many}. Each block notes at its end how much of it is used
    const auto Blocks = [](uint32_t stack) { return Load32(stack + 2616); };
    const auto CountUsed = [&](uint32_t stack, uint32_t usedAt) {
        Store32(usedAt, 0);
        for (uint32_t i = 0; int32_t(i) < int32_t(Blocks(stack)); ++i)
            Store32(usedAt, Load32(usedAt) + Load32(Load32(stack + 2608) + Load32(stack + 2612) - i * 8 - 4));
    };
    const uint32_t usual = out + 256, solver = out + 240, threads = out + 224;
    SetToZero(usual, 20);
    if (const uint32_t stack = Load32(kPhysicsStoreStack); stack != 0)
    {
        Store32(usual, kStackSize);
        Store32(usual + 12, Blocks(stack));
        CountUsed(stack, usual + 4);
    }
    SetToZero(solver, 16);
    if (const uint32_t stack = Load32(kPhysicsStoreThird); stack != 0)
    {
        Store32(solver, kStackSize);
        CountUsed(stack, solver + 4);
        Store32(solver + 8, Blocks(stack));
    }
    // The memory for bodies
    const uint32_t bodies = Load32(kPhysicsStoreSecond);
    Store32(out, kBodiesSize);
    Store32(out + 4, kMostBodies);
    Store32(out + 8, Load32(bodies + 3689860) + Load32(bodies + 3689856));
    Store32(out + 12, kMostOthers);
    Store32(out + 16, Load32(bodies + 2612) - Load32(bodies + 2616) + 1);
    Call(ctx, base, physics_memory_part_in_use, bodies);
    StoreFloat(out + 20, ctx.f1.f64);
    Store32(out + 216, 0);
    Store32(out + 220, 16);
    // (The lists between are not filled in)
    Call(ctx, base, memory_fill, out + 24, 0u, 192u);
    const uint32_t threadStack = Load32(kPhysicsStoreFirst);
    Store32(threads, kThreadStackSize);
    Store32(threads + 8, Blocks(threadStack));
    Store32(threads + 12, 0);
    CountUsed(threadStack, threads + 4);
    return ctx.r3.u32;
})

// Destroys an object of the physics library.
//   In:  r3 the object
//        r4 flags: 1 to give its memory back as well
// (name unconfirmed)
H3_REPLACE_INT(8225EBC8, havok_object_destroy_8225ebc8, {
    constexpr uint32_t kBasicObjectFunctions = 0x82001A00, kFreeFunction = 0x827244E4;
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The object belongs to the most basic kind of its family now, as C++ does it at the end of an object's life
    Store32(object, kBasicObjectFunctions);
    Call(ctx, base, sub_8260C370, object);
    if ((flags & 1) == 0)
        return object;
    // Give its memory back to the library
    CallIndirect(ctx, base, Load32(kFreeFunction), object, flags);
    return object;
})

// Asks the physics' own memory for a piece.
//   Out: r3 = the piece
// (name unconfirmed)
H3_REPLACE_INT(8225EE18, havok_solver_memory_allocate, {
    const uint32_t memory = Load32(kPhysicsStoreThird);
    return CallMethod(ctx, base, memory, 12);
})

// Gives a piece of the physics' own memory back.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8225EE40, havok_solver_memory_free, {
    const uint32_t memory = Load32(kPhysicsStoreThird);
    return CallMethod(ctx, base, memory, 16);
})

// Destroys a shape and gives up its hold on the thing that it belongs to; the last one who holds it destroys it.
//   In:  r3 the shape
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8225F860, havok_shape_with_owner_destroy, {
    constexpr uint32_t kPlace = 0x820013C8;
    const uint32_t shape = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t owner = Load32(shape + 28);
    Store32(shape, kPlace);
    // Things without a size (+4) aren't counted
    if (Load16(owner + 4) != 0)
    {
        const uint32_t holders = Load16(owner + 6);
        const uint32_t left = holders - 1;
        Store16(owner + 6, left);
        if (int16_t(left) == 0)
        {
            // Nobody holds it any more. Things that lie in the memory of the level can't be destroyed: they count as held once
            const uint32_t mustStay = Call(ctx, base, memory_region_contains, owner);
            if (True(mustStay))
            {
                Store16(owner + 6, 1);
                Store32(shape + 28, 0);
                return Call(ctx, base, havok_shape_dispose, shape);
            }
            CallMethod(ctx, base, owner, 0, 1u);
        }
    }
    Store32(shape + 28, 0);
    return Call(ctx, base, havok_shape_dispose, shape);
})

// Lists the triangles of the level that are near a ball: first the library's part, then the game's, which puts triangles in place of the pieces
// that are used several times.
//   In:  r3 shape: the shape of the level
//        r4 ball: its middle and, as the fourth number, its radius
//        r5 keys: gets the list {where, how many, ..}; this and the rest are handed on
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8225FAD0, havok_level_shape_get_triangles_near_ball, {
    const uint32_t shape = ctx.r3.u32, ball = ctx.r4.u32, keys = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_826205E0, shape, ball, keys);
    return Call(ctx, base, havok_level_shape_add_pieces_near_ball, shape, ball, keys);
})

// Collects the triangles of the level that lie in a box. For the pieces of the level that are used several times it puts the triangles
// of the piece in place of the piece.
//   In:  r3 shape: the shape of the level
//        r4 the box
//        r5 and r6: only handed on
//        r7 keys: the list: {where, how many}
//        f1 distance: handed on to the shape of the piece
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8225FB08, havok_level_shape_collect_keys, {
    const double distance = ctx.f1.f64;
    const uint32_t shape = ctx.r3.u32, box = ctx.r4.u32, third = ctx.r5.u32, keys = ctx.r7.u32;
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kKind = 0xE0000000, kPiece = 0x40000000, kTriangleOfPiece = 0x60000000;  // the upper three bits say what a number stands for
    constexpr uint32_t kPartSize = 108, kPieceSize = 120, kShapeSize = 184, kCollect = 36;
    constexpr int32_t kMostTriangles = 8192;
    // The library's part: the numbers of all triangles and pieces in the box
    Call(ctx, base, sub_826206E0, shape, box, third, 0u, keys);
    const auto Count = [&] { return Load32(keys + 4); };
    const auto EntryAt = [&](uint32_t i) { return Load32(keys) + i * 4; };
    for (uint32_t i = 0; int32_t(i) < int32_t(Count());)
    {
        // Is it a piece that is used several times?
        const uint32_t key = Load32(EntryAt(i));
        if (key == kNone || (key & kKind) != kPiece)
        {
            ++i;
            continue;
        }
        const uint32_t part = Load32(Load32(shape + 28) + 64);
        const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 12));
        const uint32_t piece = Load32(level + 436) + (key & 0xFFFF) * kPieceSize;
        // Pieces with more than 8192 triangles have to stay as they are
        const uint32_t shapes = Load32(kStructurePieces + TlsSlot(ctx, tls::kThreadIndex) * 256 + part * 12);
        if (int32_t(Load32(shapes + SignedShort(piece + 52) * kShapeSize + 80)) > kMostTriangles)
        {
            ++i;
            continue;
        }
        // Turn the box into the piece's own view of the world
        const uint32_t transform = frame.Address(0), boxOfPiece = frame.Address(64), pieceShape = Load32(piece + 100);
        Call(ctx, base, placed_thing_get_transform, transform, piece);
        Call(ctx, base, sub_826126C0, boxOfPiece, transform, box);
        // Take the piece itself out of the list; the next entry is at its place then
        Store32(keys + 4, Count() - 1);
        for (uint32_t k = i; int32_t(k) < int32_t(Count()); ++k)
            Store32(EntryAt(k), Load32(EntryAt(k + 1)));
        // Now the piece itself puts its triangles into the list. Mark them: the number of the triangle in the upper half, the piece in the
        // lower one
        const uint32_t before = Count();
        ctx.f1.f64 = distance;
        CallMethod(ctx, base, pieceShape + 80, kCollect, boxOfPiece, third, 0u, keys);
        for (uint32_t k = before; int32_t(k) < int32_t(Count()); ++k)
            Store32(EntryAt(k), Load32(EntryAt(k)) << 16 | kTriangleOfPiece | (key & 0xFFFF));
    }
    return ctx.r3.u32;
})

// Counts the parts of a shape by going from each to the next.
//   In:  r3 the shape
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8225FEC8, hkDefaultWorldMaintenanceMgr__vf13, {
    const uint32_t shape = ctx.r3.u32;
    constexpr uint32_t kGetFirst = 8, kGetNext = 12;  // functions of a shape
    GuestFrame frame(ctx, base, 32);
    uint32_t parts = 0;
    for (uint32_t part = CallMethod(ctx, base, shape, kGetFirst); part != kNone; part = CallMethod(ctx, base, shape, kGetNext, part))
        ++parts;
    return parts;
})

// Goes around a corner of the level's shape, edge by edge, and looks for a surface with a certain mark.
//   In:  r3 bsp: the shape {.., +64 the corners, 12 bytes each {.., +2 (2 bytes) one of its edges}, .., +76 the edges, .., +88 the surfaces,
//          16 bytes each {.., +14 (2 bytes) the mark}}
//        r4 the corner
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(8225FF40, collision_vertex_touches_solid, {
    const uint32_t bsp = ctx.r3.u32, corner = ctx.r4.u32, edges = Load32(bsp + 76), surfaces = Load32(bsp + 88);
    constexpr uint32_t kCornerBytes = 12, kEdgeBytes = 12, kSurfaceBytes = 16;
    const uint32_t firstEdge = Load16(Load32(bsp + 64) + corner * kCornerBytes + 2);
    uint32_t edge = firstEdge;
    do
    {
        // An edge {two surfaces, left and right of it, +4 the next edge around each end, +8 its two ends}, all numbers of 2 bytes. The corner
        // is one of the ends: which surface and which next edge belong to that side?
        const uint32_t entry = edges + edge * kEdgeBytes, side = SignedShort(entry + 10) == corner ? 1u : 0u;
        if (Load16(surfaces + Load16(entry + side * 2) * kSurfaceBytes + 14) != 0)
            return 1;
        edge = Load16(entry + 4 + side * 2);
    } while (edge != firstEdge);
    return 0;
})

// Destroys a shape; called with the address of its second part.
//   In:  r3 part: the second part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82260340, hkShapeCollection__vf0_at16, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, double_object_destroy, part - 16, flags);
})

// Calls the function of the whole shape; called with the address of its second part.
//   In:  r3 part: the second part
//        r4 flags: bit 0: give the memory back
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82260348, hkDefaultWorldMaintenanceMgr__vf12, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_maintenance_delete, part - 16, flags);
})

// Destroys an object of the physics library.
//   In:  r3 the object
//        r4 flags: 1 to give its memory back as well
// (name unconfirmed)
H3_REPLACE_INT(822604F0, havok_object_destroy_822604f0, {
    constexpr uint32_t kPlace = 0x82040620;
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The object belongs to the most basic kind of its family now, as C++ does it at the end of an object's life
    Store32(object, kPlace);
    if ((flags & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Hands a body on, or 0 if the thing isn't a body.
//   In:  r3 part: the third part of an object
//        r4 the thing
//        r5 third: this and the rest are handed on
//        r6 fourth
//        r7 fifth
//        r8 sixth
//        r9 seventh
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82260860, havok_border_forward_body, {
    const uint32_t part = ctx.r3.u32, thing = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, fifth = ctx.r7.u32, sixth = ctx.r8.u32;
    const uint32_t seventh = ctx.r9.u32;
    // Which thing does this shape belong to? Kind 1 (+24) is a body; it begins so many bytes before (+16, with a sign)
    const uint32_t owner = Load32(thing + 4);
    if (Load8(owner + 24) == 1)
    {
        const uint32_t function = Load32(Load32(part - 12) + 8);
        return CallIndirect(ctx, base, function, part - 12, Signed8(Load8(owner + 16)) + owner, third, fourth, fifth,
            sixth, seventh, function);
    }
    // Something else: hand on 0
    const uint32_t functionToo = Load32(Load32(part - 12) + 8);
    return CallIndirect(ctx, base, functionToo, part - 12, 0u, third, fourth, fifth, sixth, seventh, functionToo);
})

// Asks an object something and gives the answer as 1 or 0.
//   In:  r3 the object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82260A70, havok_ask_flag, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answerAt = CallIndirect(ctx, base, Load32(Load32(object) + 16), frame.Address(0), object);
    if (Load8(answerAt) == 0)
        return 0;
    return 1;
})

// Calls the function of the whole object; called with the address of its part at +4.
//   In:  r3 the part
//        r4 flags: bit 0: give the memory back
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82260B60, havok_part4_call_82260618, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_named_lock_delete, part - 4, flags);
})

// Destroys an object; called with the address of its part at +8.
//   In:  r3 the part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82260B68, hkBroadPhaseBorder__vf0_at8, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_world_border_delete, part - 8, flags);
})

// Destroys an object of the physics library.
//   In:  r3 the object
//        r4 flags: 1 to give its memory back as well
// (name unconfirmed)
H3_REPLACE_INT(82260B70, havok_object_destroy_82260b70, {
    constexpr uint32_t kPlace = 0x8204067C;
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The object belongs to the most basic kind of its family now, as C++ does it at the end of an object's life
    Store32(object, kPlace);
    if ((flags & 1) != 0)
    {
        const uint32_t heap = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, heap, 0u, object);
    }
    return object;
})

// Destroys an object; called with the address of its part at +16.
//   In:  r3 the part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262D70, havok_part16_destroy_82262d70, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_object_delete_82262d08, part - 16, flags);
})

// Destroys an object; called with the address of its part at +20.
//   In:  r3 the part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262D78, havok_part20_destroy_82262d78, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_object_delete_82262d08, part - 20, flags);
})

// Destroys an object; called with the address of its part at +8.
//   In:  r3 the part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262D80, havok_part8_destroy_82262d80, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_object_delete_82262d08, part - 8, flags);
})

// Destroys an object; called with the address of its part at +12.
//   In:  r3 the part
//        r4 flags: 1 to give its memory back as well
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262D88, havok_part12_destroy_82262d88, {
    const uint32_t part = ctx.r3.u32, flags = ctx.r4.u32;
    return Call(ctx, base, physics_object_delete_82262d08, part - 12, flags);
})

// Makes a shape in given memory that searches a tree of boxes.
//   In:  r3 shape: the memory
//        r4 owner: what it belongs to
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262E98, havok_bvtree_shape_create, {
    constexpr uint32_t kChildFunctions = 0x820011B8, kBoxFunctions = 0x82001408, kBasicFunctions = 0x820150C8, kTreeShapeFunctions = 0x820406A8;
    const uint32_t shape = ctx.r3.u32, owner = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Which functions belong to it (the C++ way: a table for the object, and one for each part of it)
    Store32(shape, kTreeShapeFunctions);
    Store32(shape + 16, kChildFunctions);
    const uint32_t code = shape + 72;
    Call(ctx, base, physics_shapes_prepare, code);
    // No shapes in it: that's all
    if (int32_t(Load32(shape + 72)) <= 0)
        return code;
    Store32(shape + 16, kBasicFunctions);
    Store32(shape + 8, 0);
    Store32(shape, kTreeShapeFunctions);
    Store32(shape + 16, kChildFunctions);
    Store32(shape + 12, 2);
    // How big it is (the library counts holders only for things with a size), and nobody holds it yet
    Store16(shape + 6, 128);
    Store16(shape + 4, 0);
    uint32_t out = code;
    const uint32_t child = shape + 44;
    if (child != 0)
    {
        Call(ctx, base, havok_mopp_shape_construct, child, shape, Load32(shape + 76));
        Store16(shape + 50, 128);
        Store32(shape + 52, 0);
        Store16(shape + 48, 0);
        Store32(shape + 44, kBoxFunctions);
        out = child;
    }
    Store32(shape + 36, owner);
    return out;
})

// Makes such a shape; called with the address of its second part.
//   In:  r3 part: the second part
//        r4 owner: handed on
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82262F58, hkDefaultWorldMaintenanceMgr__vf33, {
    const uint32_t part = ctx.r3.u32, owner = ctx.r4.u32;
    return Call(ctx, base, havok_bvtree_shape_create, part - 16, owner);
})
