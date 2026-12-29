// Functions for building maps ("Forge"), for tidying up things that lie around, and for what a multiplayer game does when players come,
// go or change their team, and for medals.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/menu_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C0500, weapon_set_ammunition_when_placed);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820EFD18, unit_push_out_of_walls);
H3_GAME_FUNCTION(820F0240, object_touches_soft_ceiling);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8219A0E0, scenario_check_all_definitions);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE478, multiplayer_object_note_in_map);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821D0EC8, map_variant_count_money);
H3_GAME_FUNCTION(821D1AB0, map_variant_remove_object);
H3_GAME_FUNCTION(821D1F20, map_variant_get_placement_position);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D2878, map_variant_placement_to_scenario);
H3_GAME_FUNCTION(821D4480, map_variant_give_object_its_settings);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821DAB48, player_change_spawn_number);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(82208D20, team_add_points);
H3_GAME_FUNCTION(8220A238, rules_find_object);
H3_GAME_FUNCTION(8220A338, rules_object_was_touched);
H3_GAME_FUNCTION(8220C4A0, rules_player_set_state);
H3_GAME_FUNCTION(8221A0C0, globals_get_grenade_type_from_equipment);
H3_GAME_FUNCTION(82244720, match_statistics_match_players);
H3_GAME_FUNCTION(82244D00, statistics_set_number);
H3_GAME_FUNCTION(8224FC40, game_event_send);
H3_GAME_FUNCTION(82250040, multiplayer_mode_object_tag);
H3_GAME_FUNCTION(8225D0D8, physics_find_free_place);
H3_GAME_FUNCTION(82266F10, player_work_out_traits);
H3_GAME_FUNCTION(8226D188, player_has_starting_character);
H3_GAME_FUNCTION(8226D250, object_get_rules_player);
H3_GAME_FUNCTION(8226D358, forge_set_movable);
H3_GAME_FUNCTION(8226D710, object_is_placed_in_forge);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(822721B8, object_definition_get_bounding_radius);
H3_GAME_FUNCTION(82272230, object_is_goal_kind);
H3_GAME_FUNCTION(822723A0, forge_set_object_place);
H3_GAME_FUNCTION(82272768, forge_remove_loose_object);
H3_GAME_FUNCTION(822728D0, forge_object_came_to_rest);
H3_GAME_FUNCTION(822729D0, forge_note_place_on_parent);
H3_GAME_FUNCTION(82272C50, forge_note_object_place);
H3_GAME_FUNCTION(822731D8, player_find_hidden_body);
H3_GAME_FUNCTION(822735E8, object_note_for_clean_up);
H3_GAME_FUNCTION(82273898, abandoned_object_update);
H3_GAME_FUNCTION(82273F40, garbage_step);
H3_GAME_FUNCTION(82274E20, item_is_held);
H3_GAME_FUNCTION(822753A8, player_looks_at_place);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82278530, match_update_teams);
H3_GAME_FUNCTION(8229FEC0, game_event_take);
H3_GAME_FUNCTION(822A64C8, player_unlock_achievement);
H3_GAME_FUNCTION(822E0908, multiplayer_random_weapon_find);
H3_GAME_FUNCTION(822E0990, multiplayer_random_weapon_choose);
H3_GAME_FUNCTION(822E0B68, multiplayer_random_vehicle_find);
H3_GAME_FUNCTION(822E0CA0, multiplayer_universal_get_weapon_set);
H3_GAME_FUNCTION(822E0DA0, multiplayer_universal_get_vehicle_set);
H3_GAME_FUNCTION(822E1C60, match_player_killed);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82331088, object_placement_describe);
H3_GAME_FUNCTION(82332238, placement_get_kind_entry);
H3_GAME_FUNCTION(823322B0, definition_block_element_get);
H3_GAME_FUNCTION(8233D180, object_destroy_at_once);
H3_GAME_FUNCTION(82345970, object_place_near);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235CB10, item_fall_if_replaced);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9A60, game_rules_note_change);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    namespace actions = h3::native::actions;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace statistics = h3::native::game::statistics;  // the numbers that are kept of a match
    namespace objects = h3::native::objects;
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
    constexpr uint32_t kMedals = 0x82744CE0;  // 55 medals: {which, the event, the mark}
    constexpr uint32_t kMedalLimits = 0x82745488;  // the smallest and the largest number

    constexpr uint32_t kEngineKinds = 10;  // kinds of games (Slayer, Oddball ..), each with an object of functions
    constexpr uint32_t kWaitingEvents = 64, kEventIsUsed = 1, kEventWasShown = 2;

    // Describes what a player did, for the texts that everybody sees: {.., +4 what, .., +16 the player, +20 their team ..}
    namespace match_news = h3::native::game::match_news;

    // News about one player that have to do with no kind of match in particular
    void MakePlayerEvent(const PPCContext& ctx, uint32_t event, uint32_t what, uint32_t player)
    {
        const uint32_t team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312);
        match_news::Fill(event, { .kind = match_news::kAnyGame, .which = what, .player = player, .team = team });
    }

    // One of the events that wait to be shown, 48 bytes each: {marks, .., +16, +20 and +28 whom it is about}
    uint32_t WaitingEvent(const PPCContext& ctx, uint32_t i) { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0x14BEC + i * 48; }

}

// Tells the screen of a player who builds a map what is shown there: whether they hold or look at something, how much money the map has and how
// much of it is left.
//   In:  r4 builder: the player who builds
//        r5 out: gets the state
//   Out: r3 = what the last function leaves. out: {.., +424 0 nothing, 1 looks at something that they can take, 2 holds something, 3 looks at
//        something that they can't take, +428 the part of the money that is left, +432 all money, +436 the money that is left}
// (name unconfirmed)
H3_REPLACE_INT(82271C30, forge_get_screen_text_state, {
    const uint32_t builder = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kAlmostNothing = 0x8202490C;  // 0.0001
    constexpr uint32_t kState = 424, kHeldThings = 57752, kSeenThings = 58456, kIsHidden = 4;
    enum : uint32_t { kNothing = 0, kCanTake = 1, kHolds = 2, kCantTake = 3 };
    const uint32_t isBuilding = Call(ctx, base, player_has_starting_character, builder);
    if (!True(isBuilding))
        return isBuilding;
    // How much money there is (+408), how much is left (+412), and which part of it
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (const uint32_t leftAt = out + 436; leftAt != 0)
        StoreFloat(leftAt, Real(engine + 412));
    if (const uint32_t allAt = out + 432; allAt != 0)
        StoreFloat(allAt, Real(engine + 408));
    const double all = Real(engine + 408);
    StoreFloat(out + 428, all > Real(kAlmostNothing) ? Single(Real(engine + 412) / all) : Real(kZero));
    // What each player holds, and what each one looks at
    const uint32_t place = (builder & 0xFFFF) * 4;
    if (Load32(engine + kHeldThings + place) != kNone)
    {
        Store32(out + kState, kHolds);
        return isBuilding;
    }
    const uint32_t seen = builder != kNone ? Load32(engine + kSeenThings + place) : kNone;
    if (seen == kNone)
    {
        Store32(out + kState, kNothing);
        return isBuilding;
    }
    // +24 is the thing's number on the changed map. What has none doesn't belong to the map and can't be taken
    const uint32_t data = Data(ctx, seen);
    bool isLocked = SignedShort(data + 24) == kNone;
    uint32_t last = isBuilding;
    if (!isLocked)
    {
        // The map's entry: {marks, +4 the thing itself, +8 an object that stands for it while the map is built, .., 84 bytes}
        const uint32_t inMap = frame.Address(0);
        Call(ctx, base, map_placement_construct, inMap);
        last = Call(ctx, base, map_variant_get_object, engine + 120, SignedShort(data + 24), inMap);
        if (seen == Load32(inMap + 8))
        {
            // If the thing itself is gone or hangs on something, the other object can't be taken either
            const uint32_t held = Load32(inMap + 4);
            isLocked = held == kNone || Load32(Data(ctx, held) + 16) != kNone;
        }
    }
    isLocked = isLocked || (Load32(data + 276) & kIsHidden) != 0;
    if (!isLocked)
    {
        // Somebody else may hold it at the moment
        last = Call(ctx, base, object_get_rules_player, seen);
        isLocked = last != kNone;
    }
    Store32(out + kState, isLocked ? kCantTake : kCanTake);
    return last;
})

// Sets a movement to 0 if the thing belongs to a player.
//   In:  r4 object: the thing
//        r5 out: the movement
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82271DE8, forge_stop_owned_by_player, {
    const uint32_t object = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t isOwned = Call(ctx, base, multiplayer_object_get_owner_player, object, 0u);
    // What a player holds is moved by the player, not by its own speed
    if (!True(isOwned))
        return isOwned;
    const double zero = Real(kZero);
    StoreFloat(out, zero);
    StoreFloat(out + 4, zero);
    StoreFloat(out + 8, zero);
    return isOwned;
})

// Notes a kill in a kind of game with teams. Who kills an enemy gets a point.
//   In:  r3 engine: the kind of game
//        r4 killer: who did it
//        r5 killerObject: the character that did it
//        r6 victim: who died
//        r7 isBetrayal: 1 if both are in the same team
//        r8 how: one bit for each special thing about the kill
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271E30, engine_player_was_killed, {
    const uint32_t engine = ctx.r3.u32, killer = ctx.r4.u32, victim = ctx.r6.u32, isBetrayal = ctx.r7.u32;
    const uint32_t how = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t done = Call(ctx, base, match_player_killed, engine, killer, 0u, victim, isBetrayal, how);
    // Only the host counts (4 is a client of a multiplayer game)
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return done;
    if (killer == kNone)
        return done;
    if (killer == victim)
        return done;
    // Function 44 of the kind of game (+176) tells the team of a player. A kill inside of the team gives nothing
    const uint32_t teamOfKiller = CallMethod(ctx, base, engine, 176, killer);
    const uint32_t teamOfVictim = CallMethod(ctx, base, engine, 176, victim);
    if (teamOfKiller == teamOfVictim)
        return teamOfVictim;
    return Call(ctx, base, player_add_points, killer, 1u);
})

// Closes the pages that a kind of game may have opened, for one player or for all four users.
//   In:  r4 the player, or kNone for all
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82271ED8, engine_close_windows, {
    const uint32_t player_ = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kPages[] = {menu::kSandboxObjectsMenu, menu::kSandboxObjectsMenuSplitscreen, menu::kSandboxObjectPropertiesPanel,
        menu::kSandboxObjectPropertiesPanelSplitscreen, menu::kSandboxBudgetScreen, menu::kSandboxBudgetScreenSplitscreen};
    constexpr uint32_t kUsers = 4;
    uint32_t last = 0;
    const auto ClosePages = [&](uint32_t user)
    {
        for (const uint32_t page : kPages)
        {
            last = Call(ctx, base, slot_list_find_last, kMenus, user, page);
            if (last != 0)
                last = CallMethod(ctx, base, last, 192, 0u, 1u);  // its function 48 closes a page
        }
    };
    if (player_ == kNone)
    {
        for (uint32_t i = 0; i < kUsers; ++i)
            ClosePages(i);
        return last;
    }
    // The pages belong to a user of this console. 4 means that the player is on another one
    const uint32_t user = Call(ctx, base, controller_get_output_user, Call(ctx, base, signed_in_user_find, player_));
    if (user == kUsers)
        return user;
    ClosePages(user);
    return last;
})

// Tells whether an object has one of the four jobs of things that a game is about and that move (9 to 12), such as a flag, a bomb or a ball.
//   In:  r3 object: the thing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82272230, object_is_goal_kind, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // +340 says where in the object its part for multiplayer games is, or -1. +2 (byte) of that is its job
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    // Things without such a part have no job
    uint32_t multiplayerData = 0;
    if (data != 0)
    {
        const uint32_t offset = SignedShort(data + 340);
        multiplayerData = offset == kNone ? 0 : offset + data;
    }
    if (multiplayerData == 0)
        return 0;
    const uint32_t job = Load8(multiplayerData + 2);
    if (Signed8(job) == 9 || Signed8(job) == 10 || Signed8(job) == 11 ||
        Signed8(job) == 12)
        return 1;
    return 0;
})

// Looks for a place where a new thing has room, and whether the map may have one more of it.
//   In:  r3 tag: the kind of thing
//        r4 position: where; gets the place that was found
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822722B0, forge_find_room_for_object, {
    const uint32_t tag = ctx.r3.u32, position = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, object_definition_get_bounding_radius, tag);
    // A ball around the thing has to fit in: look close to the wanted place first
    const double radius = ctx.f1.f64;
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), frame.Address(16));
    ctx.f1.f64 = radius;
    ctx.f2.f64 = radius;
    const uint32_t isFound = Call(ctx, base, physics_find_free_place, tag, 0u, 1u, 4u, 0u, position, 0u, kNone);
    // Where there is room
    if (True(isFound))
    {
        const uint32_t y = Load32(frame.Address(20));
        const uint32_t z = Load32(frame.Address(24));
        Store32(position, Load32(frame.Address(16)));
        Store32(position + 4, y);
        Store32(position + 8, z);
    }
    // The map's list of kinds, from +0xD3C4 on, 12 bytes for each: {tag, +4 the least number, +5 the largest, +6 how many there are,
    // +7 how many are allowed, .., as bytes}
    const uint32_t entry = Call(ctx, base, map_variant_find_quota, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, tag);
    if (entry == kNone)
        return 0;
    const uint32_t offset = entry * 12;
    const uint32_t quotaEntry = offset + TlsSlot(ctx, tls::kGameEngineGlobals);
    // Is one more of this kind allowed?
    if (Load8(quotaEntry + 54218) < uint32_t(Load8(quotaEntry + 54219)))
        return isFound;
    return 0;
})

// Moves a thing on the map to a place, and notes it in the changed map.
//   In:  r3 isFalling: 1 to let it begin to fall
//        r4 object: the thing
//        r5 position: where, or 0
//        r6 forward: its front, or 0
//        r7 up: its upper side, or 0
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822723A0, forge_set_object_place, {
    const uint32_t isFalling = ctx.r3.u32, object = ctx.r4.u32, position = ctx.r5.u32, forward = ctx.r6.u32, up = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t objectData = Data(ctx, object);
    // The map's entry of the thing: {marks, .., +16 the place, +28 the direction to the front, +40 up}. Only what is given is changed
    Call(ctx, base, map_placement_construct, frame.Address(16));
    const uint32_t index = SignedShort(objectData + 24);
    const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
    Call(ctx, base, map_variant_get_object, map, index, frame.Address(16));
    if (position != 0)
    {
        Store32(frame.Address(32), Load32(position));
        Store32(frame.Address(36), Load32(position + 4));
        Store32(frame.Address(40), Load32(position + 8));
    }
    if (forward != 0)
    {
        Store32(frame.Address(44), Load32(forward));
        Store32(frame.Address(48), Load32(forward + 4));
        Store32(frame.Address(52), Load32(forward + 8));
    }
    if (up != 0)
    {
        Store32(frame.Address(56), Load32(up));
        Store32(frame.Address(60), Load32(up + 4));
        Store32(frame.Address(64), Load32(up + 8));
    }
    Call(ctx, base, map_variant_set_entry, map, index, frame.Address(16), 1u);
    // Begin with the speed that one step of gravity gives; +8 of the time is how many seconds a step takes
    if (True(isFalling))
    {
        const double zero = Real(kZero);
        StoreFloat(frame.Address(0), zero);
        StoreFloat(frame.Address(4), zero);
        StoreFloat(frame.Address(8), Single(Real(TlsSlot(ctx, kGameTime) + 8) * Real(TlsSlot(ctx, tls::kPhysicsConstants))));
        Call(ctx, base, object_set_velocities_and_wake, object, frame.Address(0), kZeroVector);
    }
    // The entry is only the note about it; now move the thing itself, too
    const uint32_t done = Call(ctx, base, object_move_and_tell, object, position, forward, up, 0u, 1u);
    // A client of a multiplayer game has nobody to tell
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return done;
    return Call(ctx, base, object_changed, object, 2u);
})

// Adds a thing to the list of those that move and are watched, at most 64.
//   In:  r3 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82272528, forge_add_loose_object, {
    constexpr uint32_t kFarAway = 0x82058620;  // 65536.0
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t isKnown = Call(ctx, base, object_is_placed_in_forge, object);
    if (True(isKnown))
        return isKnown;
    const uint32_t count = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59560);
    // The list is full
    if (int32_t(count) >= 64)
        return isKnown;
    // No last place is known yet: far outside of every level
    const double never = Real(kFarAway);
    // +59560 how many, +58536 the 64 things, +58792 the place where each was last (12 bytes)
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 59560, count + 1);
    Store32(((count + 0x392A) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), object);
    const uint32_t offset = count * 12;
    const uint32_t entry = offset + TlsSlot(ctx, tls::kGameEngineGlobals);
    StoreFloat(entry + 58792, never);
    StoreFloat(entry + 58796, never);
    StoreFloat(entry + 58800, never);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    // Bit 11 of the marks in its multiplayer part says that it is on the list; tell the other consoles
    const uint32_t multiplayerOffset = SignedShort(data + 340);
    if (multiplayerOffset == kNone)
        return data;
    const uint32_t multiplayerData = multiplayerOffset + data;
    if (multiplayerData == 0)
        return data;
    Store16(multiplayerData, uint32_t(Load16(multiplayerData)) | 2048);
    return Call(ctx, base, object_changed, object, 4096u);
})

// Watches the things that move: when one has come to rest or has left the map, it is taken off the list.
//   In:  r3 given: isn't used; it is given back
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82272608, forge_update_loose_objects, {
    const uint32_t given = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // how many things, the things, and where each was last
    constexpr uint32_t kLoose = 59560, kThings = 58536, kLastPlaces = 58792, kLiesStill = 1 << 9;
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals), place = frame.Address(0);
    uint32_t last = given;
    uint32_t i = 0;
    while (int32_t(i) < int32_t(Load32(engine + kLoose)))
    {
        const uint32_t object = Load32(engine + kThings + i * 4), data = Data(ctx, object);
        Call(ctx, base, object_get_origin, object, place);
        // Has it left the level, does it lie still, or does it hang on something (+16)?
        const bool isInside = True(Call(ctx, base, scenario_check_all_definitions, place));
        if (!isInside || (Load32(Data(ctx, object) + 172) & kLiesStill) != 0 || Load32(data + 16) != kNone)
        {
            // Note where it lies, and take it off the list. The last thing of the list comes into its place, so look at the same place again
            Call(ctx, base, forge_object_came_to_rest, object, i, 0u);
            // +24 is its number on the changed map; tell the other consoles that its entry has changed
            last = SignedShort(data + 24);
            if (last != kNone)
                last = Call(ctx, base, network_note_map_place_change, last, 1u, 0u);
            continue;
        }
        // It still moves. A thing that the rules need, such as a flag, must not get lost behind a wall
        last = Call(ctx, base, object_is_goal_kind, object);
        if (True(last))
            last = Call(ctx, base, unit_push_out_of_walls, object, engine + kLastPlaces + i * 12);
        // Keep the map's entry up to date while it moves
        if (Load16(data + 24) != 0xFFFF)
            last = Call(ctx, base, forge_note_object_place, 0u, object);
        ++i;
    }
    return last;
})

// Takes a thing out of the list of those that move; the last one of the list goes to its place.
//   In:  r3 object: the thing
//        r4 index: its place, or kNone to look for it
//   Out: r3 = 1 if it was there
// (name unconfirmed)
H3_REPLACE_INT(82272768, forge_remove_loose_object, {
    const uint32_t object = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kLoose = 59560, kThings = 58536, kLastPlaces = 58792;  // how many things, the things, and where each was last (12 bytes)
    constexpr uint32_t kIsOnList = 1 << 11, kStateHasChanged = 4096;
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals), count = Load32(engine + kLoose);
    uint32_t place = index;
    if (index == kNone)
    {
        // Its place in the list isn't known: look for it
        for (place = 0; int32_t(place) < int32_t(count); ++place)
            if (Load32(engine + kThings + place * 4) == object)
                break;
        if (int32_t(place) >= int32_t(count))
            return 0;
    }
    // The last one takes the free place, and its last known place moves with it
    const uint32_t last = count - 1;
    Store32(engine + kLoose, last);
    if (place != last)
    {
        Store32(engine + kThings + place * 4, Load32(engine + kThings + last * 4));
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(engine + kLastPlaces + place * 12 + i, Load32(engine + kLastPlaces + last * 12 + i));
    }
    // The thing is an ordinary one again. Tell that to the other consoles
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 1;
    const uint32_t offset = SignedShort(data + 340), multiplayer = data + offset;
    if (offset != kNone && multiplayer != 0)
    {
        Store16(multiplayer, Load16(multiplayer) & ~kIsOnList);
        Call(ctx, base, object_changed, object, kStateHasChanged);
    }
    return 1;
})

// Ends the watching of a thing that moved; deletes it if it has left the map.
//   In:  r3 object: the thing
//        r4 index: its place in the list, or kNone
//        r5 isGone: 1 when it is being deleted
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822728D0, forge_object_came_to_rest, {
    const uint32_t object = ctx.r3.u32, index = ctx.r4.u32, isGone = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t isRemoved = Call(ctx, base, forge_remove_loose_object, object, index);
    if (!True(isRemoved))
        return isRemoved;
    const uint32_t isHeld = Call(ctx, base, item_is_held, object);
    // A thing in somebody's hands isn't lost
    if (True(isHeld))
        return isHeld;
    // No longer lit up as something that moves
    if (!True(isGone))
        Call(ctx, base, forge_set_movable, object, 0u);
    const uint32_t freed = Call(ctx, base, forge_note_place_on_parent, object);
    if (object == kNone)
        return freed;
    if (True(isGone))
        return freed;
    Call(ctx, base, object_get_origin, object, frame.Address(0));
    // It is lost if it has gone through the invisible ceiling, or lies outside of the level: then the map forgets it, too
    const uint32_t touchesCeiling = Call(ctx, base, object_touches_soft_ceiling, object);
    if (!True(touchesCeiling))
    {
        const uint32_t isInsideOfLevel = Call(ctx, base, scenario_check_all_definitions, frame.Address(0));
        if (True(isInsideOfLevel))
            return isInsideOfLevel;
    }
    Call(ctx, base, map_variant_remove_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(Data(ctx, object) + 24), 2u);
    return Call(ctx, base, object_delete, object);
})

// Notes in the changed map where a thing is now.
//   In:  r3 isFalling: 1 to let it begin to fall
//        r4 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82272C50, forge_note_object_place, {
    const uint32_t isFalling = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (object == kNone)
        return isFalling;
    // Where it is now, its front and its upper side
    Call(ctx, base, object_get_orientation, object, frame.Address(16), frame.Address(0));
    Call(ctx, base, object_get_origin, object, frame.Address(32));
    return Call(ctx, base, forge_set_object_place, isFalling, object, frame.Address(32), frame.Address(16), frame.Address(0));
})

// Turns a player into the flying machine that builds maps in Forge ("monitor"). The player's own body stays where it is, hidden, until they
// come back.
//   In:  r3 the player
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82272CC0, forge_player_become_builder, {
    const uint32_t player_ = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player_, 880) + 40);
    if (unit == kNone)
        return 0;
    const uint32_t unitData = Data(ctx, unit);
    // Keep where the player looks: +248 is the angle to the side, +252 up and down
    const double pitch = Real(unitData + 252);
    const double yaw = Real(unitData + 248);
    Store16(frame.Address(388), 0);
    Store8(frame.Address(395), 0);
    // Which machine it is stands in the settings for multiplayer games
    const uint32_t monitorTag = Call(ctx, base, multiplayer_mode_object_tag, 0u);
    Call(ctx, base, object_description_begin, frame.Address(48), monitorTag, kNone, 0u);
    // The machine shall see exactly what the body saw: the same eye and the same direction
    Call(ctx, base, unit_get_eye_place, unit, frame.Address(0));
    const double zero = Real(kZero);
    const uint32_t unitDataToo = Data(ctx, unit);
    const uint32_t lookX = Load32(unitDataToo + 424);
    const uint32_t lookY = Load32(unitDataToo + 428);
    Store32(frame.Address(96), Load32(unitDataToo + 432));
    const double lookZ = Real(frame.Address(96));
    Store32(frame.Address(88), lookX);
    Store32(frame.Address(92), lookY);
    const double lookYReal = Real(frame.Address(92));
    const double lookXReal = Real(frame.Address(88));
    // Which way is up? First the direction to the side: at a right angle to the look and to the vertical (0, 0, 1) ..
    StoreFloat(frame.Address(108), Single(lookXReal * zero - Single(lookYReal * zero)));
    const double zProduct = Single(lookZ * zero);
    StoreFloat(frame.Address(100), Single(lookYReal - zProduct));
    StoreFloat(frame.Address(104), Single(zProduct - lookXReal));
    // Work out its upper side from the front
    Call(ctx, base, vector3d_normalize, frame.Address(100));
    const double sideY = Real(frame.Address(104));
    const double sideX = Real(frame.Address(100));
    const double sideZ = Real(frame.Address(108));
    const double frontY = Real(frame.Address(92));
    const double frontX = Real(frame.Address(88));
    const double frontZ = Real(frame.Address(96));
    // .. and then the one at a right angle to the look and to the side (in this order it points down; the original does the same)
    StoreFloat(frame.Address(108), Single(sideY * frontX - Single(frontY * sideX)));
    StoreFloat(frame.Address(104), Single(frontZ * sideX - Single(sideZ * frontX)));
    StoreFloat(frame.Address(100), Single(sideZ * frontY - Single(sideY * frontZ)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, frame.Address(100));
    Call(ctx, base, object_get_origin, unit, frame.Address(76));
    const uint32_t monitor = Call(ctx, base, object_new, frame.Address(48));
    if (monitor == kNone)
        return 0;
    // The body stops what it does, and leaves its vehicle
    Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExitImmediate);
    if (Load32(unitData + 16) != kNone)
        Call(ctx, base, objects_detach, unit);
    // +872, bit 0 is set for a body that stays behind. It isn't moved any more, and nobody sees it
    Store8(unitData + 872, uint32_t(Load8(unitData + 872)) | 1);
    Call(ctx, base, object_changed, unit, 0x40000000u);
    Call(ctx, base, object_deactivate, unit, 0u);
    Call(ctx, base, object_remove_bodies_from_world, unit);
    Call(ctx, base, object_set_hidden, unit, 1u);
    // From now on the player moves the machine
    Call(ctx, base, player_set_unit, player_, monitor);
    Call(ctx, base, game_mode_objects_attach, monitor);
    Call(ctx, base, unit_get_eye_place, monitor, frame.Address(32));
    const double headY = Real(frame.Address(36));
    const double eyeY = Real(frame.Address(80));
    const double headZ = Real(frame.Address(40));
    const double eyeZ = Real(frame.Address(84));
    // Its eye isn't at its own place: move it by the difference, so that the eye comes to where the body's eye was
    StoreFloat(frame.Address(16), Single(Real(frame.Address(0)) + Single(Real(frame.Address(76)) - Real(frame.Address(32)))));
    StoreFloat(frame.Address(20), Single(Real(frame.Address(4)) + Single(eyeY - headY)));
    StoreFloat(frame.Address(24), Single(Real(frame.Address(8)) + Single(eyeZ - headZ)));
    Call(ctx, base, object_move_and_tell, monitor, frame.Address(16), frame.Address(88), frame.Address(100), 0u, 0u);
    Call(ctx, base, object_changed, monitor, 2u);
    // Not on a client of a multiplayer game: there the host tells it
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    const uint32_t monitorData = Data(ctx, monitor);
    StoreFloat(monitorData + 252, pitch);
    StoreFloat(monitorData + 248, yaw);
    Call(ctx, base, object_changed, unit, 192u);
    return 1;
})

// Gives a building player their own body back, at the place where the machine is.
//   In:  r3 the player
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82272F80, forge_player_become_fighter, {
    const uint32_t player = ctx.r3.u32;
    constexpr uint32_t kIsHidden = 1, kHasBodies = 1 << 7;                  // bits of the character, and of an object
    constexpr uint32_t kPlaceChanged = 6, kLookChanged = 192, kVisibilityChanged = 0x40000000, kUnitChanged = 0x10000;  // what the others are told
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t place = frame.Address(16), eyes = frame.Address(32), forward = frame.Address(48), bodyEyes = frame.Address(64),
        up = frame.Address(80);
    // The body waits hidden: from now on it can be seen, hit and moved again
    const uint32_t body = Call(ctx, base, player_find_hidden_body, player);
    if (body != kNone)
    {
        const uint32_t bodyData = Data(ctx, body);
        Store8(bodyData + 872, Load8(bodyData + 872) & ~kIsHidden);
        Call(ctx, base, object_changed, body, uint32_t(kVisibilityChanged));
        Call(ctx, base, object_set_active, body);
        Call(ctx, base, object_set_hidden, body, 0u);
        Call(ctx, base, object_wake_physics, body);
    }
    // Where is the player as a builder, and where do they look?
    const uint32_t monitor = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    Call(ctx, base, object_get_orientation, monitor, forward, up);
    Call(ctx, base, unit_get_eye_place, monitor, eyes);
    const uint32_t monitorData = Data(ctx, monitor);
    const double yaw = Real(monitorData + 248), pitch = Real(monitorData + 252);
    // The machine isn't needed any more
    if ((Load32(monitorData + 172) & kHasBodies) != 0)
        Call(ctx, base, object_remove_bodies_from_world, monitor);
    Call(ctx, base, object_delete, monitor);
    Call(ctx, base, player_set_unit, player, body);
    if (body == kNone)
        return 1;
    // Put the body there so that its eyes are where the builder's were, but not inside of a wall
    Call(ctx, base, object_get_origin, body, place);
    Call(ctx, base, unit_get_eye_place, body, bodyEyes);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(place + i, Single(Real(eyes + i) + Single(Real(place + i) - Real(bodyEyes + i))));
    Store8(frame.Address(7), 0);  // the last argument: how far (1 here) isn't meant in widths of a character
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, object_place_near, body, body, eyes, place, 0u, 0u, 0u, 1u);
    // It looks the same way
    Call(ctx, base, object_get_origin, body, place);
    Call(ctx, base, object_move_and_tell, body, place, forward, up, 0u, 0u);
    Call(ctx, base, unit_set_aiming_and_looking, body, forward, forward);
    Call(ctx, base, object_changed, body, uint32_t(kPlaceChanged));
    Call(ctx, base, player_change_spawn_number, player);
    Call(ctx, base, player_set_facing, player, forward);
    Call(ctx, base, player_rules_changed, Signed16(player), uint32_t(kUnitChanged));
    // Not on a client of a multiplayer game: take over how far up the player looks
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return 1;
    const uint32_t bodyData = Data(ctx, body);
    StoreFloat(bodyData + 252, pitch);
    StoreFloat(bodyData + 248, yaw);
    Call(ctx, base, object_changed, body, uint32_t(kLookChanged));
    return 1;
})

// Looks for the body that a player has left behind while they build.
//   In:  r3 the player
//   Out: r3 = the body, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822731D8, player_find_hidden_body, {
    const uint32_t player_ = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, 1);  // characters
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t data = Load32(search);
        // Nobody plays it now, this player was the last (+384), and it isn't dead (+908 is since when)
        if (Load32(data + 380) == kNone && Load32(data + 384) == player_ && Load32(data + 908) == kNone)
            return Load32(search + 20);
    }
    return kNone;
})

// Counts that the map has more or fewer of a kind of thing, and keeps the numbers for "at least" and "at most" fitting.
//   In:  r3 entryIndex: the place in the list of kinds
//        r4 change: how many more
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82273298, forge_change_object_count, {
    const uint32_t entryIndex = ctx.r3.u32, change = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kCounts = 54216, kLeast = 0, kLargest = 1, kPlaced = 2, kAllowed = 3;  // 12 bytes for each kind of thing
    constexpr uint32_t kCountsHaveChanged = 256, kMoneyHasChanged = 512;
    if (const uint32_t runs = Call(ctx, base, forge_is_running); !True(runs))
        return runs;
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals), counts = engine + kCounts + entryIndex * 12;
    const uint32_t placed = (Load8(counts + kPlaced) + change) & 0xFF;
    Store8(counts + kLargest, Load8(counts + kLargest) + change);
    Store8(counts + kPlaced, placed);
    // The last one has gone: then the largest number is 0, too. Only the host decides that
    const bool isHost = Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient;
    if (isHost && placed == 0)
        Store8(counts + kLargest, 0);
    // The largest number can't be below what there is, and not above what is allowed. The least one can't be above what there is
    uint32_t largest = Load8(counts + kLargest), least = Load8(counts + kLeast);
    const uint32_t allowed = Load8(counts + kAllowed);
    largest = largest < placed ? placed : largest;
    Store8(counts + kLargest, largest < allowed ? largest : allowed);
    Store8(counts + kLeast, least < placed ? least : placed);
    // What it costs has changed, too. The two events tell the other consoles
    if (!isHost)
        return TlsSlot(ctx, kGame);
    Call(ctx, base, map_variant_count_money, engine + 120);
    Call(ctx, base, engine_state_note_change, kCountsHaveChanged);
    return Call(ctx, base, engine_state_note_change, kMoneyHasChanged);
})

// Tells which weapon stands in the place of another one, as the rules want it (such as "only sniper rifles").
//   In:  r3 tag: the weapon
//   Out: r3 = the weapon, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82273400, map_replace_weapon, {
    const uint32_t tag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return tag;
    const uint32_t rules = RulesOfMatch(ctx);
    const uint32_t setBits = Load16(rules + 336);
    const uint32_t set = SignedShort(rules + 336);
    // +336 of the rules is the set of weapons: -1 as the map has them, -2 any weapon, otherwise a list that replaces one by another
    if (set == kNone)
        return tag;
    if (set == 0xFFFFFFFE)
    {
        // A client gets the weapon from the host, because each console would pick another one
        if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
            return tag;
        // Any weapon
        return Call(ctx, base, multiplayer_random_weapon_choose);
    }
    // {.., +4 how many entries, +8 the entries: {this weapon, becomes that one}, each as a name}
    const uint32_t weaponSet = Call(ctx, base, multiplayer_universal_get_weapon_set, setBits);
    if (weaponSet == 0)
        return tag;
    if (tag == kNone)
        return kNone;
    const uint32_t count = Load32(weaponSet + 4);
    // No list, or no weapon: nothing is put there
    if (int32_t(count) <= 0)
        return kNone;
    uint32_t entryAt = Load32(weaponSet + 8);
    for (uint32_t entry = 0; int32_t(entry) < int32_t(count); ++entry)
    {
        const uint32_t wanted = Call(ctx, base, multiplayer_random_weapon_find, Load32(entryAt));
        if (wanted == tag)
            return Call(ctx, base, multiplayer_random_weapon_find, Load32(entryAt + 4));
        entryAt = entryAt + 8;
    }
    // What the set doesn't name isn't on the map
    return kNone;
})

// Tells which vehicle stands in the place of another one, as the rules want it.
//   In:  r3 tag: the vehicle
//   Out: r3 = the vehicle, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82273510, map_replace_vehicle, {
    const uint32_t tag = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) != 2)
        return tag;
    const uint32_t rules = RulesOfMatch(ctx);
    // +338 of the rules is the set of vehicles, or -1 as the map has them
    const uint32_t set = Load16(rules + 338);
    if (set == 0xFFFF)
        return tag;
    // {.., +4 how many entries, +8 the entries: {this vehicle, becomes that one}, each as a name}
    const uint32_t vehicleSet = Call(ctx, base, multiplayer_universal_get_vehicle_set, set);
    if (vehicleSet == 0 || tag == kNone)
        return tag;
    const uint32_t count = Load32(vehicleSet + 4);
    if (int32_t(count) <= 0)
        return tag;
    uint32_t entryAt = Load32(vehicleSet + 8);
    for (uint32_t entry = 0; int32_t(entry) < int32_t(count); ++entry)
    {
        const uint32_t wanted = Call(ctx, base, multiplayer_random_vehicle_find, Load32(entryAt));
        if (wanted == tag)
            return Call(ctx, base, multiplayer_random_vehicle_find, Load32(entryAt + 4));
        entryAt = entryAt + 8;
    }
    return tag;
})

// Does nothing.
H3_REPLACE_INT(822736C8, do_nothing_822736c8, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82276FE0, do_nothing_82276fe0, {
    return ctx.r3.u32;
})

// Does nothing.
H3_REPLACE_INT(82278084, do_nothing_82278084, {
    return ctx.r3.u32;
})

// Forgets a thing of the map in the list of things that come back.
//   In:  r3 index: its number on the map
// (name unconfirmed)
H3_REPLACE_INT(822736D0, clean_up_forget_map_index, {
    const uint32_t index = ctx.r3.u32;
    if (index == kNone)
        return ctx.r3.u32;
    // 512 entries of 16 bytes: {marks, +4 the number on the map, +8 the object, +12 how long until it is taken away}
    uint32_t entryAt = TlsSlot(ctx, tls::kGameEngineGlobals) + 0x1053C;
    for (uint32_t slot = 0; slot < 512; ++slot)
    {
        if (Signed16(Load32(entryAt)) == Signed16(index))
        {
            const uint32_t offset = slot << 4;
            const uint32_t list = TlsSlot(ctx, tls::kGameEngineGlobals) + 0x10538;
            const uint32_t entry = offset + list;
            if (entry == 0)
                return ctx.r3.u32;
            // Free this entry: no thing, no object
            Store8(entry, 0);
            Store16(entry + 12, 0);
            Store32(entry + 4, kNone);
            Store32(entry + 8, kNone);
            return ctx.r3.u32;
        }
        entryAt = entryAt + 16;
    }
    return ctx.r3.u32;
})

// Notes a thing of the map that has to come back when it is lost.
//   In:  r3 entry: the entry of the list {(byte) bits, .., +4 the thing's number on the map, +8 the object, +12 (2 bytes) its time}
//        r4 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82273748, clean_up_note_object, {
    const uint32_t entry = ctx.r3.u32, object = ctx.r4.u32;
    enum Bits : uint32_t { kIsUsed = 1 << 0, kOwnMark = 1 << 1, kAfterMoving = 1 << 2, kWhileHidden = 1 << 3 };
    constexpr uint32_t kHasNotBegun = 0x7FFF;
    // in the state of the match; and two bits of an entry of the map
    constexpr uint32_t kMapVariant = 120, kIsUsedOnMap = 0x3FF, kIsWatched = 1 << 7;
    GuestFrame frame(ctx, base, 112);
    // What matches need to know about the object (+340: where in it that is) {(2 bytes) marks, .., +15 (byte) when it may be taken away, ..}
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    uint32_t matchData = 0;
    if (data != 0 && SignedShort(data + 340) != kNone)
        matchData = data + SignedShort(data + 340);
    // Its time runs while it is hidden, because somebody carries it, or once it was moved and lies still
    uint32_t bits = kIsUsed;
    if ((Load16(matchData) & 1 << 6) != 0)
        bits |= kOwnMark;
    if (const uint32_t when = Load8(matchData + 15); when <= 1)
        bits |= when == 0 ? kWhileHidden : kAfterMoving;
    Store8(entry, bits);
    Store32(entry + 8, object);
    Store16(entry + 12, kHasNotBegun);
    Store32(entry + 4, SignedShort(Data(ctx, object) + 24));
    // If the map has such a thing, it notes that it is watched
    const uint32_t onMap = frame.Address(0), map = TlsSlot(ctx, tls::kGameEngineGlobals) + kMapVariant, number = Load32(entry + 4);
    Call(ctx, base, map_placement_construct, onMap);
    const uint32_t found = Call(ctx, base, map_variant_get_object, map, number, onMap);
    const uint32_t mapBits = Load16(onMap);
    if ((mapBits & kIsUsedOnMap) == 0)
        return found;
    Store16(onMap, mapBits | kIsWatched);
    return Call(ctx, base, map_variant_set_entry, map, number, onMap, 0u);
})

// Looks whether there is room again where a thing of the map stands at the beginning, and if so, puts a new one there.
//   In:  r3 entry: the entry of the list
//   Out: r3 = 1 if a new one was made, 0 if not
// (name unconfirmed)
H3_REPLACE_INT(82273B60, clean_up_place_is_free, {
    const uint32_t entry = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 688);
    constexpr uint32_t kVehicle = 1, kWeapon = 2, kEquipment = 3;                      // kinds of things, as the level lists them
    constexpr uint32_t kIsWatched = 128, kNotBegun = 0x7FFF, kTurnsToWait = 10, kMostNear = 16;
    // First unknown: where it stands in the level's list, and which kind of thing it is
    const uint32_t levelIndexAt = frame.Address(0), kindAt = frame.Address(4), inMap = frame.Address(32), description = frame.Address(192);
    Store32(kindAt, kNone);
    Store16(frame.Address(532), 0);
    Store8(frame.Address(539), 0);
    Store32(levelIndexAt, kNone);
    // What does the map say about this place?
    Call(ctx, base, map_placement_construct, inMap);
    const uint32_t number = Load32(entry + 4), scenario = Load32(kScenario);
    const auto Map = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 120; };
    const uint32_t map = Map();
    if (!True(Call(ctx, base, map_variant_get_object, map, number, inMap)))
        return 0;
    const uint32_t isFromLevel = Call(ctx, base, map_variant_placement_to_scenario, map, number, kindAt, levelIndexAt);
    const uint32_t kind = Load32(kindAt), levelIndex = Load32(levelIndexAt);
    uint32_t tag = kNone;
    if (!True(isFromLevel))
    {
        // Somebody has added it in Forge, so the map's own list of kinds tells what it is
        tag = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 54212 + Load32(inMap + 12) * 12);
        Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
    }
    else
    {
        // The level itself has put it there, so its tag tells what stands there
        const uint32_t placement = Call(ctx, base, definition_block_element_get, scenario, kind, levelIndex);
        const uint32_t names = scenario + SignedShort(Load32(kObjectTypes + kind * 4) + 12);
        if (True(Call(ctx, base, object_placement_describe, kind, levelIndex, placement, names, 1u, 0u, description)))
            tag = Load32(description);
        // Special grenades only when the rules allow grenades
        if (tag != kNone && kind == kEquipment && Call(ctx, base, globals_get_grenade_type_from_equipment, tag) != kNone)
        {
            const uint32_t rules = RulesOfMatch(ctx);
            if ((Load32(rules + 304) & 1) == 0)
                tag = kNone;
        }
    }
    Call(ctx, base, map_variant_get_placement_position, Map(), Load32(entry + 4), description + 28, description + 40, description + 52);
    if (tag == kNone)
        return 0;
    // Is the place free? Only a vehicle needs so much room that it is tested: nobody who lives may stand in the way
    const auto IsFree = [&]
    {
        // {(16 bits) the kind, .., +4 how large it is, +8 its middle}
        const uint32_t definition = TagData(tag), cluster = frame.Address(0), middle = frame.Address(8), found = frame.Address(128);
        if (Load16(definition) != kVehicle)
            return true;
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(middle + axis, Single(Real(definition + 8 + axis) + Real(description + 28 + axis)));
        Call(ctx, base, cluster_reference_from_point, cluster, middle);
        ctx.f1.f64 = Real(definition + 4);
        const int32_t count = int16_t(Call(ctx, base, objects_find_near, 1u, 1u, cluster, middle, 0u, found, kMostNear));
        for (int32_t i = 0; i < count; ++i)
            if (constexpr uint32_t kDeadSince = 908; Load32(Data(ctx, Load32(found + uint32_t(i) * 4)) + kDeadSince) == kNone)
                return false;
        return true;
    };
    const uint32_t object = IsFree() ? Call(ctx, base, object_new, description) : kNone;
    if (object == kNone)
    {
        Store16(entry + 12, kTurnsToWait);
        return 0;
    }
    // Let the new thing lie still. A weapon may have to fall down first
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1 << kWeapon) != 0)
        Call(ctx, base, item_fall_if_replaced, object);
    const uint32_t multiplayer = data + SignedShort(data + 340);
    // The level says how much ammunition its weapons begin with
    if (kind == kWeapon && levelIndex != kNone)
        Call(ctx, base, weapon_set_ammunition_when_placed, object, Call(ctx, base, definition_block_element_get, scenario, kWeapon, levelIndex));
    // Bit 0: in use. Bit 3 or 2: whether its time runs while it is carried, or once it was moved
    const uint32_t whenTaken = Load8(multiplayer + 15);
    Store8(entry, 1);
    if (whenTaken <= 1)
        Store8(entry, whenTaken == 0 ? 9 : 5);
    // Connect the place and the thing
    const uint32_t numberNow = Load32(entry + 4);
    Store32(entry + 8, object);
    Call(ctx, base, multiplayer_object_note_in_map, object, numberNow, 1u);
    Call(ctx, base, map_variant_give_object_its_settings, Map(), Load32(entry + 4), object);
    // The map notes that this thing is watched
    const uint32_t watched = Load32(entry + 4), mapNow = Map();
    Call(ctx, base, map_variant_get_object, mapNow, watched, inMap);
    Store16(inMap, Load16(inMap) | kIsWatched);
    Call(ctx, base, map_variant_set_entry, mapNow, watched, inMap, 0u);
    Call(ctx, base, object_note_for_clean_up, object);
    Store8(data + 214, Load8(data + 214) | 4);
    Call(ctx, base, game_mode_objects_attach, object);
    Store16(entry + 12, kNotBegun);  // the time until it is taken away
    return 1;
})

// Empties both lists: 512 things of the map that come back, and 512 things that lie around.
//   In:  r3 the lists
// (name unconfirmed)
H3_REPLACE_INT(82274110, clean_up_lists_make_empty, {
    const uint32_t lists = ctx.r3.u32;
    constexpr uint32_t kEntries = 512, kEntryBytes = 16, kLoose = 8192, kLooseBytes = 12, kTurns = 10;
    // The things of the map: {marks, +4 the number on the map, +8 the object, +12 how long until it is taken away}
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = lists + i * kEntryBytes;
        Store8(entry, 0);
        Store32(entry + 4, kNone);
        Store32(entry + 8, kNone);
        Store16(entry + 12, 0);
    }
    // What lies around: {the object, +4 for how long it isn't needed, +6 whether it may go, .., +10 how long at most}
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = lists + kLoose + i * kLooseBytes;
        Store32(entry, kNone);
        Store16(entry + 4, 0);
        SetToZero(entry + 6, 4);
        // Things that nobody needs any more go after 10 turns, unless something else is said
        Store16(entry + 10, kTurns);
    }
    return lists;
})

// Looks after both lists; each step only a part of the entries, so that each entry gets its turn once a second.
//   In:  r3 the lists
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82274278, clean_up_lists_update, {
    const uint32_t lists = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kEntries = 512, kEntryBytes = 16, kLooseBytes = 12;
    // On a client of a multiplayer game the host does it
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return lists;
    // An entry's turn is where its number, divided by the steps of a second, has the same rest as the present step
    const uint32_t rate = SignedShort(TlsSlot(ctx, kGameTime) + 4), turn = Remainder(Load32(TlsSlot(ctx, kGameTime) + 12), rate);
    uint32_t last = lists;
    for (uint32_t i = 0; i < kEntries; ++i)
        if (Remainder(i, rate) == turn)
            last = Call(ctx, base, abandoned_object_update, lists + i * kEntryBytes);
    // The same for the things that lie around
    for (uint32_t i = 0; i < kEntries; ++i)
        if (Remainder(i, rate) == turn)
            last = Call(ctx, base, garbage_step, lists + kEntries * kEntryBytes + i * kLooseBytes);
    return last;
})

// Forgets a thing that is being deleted, in both lists.
//   In:  r3 the lists
//        r4 object: the thing
// (name unconfirmed)
H3_REPLACE_INT(822744E0, clean_up_forget_object, {
    const uint32_t lists = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kEntries = 512, kLoose = 8192, kLooseBytes = 12, kOfMap = 8, kOfMapBytes = 16;
    // On a client of a multiplayer game the host does it
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || object == kNone)
        return ctx.r3.u32;
    // The things that lie around {the object, +4 for how long it isn't needed, +6 whether it may go, .., +10 how long at most}: free the entry
    for (uint32_t i = 0; i < kEntries; ++i)
    {
        const uint32_t entry = lists + kLoose + i * kLooseBytes;
        if (Load32(entry) != object)
            continue;
        Store32(entry, kNone);
        SetToZero(entry + 4, 6);
        Store16(entry + 10, 10);
        break;
    }
    // The things of the map: only forget the object. The entry stays, so that a new one can be put there
    for (uint32_t i = 0; i < kEntries; ++i)
        if (const uint32_t entry = lists + kOfMap + i * kOfMapBytes; Load32(entry) == object)
            Store32(entry, kNone);
    return ctx.r3.u32;
})

// Tells what kind of thing a number on the changed map stands for.
//   In:  r3 index: the number
//   Out: r3 = the tag, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822745B0, map_get_tag_of_index, {
    const uint32_t index = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    Call(ctx, base, map_placement_construct, frame.Address(0));
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Signed16(index), frame.Address(0));
    // +12 of the entry is its place in the map's list of kinds; that list (12 bytes each) begins with the tag
    const uint32_t quota = Load32(frame.Address(12));
    if (quota != kNone)
        return Load32(quota * 12 + TlsSlot(ctx, tls::kGameEngineGlobals) + 54212);
    return kNone;
})

// Counts how many things of the same kind as an entry of the level there are now, with those that will come back.
//   In:  r3 map: the changed map
//        r4 kind: the kind of object
//        r5 index: the entry of the level
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82274A18, map_count_things_of_kind, {
    const uint32_t map = ctx.r3.u32, kind = ctx.r4.u32, index = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kKinds = 14, kMapEntries = 640, kIsMeant = 0x3FF, kIsGone = 8, kIteratorMark = 0x86868686;
    const uint32_t scenario = Load32(kScenario);
    if (scenario == 0)
        return 0;
    // Which thing does the level mean?
    const uint32_t placement = Call(ctx, base, definition_block_element_get, scenario, kind, index);
    const uint32_t tag = Load32(Call(ctx, base, placement_get_kind_entry, scenario, placement) + 12);
    const auto IsSame = [&](uint32_t object)
    {
        if (const uint32_t inLevel = SignedShort(object + 22); inLevel != kNone)
        {
            // It comes from the level: look up what the level says
            uint32_t itsPlacement = 0;
            if (kind < kKinds)
            {
                const uint32_t kindInfo = Load32(kObjectTypes + kind * 4), list = scenario + SignedShort(kindInfo + 10);
                if (int32_t(inLevel) >= 0 && int32_t(inLevel) < int32_t(Load32(list)))
                    itsPlacement = Load32(list + 4) + SignedShort(kindInfo + 14) * inLevel;
            }
            return Load32(Call(ctx, base, placement_get_kind_entry, scenario, itsPlacement) + 12) == tag;
        }
        const uint32_t inMap = SignedShort(object + 24);
        if (inMap == kNone)
            return Load32(object) == tag;
        // It comes from the changed map: an entry {marks, .., +12 its place in the list of kinds, ..}, and a list with the tag of each kind
        const uint32_t entry = map + 304 + inMap * 84;
        if (inMap >= kMapEntries || Load32(entry + 12) == kNone)
            return false;
        const uint32_t marks = Load16(entry);
        return (marks & kIsMeant) != 0 && (marks & kIsGone) == 0 && Load32(map + 54092 + Load32(entry + 12) * 12) == tag;
    };
    // Go through all objects of that kind
    const uint32_t iterator = frame.Address(0), bit = ShiftBit(kind);
    FillWords(iterator, 0, 5);
    Store32(iterator + 4, bit == 0 ? kNone : bit);
    Store32(iterator + 20, kNone);
    Store32(iterator + 24, kIteratorMark);
    uint32_t count = 0;
    while (True(Call(ctx, base, object_iterator_next, iterator)))
        if (IsSame(Load32(iterator)))
            ++count;
    return count;
})

// Tells whether any player is near a place (nearer than 3 units, 9 meters).
//   In:  r3 position: the place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822751C0, players_are_near, {
    const uint32_t position = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kNearSquare = 0x82024440;  // 9.0
    // Goes through the table of players: {the entry, +4 the table, +8 the player, +12 the place in the table}
    const uint32_t search = frame.Address(0);
    BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        // +40 is the player's body, or -1 while they are dead
        const uint32_t unit = Load32(Load32(search) + 40);
        if (unit == kNone)
            continue;
        const uint32_t data = Data(ctx, unit);
        const double dx = Single(Real(position) - Real(data + 32));
        const double dy = Single(Real(position + 4) - Real(data + 36));
        const double dz = Single(Real(position + 8) - Real(data + 40));
        // The square of the distance is enough to compare. The other players don't matter any more
        if (Single(dy * dy + Single(dx * dx + Single(dz * dz))) < Real(kNearSquare))
            return 1;
    }
    return 0;
})

// Tells whether any player who isn't too far away (8 units, 24 meters) may see a place.
//   In:  r3 position: the place
//        f1 angle: how wide a player sees
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82275298, players_near_may_see, {
    const double angle = ctx.f1.f64;
    const uint32_t position = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kFarSquare = 0x82058810;  // 64.0
    // The walk through the table of players {the entry, the table, the number, the place in the table}
    const uint32_t walk = frame.Address(0);
    Store32(walk + 12, kNone);
    Store32(walk + 8, kNone);
    Store32(walk + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, walk)))
    {
        // The player's body, or -1 while they are dead
        const uint32_t unit = Load32(Load32(walk) + 40);
        if (unit == kNone)
            continue;
        // First the distance, because that is quick
        const uint32_t data = Data(ctx, unit);
        const auto Away = [&](uint32_t axis) { return Single(Real(position + axis) - Real(data + 32 + axis)); };
        const double x = Away(0), y = Away(4), z = Away(8);
        if (!(Single(y * y + Single(x * x + Single(z * z))) < Real(kFarSquare)))
            continue;
        // One who sees it is enough
        ctx.f1.f64 = angle;
        if (True(Call(ctx, base, player_looks_at_place, Load32(walk + 8), position)))
            return 1;
    }
    return 0;
})

// Tells everybody that a player has taken a vehicle from another one. If that one had taken it from the player shortly before, there is an
// achievement.
//   In:  r3 unit: the figure
//        r4 the vehicle
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82275610, player_note_steal_vehicle, {
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32;
    constexpr uint32_t kTenSeconds = 0x82022850;  // 10.0
    constexpr uint32_t kMultiplayer = 2, kSeatBytes = 228, kStealsVehicle = 1 << 11, kTakenBackAchievement = 43;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Only in a match, only where it is decided, and only for a character with a player (+380) who sits somewhere (+582)
    const uint32_t unitData = Data(ctx, unit), game = TlsSlot(ctx, kGame);
    if (Load32(game + 16) != kMultiplayer || Load8(game + 20) == simulation::kClient || Load32(unitData + 380) == kNone)
        return unit;
    const uint32_t seat = SignedShort(unitData + 582);
    if (seat == kNone)
        return unit;
    // The vehicle's tag says for each seat whether somebody who gets in there throws the driver out
    const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
    if ((Load32(seats + seat * kSeatBytes) & kStealsVehicle) == 0)
        return unit;
    // Tell everybody
    const uint32_t news = frame.Address(16), thief = Load32(unitData + 380);
    match_news::Send(ctx, base, news,
        { .kind = match_news::kAnyGame, .which = match_news::any::kVehicleBoarded, .player = thief,
            .team = Load32(TlsElement(ctx, kPlayers, thief, 880) + 312) });
    // Was it taken from this player before {.., +800 the vehicle that they were last thrown out of, +804 when}?
    const uint32_t player = Load32(unitData + 380), entry = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player);
    if (entry == 0)
        return 0;
    if (Load32(entry + 800) != vehicle)
        return entry;
    // Not longer than 10 seconds ago
    const uint32_t time = TlsSlot(ctx, kGameTime), ticks = Load32(time + 12) - Load32(entry + 804);
    if (Single(ToReal(ticks) * Real(time + 8)) > Real(kTenSeconds))
        return entry;
    return Call(ctx, base, player_unlock_achievement, player, uint32_t(kTakenBackAchievement));
})

// Tells the kind of game that a player was killed. A killer who has left the game counts as nobody.
//   In:  r3 killer: who did it, or kNone
//        r4 killerObject: the character that did it
//        r5 victim: who died
//        r6 isBetrayal: 1 if both are in the same team
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82275968, engine_unit_was_killed, {
    const uint32_t killer = ctx.r3.u32, killerObject = ctx.r4.u32, victim = ctx.r5.u32, isBetrayal = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kWasKilled = 3, kPlayerWasKilled = 192;  // the last one is a function of the kind of game
    // The lower half of a player's number is the place in the table, the upper half has to be the same as in the entry. If it isn't,
    // somebody else has the place now
    const auto IfThere = [&](uint32_t player) -> uint32_t
    {
        const uint32_t players = TlsSlot(ctx, kPlayers), place = player & 0xFFFF;
        if (player == kNone || int32_t(place) >= int32_t(Load32(players + 56)))
            return kNone;
        const uint32_t mark = Load16(Load32(players + 68) + place * Load32(players + 36));
        return mark != 0 && mark == player >> 16 ? player : kNone;
    };
    const uint32_t killerNow = IfThere(killer), victimNow = IfThere(victim);
    if (victimNow == kNone)
        return killer;
    // The other consoles are told
    const uint32_t last = Call(ctx, base, rules_player_set_state, victim, kWasKilled);
    // Ten kinds of games (Slayer, Oddball ..), each with an object of functions
    if (EngineOfMatch(ctx) == 0)
        return last;
    return CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kPlayerWasKilled, killerNow, killerObject, victimNow, isBetrayal);
})

// A player has joined: gives them a team, clears their points, tells everybody, and gives them their lives and weapons.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82276CC0, engine_player_was_added, {
    const uint32_t player_ = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kPlayerSize = 880, kPointsSize = 52, kLivesHaveChanged = 512, kUsersGlobals = 63904;
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const auto Player = [&] { return TlsElement(ctx, kPlayers, player_, kPlayerSize); };
    if (EngineOfMatch(ctx) == 0)
        return player_;
    // Teams may have to be made even
    if (!IsClient() && True(Call(ctx, base, engine_has_teams)))
    {
        Call(ctx, base, match_update_teams);
        Call(ctx, base, team_add_points, Load32(Player() + 312));
    }
    // What can the player do, by the rules?
    Call(ctx, base, player_work_out_traits, player_);
    CallMethod(ctx, base, EngineOfMatch(ctx), 40, player_);
    const uint32_t number = player_ & 0xFFFF, points = Call(ctx, base, game_engine_get_state);
    const double one = Real(kOne);
    if (!IsClient())
    {
        // The player begins with no points
        Call(ctx, base, memory_fill, points + number * kPointsSize, 0u, kPointsSize);
        Call(ctx, base, game_rules_note_change, ShiftBit(number));
        // Tell everybody, but not at the very start of the match, when all of them come
        const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
        if (Single(ToReal(now) * Real(TlsSlot(ctx, kGameTime) + 8)) > one)
        {
            const uint32_t event = frame.Address(16);
            MakePlayerEvent(ctx, event, match_news::any::kPlayerHasJoined, player_);
            Call(ctx, base, game_event_send, event);
        }
        // How often the player can come back
        const uint32_t rules = RulesOfMatch(ctx);
        Store16(Player() + 710, Load8(rules + 265));
        Call(ctx, base, player_rules_changed, Signed16(number), kLivesHaveChanged);
    }
    // Each controller of this player at this console gets its full loudness
    const auto Next = [&](uint32_t user) { return player_ != kNone ? Call(ctx, base, player_next_user_get, player_, user) : kNone; };
    for (uint32_t user = Next(kNone); user != kNone; user = Next(user))
    {
        const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals);
        StoreFloat(globals + 63888 + user * 4, one);
        Store8(globals + kUsersGlobals, ShiftBit(user) | Load8(globals + kUsersGlobals));
    }
    // The player's statistics begin
    Call(ctx, base, match_statistics_match_players);
    return Call(ctx, base, statistics_set_number, number, kNone, uint32_t(statistics::number::kGamesPlayed), 1u);
})

// A player leaves: tells the kind of game and everybody.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82276FE8, engine_player_leaves, {
    const uint32_t player_ = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kTeam = 312, kPlayerLeaves = 48, kPointsHaveChanged = 8192;
    if (EngineOfMatch(ctx) == 0)
        return player_;
    // Only the host counts how many players each team has
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && True(Call(ctx, base, engine_has_teams)))
    {
        Call(ctx, base, match_update_teams);
        Call(ctx, base, team_add_points, Load32(TlsElement(ctx, kPlayers, player_, 880) + kTeam));
    }
    CallMethod(ctx, base, EngineOfMatch(ctx), kPlayerLeaves, player_);
    // Tell everybody
    const uint32_t event = frame.Address(0);
    MakePlayerEvent(ctx, event, match_news::any::kPlayerHasLeft, player_);
    Call(ctx, base, game_event_take, event, 0u);
    Call(ctx, base, match_statistics_match_players);
    return Call(ctx, base, player_rules_changed, Signed16(player_), uint32_t(kPointsHaveChanged));
})

// A player has joined a game that runs already: gives them a team, tells the kind of game and everybody.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82277148, engine_player_was_added_later, {
    const uint32_t player_ = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kTeam = 312, kPlayerHasCome = 52, kTraitsHaveChanged = 62;
    if (EngineOfMatch(ctx) == 0)
        return player_;
    // Only the host counts how many players each team has
    const auto IsHost = [&] { return Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient; };
    if (IsHost() && True(Call(ctx, base, engine_has_teams)))
    {
        Call(ctx, base, match_update_teams);
        Call(ctx, base, team_add_points, Load32(TlsElement(ctx, kPlayers, player_, 880) + kTeam));
    }
    CallMethod(ctx, base, EngineOfMatch(ctx), kPlayerHasCome, player_);
    // What the rules give this player: speed, shield, weapons ..
    Call(ctx, base, player_work_out_traits, player_);
    if (IsHost())
        Call(ctx, base, player_rules_changed, Signed16(player_), uint32_t(kTraitsHaveChanged));
    if (IsHost())
    {
        // Tell everybody
        const uint32_t event = frame.Address(0);
        MakePlayerEvent(ctx, event, match_news::any::kPlayerIsBack, player_);
        Call(ctx, base, game_event_send, event);
    }
    Call(ctx, base, match_statistics_match_players);
    return Call(ctx, base, statistics_set_number, player_ & 0xFFFF, kNone, uint32_t(statistics::number::kGamesPlayed), 1u);
})

// Forgets a player: the events that wait and are about them are thrown away.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82277308, engine_player_was_removed, {
    const uint32_t player_ = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Only a match with a kind of game has such events
    if (EngineOfMatch(ctx) == 0)
        return player_;
    // Note that everything about this player has changed
    Call(ctx, base, player_rules_changed, Signed16(player_), 0x1FFFFu);
    const uint32_t done = Call(ctx, base, match_statistics_match_players);
    for (uint32_t i = 0; i < kWaitingEvents; ++i)
    {
        // Only those that nobody has seen yet, with the player in one of the three places
        const uint32_t event = WaitingEvent(ctx, i), marks = Load8(event);
        const bool isAboutPlayer = Load32(event + 16) == player_ || Load32(event + 20) == player_ || Load32(event + 28) == player_;
        if ((marks & (kEventIsUsed | kEventWasShown)) == kEventIsUsed && isAboutPlayer)
            Store8(event, marks & ~kEventIsUsed);
    }
    return done;
})

// Two players swap their numbers: swaps their points.
//   In:  r3 first: the one player
//        r4 second: the other
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822773E0, engine_players_swap_points, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kPointsBytes = 52;
    // Ten kinds of games (Slayer, Oddball ..); without one there is nothing to do
    if (EngineOfMatch(ctx) == 0)
        return first;
    // Only the host counts; a client gets the points from there
    const uint32_t state = Call(ctx, base, game_engine_get_state);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return state;
    // Swap the points with a copy in between
    const uint32_t copy = frame.Address(0), points1 = state + first * kPointsBytes, points2 = state + second * kPointsBytes;
    Call(ctx, base, memory_copy, copy, points1, kPointsBytes);
    Call(ctx, base, memory_copy, points1, points2, kPointsBytes);
    Call(ctx, base, memory_copy, points2, copy, kPointsBytes);
    // One bit for each player whose points must be told again
    Call(ctx, base, game_rules_note_change, ShiftBit(first));
    return Call(ctx, base, game_rules_note_change, ShiftBit(second));
})

// Two players swap their numbers: tells the kind of game, and changes the events that wait.
//   In:  r3 first: the one player
//        r4 second: the other
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822774C0, engine_players_swap, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 81228);
    if (int32_t(kind) < 1 || kind > kEngineKinds)
        return first;
    const uint32_t engine = Load32(kGameEngines + kind * 4);
    if (engine == 0)
        return 0;
    constexpr uint32_t kPlayersSwap = 56, kEverythingHasChanged = 0x1FFFF;
    // First the kind of game itself. Then note that everything about both players has changed
    CallMethod(ctx, base, engine, kPlayersSwap, first, second);
    Call(ctx, base, player_rules_changed, Signed16(first), uint32_t(kEverythingHasChanged));
    Call(ctx, base, player_rules_changed, Signed16(second), uint32_t(kEverythingHasChanged));
    const uint32_t done = Call(ctx, base, match_statistics_match_players);
    for (uint32_t i = 0; i < kWaitingEvents; ++i)
    {
        // Only those that nobody has seen yet. Three of its places can name the player
        const uint32_t event = WaitingEvent(ctx, i);
        if ((Load8(event) & (kEventIsUsed | kEventWasShown)) != kEventIsUsed)
            continue;
        for (const uint32_t whom : {event + 16, event + 20, event + 28})
            if (Load32(whom) == first)
                Store32(whom, second);
    }
    return done;
})

// A player changes the team: the body dies, and the player has to wait at least two seconds.
//   In:  r3 the player
//        r4 team: the new team
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822775C8, engine_player_changes_team, {
    const uint32_t player_ = ctx.r3.u32, team = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    if (EngineOfMatch(ctx) == 0)
        return player_;
    // Only the host decides that
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams) || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return hasTeams;
    const uint32_t entry = TlsElement(ctx, kPlayers, player_, 880);
    if (team == Load32(entry + 312))
        return hasTeams;
    // +632 is how long until the player may come back
    const int32_t twoSeconds = Short(TlsSlot(ctx, kGameTime) + 4) * 2, wait = int32_t(Load32(entry + 632));
    // +40 is the player's body. Who is dead already can just come back in the new team
    const uint32_t unit = Load32(entry + 40);
    if (unit == kNone)
        return unit;
    const uint32_t died = Call(ctx, base, object_destroy_at_once, unit, 0u, 1u, 1u, 0u, 0u);
    // The death has set a wait of its own; make it at least two seconds
    if (Load32(entry + 40) != kNone)
        Store32(entry + 632, uint32_t(wait > twoSeconds ? wait : twoSeconds));
    return died;
})

// A player has changed the team: clears their points, brings both teams up to date and tells everybody.
//   In:  r3 the player
//        r4 oldTeam: the team before
//        r5 newTeam: the team now
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822776F0, engine_player_changed_team, {
    const uint32_t player = ctx.r3.u32, oldTeam = ctx.r4.u32, newTeam = ctx.r5.u32;
    constexpr uint32_t kPointsBytes = 52, kPlayerChangedTeam = 60;
    GuestFrame frame(ctx, base, 96);
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    // Without a match, or in one without teams, there is nothing to do
    if (EngineOfMatch(ctx) == 0)
        return player;
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (!True(hasTeams))
        return hasTeams;
    // The player's own points are gone
    const uint32_t points = Call(ctx, base, game_engine_get_state), index = player & 0xFFFF;
    if (!IsClient())
    {
        Store16(points + index * kPointsBytes, 0);
        Call(ctx, base, game_rules_note_change, ShiftBit(index));
    }
    // The rules of this kind of game want to know it, too
    uint32_t last = CallMethod(ctx, base, Call(ctx, base, multiplayer_engine_get), kPlayerChangedTeam, player);
    if (!IsClient())
    {
        // Both teams' points anew
        Call(ctx, base, match_update_teams);
        Call(ctx, base, team_add_points, oldTeam);
        last = Call(ctx, base, team_add_points, newTeam);
    }
    // Right at the beginning everybody gets a team; that is no news
    if (IsClient() || int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) <= 1)
        return last;
    const uint32_t news = frame.Address(0);
    return match_news::Send(ctx, base, news,
        { .kind = match_news::kAnyGame, .which = match_news::any::kHasChangedTeam, .player = player,
            .team = Load32(TlsElement(ctx, kPlayers, player, 880) + 312), .otherTeam = newTeam });
})

// Takes a thing that a game is about, such as a flag, out of the list of such things.
//   In:  r3 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82277A28, engine_forget_goal_object, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kGoalObjectIsGone = 152, kIsGoalObject = 64, kThingCount = 81232, kThings = 81236, kThingBytes = 16;
    if (EngineOfMatch(ctx) == 0)
        return object;
    const uint32_t data = Data(ctx, object);
    const uint32_t entry = Call(ctx, base, rules_find_object, object);
    // Somebody had touched it: they shall not count for the next one
    if (Load32(entry + 8) != kNone)
        Call(ctx, base, rules_object_was_touched, object, Load32(data + 364));
    CallMethod(ctx, base, EngineOfMatch(ctx), kGoalObjectIsGone, object);
    // It is an object like all others now. +390 is its number in the game
    Store16(data + 372, Load16(data + 372) & ~kIsGoalObject);
    Store16(data + 390, kNone);
    const uint32_t done = Call(ctx, base, object_changed, object, 0x80000u);
    // The last one of the list takes the free place
    const uint32_t globals = TlsSlot(ctx, tls::kGameEngineGlobals), things = globals + kThings, last = Load32(globals + kThingCount) - 1;
    const int32_t place = int32_t(entry - things) >> 4;
    if (place < int32_t(last))
        Copy(things + uint32_t(place) * kThingBytes, things + last * kThingBytes, kThingBytes);
    Store32(globals + kThingCount, last);
    return done;
})

// Gives a player a medal, if the kind of game allows it: counts it, marks it for the screen, and tells everybody.
//   In:  r3 medal: which medal
//        r4 statIndex: the player's number in the statistics
//        r5 the player
//        r6 other: another player, or kNone
//        r7 marks: gets the mark for the screen
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82277C80, give_medal, {
    const uint32_t medal = ctx.r3.u32, statIndex = ctx.r4.u32, player_ = ctx.r5.u32, other = ctx.r6.u32, marks = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMayGetMedal = 188, kMedalCount = 55, kMedalBytes = 12, kPlayerBytes = 880, kStatisticsPlayer = 524;
    // Each kind of game may forbid medals
    const uint32_t engine = EngineOfMatch(ctx);
    if (engine != 0)
        if (const uint32_t isAllowed = CallMethod(ctx, base, engine, kMayGetMedal, medal, player_, other); !True(isAllowed))
            return isAllowed;
    // The statistics count it, between the smallest and the largest number of this medal. Bit 0 of the stored number is a mark
    if (Load8(kKeepsStatistics) != 0 && Load8(kStatisticsAreFixed) == 0)
    {
        const uint32_t counter = kStatisticsMedals + (statIndex * kStatisticsPlayer + medal) * 2, limits = kMedalLimits + medal * 16;
        const uint32_t old = Load16(counter), smallest = Load16(limits), largest = Load16(limits + 2);
        uint32_t count = (old >> 1) + 1;
        count = count < smallest ? smallest : count;
        count = count > largest ? largest : count;
        Store16(counter, (old & 1) | count << 1);
    }
    // Look for it in the list of medals {which, +4 the event, +8 the mark}
    uint32_t found = kNone;
    for (uint32_t i = 0; i < kMedalCount; ++i)
        if (Load32(kMedals + i * kMedalBytes) == medal)
            found = i;
    if (found == kNone)
        return kNone;
    const uint32_t entry = kMedals + found * kMedalBytes, event = Load32(entry + 4), mark = Load32(entry + 8);
    // The marks 0 to 24 have a bit each; the caller collects them
    if (mark < 25)
        Store32(marks, ShiftBit(mark) | Load32(marks));
    // Only the console that calculates the game tells everybody
    if (event == kNone || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return kNone;
    const auto TeamOf = [&](uint32_t who) { return who != kNone ? Load32(TlsElement(ctx, kPlayers, who, kPlayerBytes) + 312) : kNone; };
    return match_news::Send(ctx, base, frame.Address(0),
        { .kind = match_news::kMedals, .which = event, .player = player_, .team = TeamOf(player_), .otherPlayer = other,
            .otherTeam = TeamOf(other) });
})

// Tells whether a team is in the game now.
//   In:  r3 the team
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82277F40, team_is_active, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    if (True(hasTeams) && team <= 7)
        return ((uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 12)) & ShiftBit(team)) != 0 ? 1u : 0u);
    return 0;
})

// Tells whether a team was in the game at any time.
//   In:  r3 the team
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82277FB8, team_was_active, {
    const uint32_t team = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t hasTeams = Call(ctx, base, engine_has_teams);
    return !True(hasTeams) || team > 7 || (uint32_t(Load16(TlsSlot(ctx, tls::kGameEngineGlobals) + 14)) & ShiftBit(team)) == 0 ? 0 : 1;
})
