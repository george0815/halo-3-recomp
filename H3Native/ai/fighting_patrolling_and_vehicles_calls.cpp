// Functions for the AI: how its characters fight, flee, patrol and look for an enemy that they have lost, and how they get into vehicles,
// out of them and turn them over.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE198, actor_unit_can_turn);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B5580, actor_can_board_vehicle);
H3_GAME_FUNCTION(820B5870, actor_object_reachable);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BBF40, prop_reference_record_initialize);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C1188, target_find_way_place);
H3_GAME_FUNCTION(820C2288, actor_test_danger);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C80F0, actor_prop_set_next_look);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820D1A18, actor_update_knowledge);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820D28B0, actor_squad_task_allows_search);
H3_GAME_FUNCTION(820D2F90, prop_reference_seen_flag_40);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211D200, actor_get_combat_ranges);
H3_GAME_FUNCTION(8211D450, path_measure);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(8211EA28, firing_position_record_initialize);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(823548E8, vehicle_find_driver_seat);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(8251A480, actor_get_seat_to_enter);
H3_GAME_FUNCTION(8251A9D8, actor_consider_vehicle_seat);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8251B1D8, vehicle_gun_reaches_target);
H3_GAME_FUNCTION(8251B3B8, vehicle_get_next_driver);
H3_GAME_FUNCTION(8251E098, actor_is_too_busy);
H3_GAME_FUNCTION(8251E6D0, actor_cry);
H3_GAME_FUNCTION(8252A740, behavior_scarab_search_decide);
H3_GAME_FUNCTION(825334D8, actor_choose_attack_place);
H3_GAME_FUNCTION(82533828, actor_test_line_from_place);
H3_GAME_FUNCTION(82537AC0, patrol_choose_next);
H3_GAME_FUNCTION(82537FB0, patrol_step_is_over);
H3_GAME_FUNCTION(8253B018, squad_order_note_enemy_met);
H3_GAME_FUNCTION(8253ECE8, vehicle_find_way_place);
H3_GAME_FUNCTION(8253FC58, actor_find_passenger);
H3_GAME_FUNCTION(825411B0, flip_vehicle_set_ready);
H3_GAME_FUNCTION(82541420, flip_vehicle_choose_side);
H3_GAME_FUNCTION(82543DB8, actor_choose_seat_to_board);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82558DB0, joint_invite_actor);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(825627D0, point_get_cluster_ahead);
H3_GAME_FUNCTION(82563808, actor_prop_set_noticed);
H3_GAME_FUNCTION(82564F90, actor_say_about_known);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::EmptyGoal;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    constexpr uint32_t kJointSize = 204;  // slot: things that several characters do together, see actor_join_joint
    constexpr uint32_t kUserSize = 44;     // slot: the players at this console {id, ..}
    constexpr uint32_t kNoFiringPosition = 0x8272D274;   // the number that means "no firing position"
    // {(2 bytes) which kind, +2 (2 bytes) bits, .., +24 what it's near, .., +36 and +40 how near}

    // What a character knows about where somebody is, who is known by the entry "known", or 0 {(2 bytes) bits, .., +24 where, .., +76 (2
    // bytes) what there is to look at: 0 the way they went, 1 a place, .., +80 where in the map of ways that is, +84 the place, .., +108 a
    // direction}
    uint32_t Facts(const PPCContext& ctx, uint32_t known)
    {
        const uint32_t tracking = Load32(known + 20);
        const uint32_t entry = tracking != kNone ? TlsElement(ctx, kTrackings, tracking, 256) : 0;
        return entry != 0 ? entry + 116 : 0;
    }

    // Three numbers squared and added, in the order in which the original does it
    double Squares(double first, double second, double third)
    {
        return Single(third * third + Single(second * second + Single(first * first)));
    }

    // The game's own ticks for a second, as a fraction
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }

    // Is a character on its way along a path?
    bool IsMoving(uint32_t data) { return Load8(data + 1836) != 0 && Load16(data + 1828) == 1; }

    // Are the players and this team enemies, in a campaign game?
    bool FightsPlayers(PPCContext& ctx, uint8_t* base, uint32_t data)
    {
        constexpr uint32_t kCampaign = 1, kPlayersTeam = 1;
        return Load32(TlsSlot(ctx, kGame) + 16) == kCampaign &&
               True(Call(ctx, base, teams_are_enemies, uint32_t(Short(data + 32)), kPlayersTeam));
    }

    // What an object sits in or hangs on, all the way up; NONE for NONE
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kIsAttached = 1u << 26;
        while (object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            if ((Load32(data + 4) & kIsAttached) == 0)
                break;
            object = Load32(data + 16);
        }
        return object;
    }

    // The character has nowhere to go any more
    void ClearGoal(PPCContext& ctx, uint8_t* base, uint32_t actor)
    {
        constexpr uint32_t kGoal = 1724;
        const uint32_t data = Actor(ctx, actor);
        Store8(data + 1836, 0);
        Store32(data + 1892, kNone);
        Store16(data + 1896, 0);
        Store16(data + 2012, 0);
        Store16(data + 2014, 0);
        Store16(data + 1828, 0);
        Call(ctx, base, destination_initialize, data + kGoal);
    }


    // Lets a character's body do something {which action, ..}, 52 bytes: this makes an empty one
    constexpr uint32_t kActionSize = 52;
    uint32_t BeginAction(uint32_t action, uint32_t which)
    {
        for (uint32_t at = 0; at < kActionSize; at += 4)
            Store32(action + at, 0);
        Store32(action, which);
        return action;
    }
}

// What does a character that fights do next? It looks at its enemy, goes to a place from which it can shoot, and stays there.
//   In:  r3 the character; r4 the behavior's memory {.., +41 (byte) it can hit the enemy from here, +42 (byte) it wants another place,
//        +43 (byte) it hasn't looked at where the enemy went}
//   Out: r3 (bool) it goes on fighting
H3_REPLACE_INT(82533AB0, behavior_fight_decide, {
    enum GoalKind : int32_t { kIsAtPlace = 2, kFiringPosition = 3 };
    constexpr uint32_t kLosesSight = 0x2000, kChangesOften = 2, kChangesInCover = 4, kShootsFromBelow = 2, kArrivedBit = 0x40;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    const uint32_t known = TlsElement(ctx, kProps, Load32(data + 1196), 60);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Has it lost sight of the enemy? Then it forgets where they might be, and has to look again
    if ((Load32(data + 816) & kLosesSight) != 0)
    {
        if (const uint32_t facts = Facts(ctx, known); facts != 0)
        {
            const uint32_t bits = Load16(facts);
            Store16(facts + 72, 0);
            Store16(facts, bits & 0xFFFE);
        }
        Store8(memory + 43, 1);
    }
    if (Load8(memory + 43) != 0)
    {
        const uint32_t facts = Facts(ctx, known);
        if (facts == 0 || (Load16(facts) & 1) != 0)
            Store8(memory + 43, 0);
    }

    // It is told to stay: just look at the enemy, unless that one is too near
    if (Load8(data + 916) != 0)
    {
        const uint32_t range = frame.Address(0);
        StoreFloat(range, Real(kZero));
        Call(ctx, base, actor_get_combat_ranges, actor, 0u, 0u, range);
        if (Real(known + 52) > Real(range))
            Call(ctx, base, actor_prop_set_next_look, actor, Load32(data + 1196), 1u, 1u);
        return 1;
    }
    if (Load8(data + 60) == 0)
        return 1;

    // How this kind of character fights {bits, ..}
    const uint32_t properties = Call(ctx, base, actor_get_engage_properties, actor);
    // While it is still on a way, it goes on with that until the last bit of it
    bool isStillGoing = false;
    if (IsMoving(Actor(ctx, actor)))
    {
        const double rest = (Call(ctx, base, actor_path_get_length, actor, kNone), ctx.f1.f64);
        isStillGoing = !(rest < Real(kOne));
    }
    if (!isStillGoing)
    {
        if (Load32(data + 1488) == Load32(kNoFiringPosition))
        {
            if (Load8(memory + 42) != 0 && True(Call(ctx, base, actor_is_too_busy, actor)))
                Store8(memory + 42, 0);
        }
        else
        {
            // It has a place. Some characters don't use the same one again soon: note it
            const auto NotesPlace = [&] {
                if (properties == 0)
                    return false;
                const uint32_t bits = Load32(properties);
                if ((bits & kChangesOften) != 0)
                    return true;
                if (Load8(data + 825) == 0 || (bits & kChangesInCover) == 0)
                    return false;
                const int32_t goal = Short(data + 1724);
                return goal == kIsAtPlace || (goal == kFiringPosition && (Load16(data + 1726) & kArrivedBit) != 0);
            };
            if (NotesPlace())
                Call(ctx, base, actor_recent_value_add, actor, Load32(data + 1488), 0u);
            // Was it shot at too much there? Then leave the place
            if (True(Call(ctx, base, actor_is_too_busy, actor)))
            {
                Call(ctx, base, actor_recent_value_add, actor, Load32(data + 1488), 0u);
                Call(ctx, base, actor_take_firing_position, actor, Load32(kNoFiringPosition));
            }
        }
    }
    const uint32_t goesOn = Call(ctx, base, actor_choose_attack_place, actor, memory);

    // When it stands and sees or hears the enemy: could it hit them from here?
    if (IsMoving(Actor(ctx, actor)))
        return goesOn;
    const int32_t awareness = int8_t(Load8(known + 28));
    if (awareness < 1 || awareness > 2 || Load8(data + 825) != 0 || (Load32(data + 1720) & 1) != 0)
        return goesOn;
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, actor);
    const uint32_t posture = weapon != 0 && (Load32(weapon) & kShootsFromBelow) != 0 ? 5u : 0u;
    const uint32_t line = Call(ctx, base, actor_test_line_from_place, actor, data + 856, Load32(data + 1196), posture);
    Store8(memory + 41, int16_t(line) > 0 ? 1 : 0);
    return goesOn;
})

// Each tick of a character that flees: it runs to a place, screams now and then, and looks for another place when it can't get there.
//   In:  r3 the character; r4 the behavior's memory {.., +36 the place, .., +46 (2 bytes) ticks until it screams, +48 (2 bytes) ticks of
//        something else, .., +51 (byte) it has given up its place, +52 (byte) how it moves}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(825344D0, behavior_flee_act, {
    constexpr uint32_t kScreams = h3::native::cries::kFlee, kMostTries = 4;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    if (const int32_t ticks = Short(memory + 48); ticks > 0)
        Store16(memory + 48, uint32_t(ticks - 1));
    // Is it silent now {the unit's +1022 (2 bytes) where the data of its voice is, .., +14 (byte) it is speaking}? Then wait, and scream
    const uint32_t unit = Data(ctx, Load32(data + 20)), voice = unit + uint32_t(Short(unit + 1022));
    if (int8_t(Load8(voice + 14)) <= 0)
    {
        if (const int32_t ticks = Short(memory + 46); ticks > 0)
            Store16(memory + 46, uint32_t(ticks - 1));
        else
        {
            Call(ctx, base, actor_cry, actor, kScreams);
            // Again after half a second to one and a half
            const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660D + 0x3C6EF35F;
            Store32(seedAt, seed);
            const double half = Real(kHalf), seconds = Single(Single(double(seed >> 16)) * Real(kRandomToUnit) + half);
            Store16(memory + 46, ToWhole(Single(seconds * TicksPerSecond(ctx) + half)));
        }
    }

    // What it does with its body: look where it goes, and run
    constexpr uint32_t kLooksAhead = 4;
    Store32(data + 1516, 0);
    for (const uint32_t flag : { 1638u, 1565u, 1628u, 1564u })
        Store8(data + flag, 1);
    Store16(data + 1512, kLooksAhead);
    Store8(data + 1622, 1);

    // No place to run to: stop
    if (Load32(memory + 36) == Load32(kNoFiringPosition))
        return Call(ctx, base, actor_stay_here, actor);
    // It is there already, or waits for a way
    if (Load8(data + 60) == 0)
        return ctx.r3.u32;
    const uint32_t goal = EmptyGoal(frame.Address(16));
    Call(ctx, base, firing_position_record_initialize, goal, Load32(memory + 36));
    if (True(Call(ctx, base, actor_set_destination, actor, goal, 0u)))
    {
        Call(ctx, base, actor_take_firing_position, actor, Load32(memory + 36));
        Store8(data + 1444, Load8(memory + 52));
        return ctx.r3.u32;
    }
    // There is no way. The players' friends keep trying for a while; everybody else gives the place up
    if (Short(data + 2012) <= int32_t(kMostTries) && Load32(TlsSlot(ctx, kGame) + 16) == 1 && !FightsPlayers(ctx, base, data))
        return ctx.r3.u32;
    if (const uint32_t place = Load32(data + 1488); place != Load32(kNoFiringPosition))
    {
        // It still holds a place: leave it, and stop
        Call(ctx, base, actor_recent_value_add, actor, place, 0u);
        Call(ctx, base, actor_stay_here, actor);
        Call(ctx, base, actor_take_firing_position, actor, Load32(kNoFiringPosition));
    }
    Store32(memory + 36, Load32(kNoFiringPosition));
    Store8(memory + 51, 1);
    return ctx.r3.u32;
})

// Does a character go on looking at what it has noticed? When it has been there it says that it has found nothing.
//   In:  r3 the character; r4 the behavior's memory {.., +36 (byte) it has been there}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(82537010, behavior_investigate_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr uint32_t kFoundNobody = 21, kFoundNothing = 22, kImportance = 4;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor), handle = Load32(data + 1196);
    GuestFrame frame(ctx, base, 16);
    // What it knows about where the enemy might be
    const uint32_t facts = handle != kNone ? Facts(ctx, TlsElement(ctx, kProps, handle, 60)) : 0;
    if (facts == 0)
        return kStop;
    if (Load8(memory + 36) == 0)
        return kGoOn;
    Call(ctx, base, actor_say_about_known, actor, Load16(facts + 76) == 0 ? kFoundNobody : kFoundNothing, handle, kImportance);
    return kStop;
})

// Lets a character go and look at what it has noticed: the place where something was, or the way that its enemy went.
//   In:  r3 the character; r4 the behavior's memory {.., +36 (byte) it has been there}
//   Out: r3 = 1
H3_REPLACE_INT(82537140, behavior_investigate_decide, {
    enum LookAt : int32_t { kAWay = 0, kAPlace = 1 };
    constexpr uint32_t kNearEnough = 0x8202A1A4, kGoalNear = 0x820226CC;  // 4
    constexpr uint32_t kUsualFar = 0x82024B48, kUsualLeast = 0x82022518, kLeastPart = 0x820265BC;
    constexpr uint32_t kUp = 0x8203AAE4, kMissing = 0xFFFF;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    const uint32_t known = TlsElement(ctx, kProps, Load32(data + 1196), 60), facts = Facts(ctx, known);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    // It can't get any further: that has to do
    if (Load16(data + 1828) == 2)
    {
        Store8(memory + 36, 1);
        return 1;
    }
    if (Load8(data + 60) == 0)
        return 1;
    Store8(memory + 36, 0);
    const uint32_t eyes = frame.Address(32), world = frame.Address(48), place = frame.Address(64), goal = frame.Address(96);
    bool hasGoal = false;

    // Can it see the place from where it is?
    if (const uint32_t target = facts + 84; Load16(facts + 76) == kAPlace)
    {
        Call(ctx, base, ai_point_distance_squared_to_position, target, data + 856);
        if (ctx.f1.f64 > Real(kNearEnough))
            Store8(memory + 36, 0);
        else if (Load16(Actor(ctx, actor) + 1828) == 2)
            Store8(memory + 36, 1);
        else
        {
            Call(ctx, base, ai_point_get_world_position, target, world);
            Call(ctx, base, object_get_point, Load32(data + 20), 1u, world, 0u, 0u, 0u, eyes);
            const uint32_t cluster = Load16(facts + 96) != kMissing ? Call(ctx, base, point_get_cluster_ahead, world, kUp)
                : Load16(facts + 78);
            const uint32_t own = Outermost(ctx, Load32(data + 20));
            const uint32_t ownCluster = Load8(data + 880) != 0xFF ? Load16(data + 880) : kNone;
            // (see line_of_sight_get for these)
            Store32(frame.Address(28), 0);
            Store32(frame.Address(20), 0);
            Store8(frame.Address(15), 1);
            Store8(frame.Address(7), Load32(data + 904) != kNone ? 1 : 0);
            const uint32_t line = Call(ctx, base, line_of_sight_get, data + 844, ownCluster, eyes, cluster, 0u, 0u, kNone, own);
            Store8(memory + 36, int16_t(line) == 0 ? 1 : 0);
        }
    }

    if (Load8(memory + 36) == 0 && Short(facts + 76) == kAWay)
    {
        // Follow the way that the enemy went: as far along it as there is ground
        const uint32_t position = Call(ctx, base, prop_reference_position, known);
        if (const double length = Single(std::sqrt(Squares(Real(facts + 112), Real(facts + 108), Real(facts + 116)))); length > Real(kZero))
        {
            // {.., +24 how far, +28 how far at least}, 0 is "as usual"
            const uint32_t search = Call(ctx, base, actor_get_search_properties, actor);
            const uint32_t direction = frame.Address(32), result = frame.Address(208), sector = frame.Address(80);
            const double zero = Real(kZero);
            double far = Real(kUsualFar), least = Real(kUsualLeast);
            Copy(direction, facts + 108, 12);
            if (search != 0)
            {
                if (Real(search + 24) != zero)
                    far = Real(search + 24);
                if (Real(search + 28) != zero)
                    least = Real(search + 28);
                // Less than zero: the other way
                if (far < zero)
                {
                    far = -far;
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(direction + i, -Real(direction + i));
                }
            }
            if (const double part = Single(far * Real(kLeastPart)); least > part)
                least = part;
            // {(byte) something is in the way, .., +16 where in the map of ways it ends, .., +24 how far one gets}
            ctx.f1.f64 = far;
            Call(ctx, base, ai_sector_path_test, position + 76, Load32(position + 72), Load32(kUsualPathSettings), direction, 0u, 0u,
                result);
            double reach = Real(result + 24);
            if (Load8(result) == 0 || reach > least)
            {
                EmptyGoal(goal);
                if (reach > far)
                    reach = far;
                // Not quite to the end
                const double along = Single(reach - least);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(world + i, Single(along * Real(direction + i) + Real(position + 76 + i)));
                Store16(place + 12, Load16(position + 88));
                Store16(place + 14, kMissing);
                Store32(sector, Load32(result + 16));
                Copy(place, world, 12);
                Call(ctx, base, path_point_record_initialize, goal, place, sector);
                StoreFloat(goal + 36, Real(kGoalNear));
                hasGoal = True(Call(ctx, base, actor_set_destination, actor, goal, 0u));
                if (hasGoal)
                    return 1;
                goto noWay;
            }
        }
        // It doesn't know which way: go to where it believes the enemy to be
        EmptyGoal(goal);
        Call(ctx, base, prop_reference_record_initialize, goal, Load32(data + 1196));
        StoreFloat(goal + 40, Real(kGoalNear));
        StoreFloat(goal + 36, Real(kGoalNear));
        hasGoal = True(Call(ctx, base, actor_set_destination, actor, goal, 0u));
        Copy(place, position + 76, 16);
    }
    else if (Load8(memory + 36) == 0 && Short(facts + 76) == kAPlace)
    {
        EmptyGoal(goal);
        Call(ctx, base, actor_take_firing_position, actor, Load32(kNoFiringPosition));
        Call(ctx, base, path_point_record_initialize, goal, facts + 84, facts + 80);
        hasGoal = True(Call(ctx, base, actor_set_destination, actor, goal, 0u));
        Copy(place, facts + 84, 16);
    }
    else
    {
        // It has seen the place, or there is nothing to look at: stop
        Call(ctx, base, actor_stay_here, actor);
        return 1;
    }
    if (hasGoal)
        return 1;

noWay:
    // There is no way. If it is almost there, that is good enough
    Call(ctx, base, ai_point_get_world_position, place, world);
    const double x = Single(Real(data + 856) - Real(world)), y = Single(Real(data + 860) - Real(world + 4));
    const double z = Single(Real(data + 864) - Real(world + 8));
    if (Squares(y, z, x) < Real(kOne))
    {
        Call(ctx, base, actor_stay_here, actor);
        Store8(memory + 36, 1);
        return 1;
    }
    // Else try a few times; more often on foot than in a vehicle
    if (Load8(data + 825) == 0)
    {
        const int32_t mostTries = Load32(data + 904) == kNone ? 32 : 3;
        if (Short(data + 2012) < mostTries)
            return 1;
    }
    if (Load16(facts + 76) == kAWay)
        Call(ctx, base, actor_prop_acknowledge, actor, Load32(data + 1196), 3u);
    Store8(memory + 36, 1);
    return 1;
})

// What does a character on patrol do next? It goes from one point of its route to the next; at each it may turn, wait, or do what the
// level's makers have written for it.
//   In:  r3 the character; r4 (2 bytes) how deep this behavior is in the others; r5 where to put a request to the behavior below: {..,
//        +12 (byte) and +13 (byte) which one, .., +16 (2 bytes) for how many ticks, +18 (2 bytes) ..}
//   Out: r3 = kStay, NONE, or what it does at the point, see behavior_scarab_search_decide
H3_REPLACE_INT(82538048, behavior_patrol_decide, {
    enum RouteBits : uint32_t { kIsThere = 2, kTurns = 4, kHasBegun = 8, kIsDone = 16 };
    constexpr uint32_t kStay = 3, kDepths = 314, kMostDepths = 8, kLastPart = 0x82022514, kFacing = 0x82028FCC, kMissing = 0xFFFF;
    constexpr uint32_t kScriptSize = 392;  // slot of the scripts that characters follow
    const uint32_t actor = ctx.r3.u32, depth = ctx.r4.u32, request = ctx.r5.u32, data = Actor(ctx, actor);
    const int32_t level = int16_t(depth);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    // This behavior's memory {.., +2 (2 bytes) what it does there, .., +36 (2 bytes) which route, +38 (2 bytes) which point, +40 (2 bytes)
    // ticks until it goes on, +42 (2 bytes) ticks to wait at the point, .., +52 which way to look there, +56 (2 bytes), +58 (2 bytes) bits,
    // +60 (2 bytes) a script}
    const uint32_t route =
        level >= 0 && level < int32_t(kMostDepths) ? data + uint32_t(Short(data + (uint32_t(level) + kDepths) * 2)) + 116 : 0;

    // Has it come to the point?
    const auto Arrives = [&] {
        if (Load16(data + 1828) == 2)
            return true;
        if (!IsMoving(data))
            return false;
        Call(ctx, base, actor_path_get_length, actor, kNone);
        return ctx.f1.f64 < Real(kLastPart) && True(Call(ctx, base, patrol_step_is_over, actor, route));
    };
    if (Arrives())
        Store16(route + 58, Load16(route + 58) | kIsThere);

    uint32_t next = kStay;
    bool isReady = false;
    const bool isThere = (Load16(route + 58) & kIsThere) != 0;
    if (isThere)
    {
        if (const int32_t ticks = Short(route + 40); ticks > 0)
            Store16(route + 40, uint32_t(ticks - 1));
        isReady = True(Call(ctx, base, patrol_step_is_over, actor, route));
    }
    // It has waited long enough: on to the next point
    if (Load8(data + 60) != 0 && isThere && isReady)
    {
        const uint32_t sector = frame.Address(0), place = frame.Address(16), goal = frame.Address(32);
        if (True(Call(ctx, base, patrol_choose_next, actor, route, place, sector)))
        {
            EmptyGoal(goal);
            Call(ctx, base, path_point_record_initialize, goal, place, sector);
            // It doesn't wait there: no need to slow down
            if (Load16(route + 40) == 0)
                Store16(goal + 2, Load16(goal + 2) | 4);
            if (True(Call(ctx, base, actor_set_destination, actor, goal, 0u)))
                Store16(route + 58, Load16(route + 58) & ~(kIsThere | kHasBegun | kIsDone));
        }
        else
            next = kNone;
    }
    if (int16_t(next) == -1)
        return next;

    if (const uint32_t now = Actor(ctx, actor); IsMoving(now))
        Store8(data + 1631, 1);
    else
    {
        // At a point where it shall look somewhere: does it look there already?
        const uint32_t direction = frame.Address(16);
        bool hasDirection = false;
        bool looksThere = false;
        if ((Load16(route + 58) & kTurns) != 0)
        {
            const uint32_t angles = frame.Address(0);
            const double zero = Real(kZero);
            StoreFloat(angles, Real(route + 52));
            StoreFloat(angles + 4, zero);
            Call(ctx, base, vector3d_from_angles, direction, angles);
            StoreFloat(direction + 8, zero);
            Call(ctx, base, vector3d_normalize, direction);
            if (ctx.f1.f64 > zero)
            {
                const double sideways = Single(Real(data + 944) * Real(direction + 4) + Single(Real(data + 948) * Real(direction + 8)));
                looksThere = Single(Real(data + 940) * Real(direction) + sideways) > Real(kFacing);
                hasDirection = true;
            }
        }
        // Then it does what there is to do at the point
        const int32_t ticks = Short(route + 42);
        const bool hasSomethingToDo = ticks > 0 || Load16(route + 60) != kMissing;
        const uint32_t bits = Load16(route + 58);
        if (hasSomethingToDo && ((bits & kHasBegun) != 0 || !hasDirection || looksThere) && (bits & kIsDone) == 0)
        {
            if ((bits & kHasBegun) == 0)
            {
                bool begins = false;
                if (ticks > 0)
                {
                    // Wait
                    Store8(request + 12, 5);
                    Store8(request + 13, 9);
                    Store16(request + 16, Load16(route + 42));
                    Store16(request + 18, Load16(route + 56));
                    begins = true;
                }
                else if (const uint32_t script = Load16(route + 60); script != kMissing)
                {
                    const uint32_t entry = Call(ctx, base, actor_begin_command_script, actor, script, kNone);
                    begins = entry != kNone;
                    if (begins)
                        Store16(TlsElement(ctx, tls::kCommandScripts, entry, kScriptSize) + 2, 1);
                }
                if (begins)
                    Store16(route + 58, Load16(route + 58) | kHasBegun);
            }
            if (const uint32_t after = Load16(route + 58); (after & kHasBegun) != 0)
            {
                next = Call(ctx, base, behavior_scarab_search_decide, actor, depth, request);
                if (int16_t(next) == -1)
                {
                    Store16(route + 58, Load16(route + 58) | kIsDone);
                    next = kStay;
                }
            }
            else
                Store16(route + 58, after | kHasBegun | kIsDone);
        }
        // Look where it shall look
        if (int16_t(next) == int32_t(kStay) && hasDirection)
        {
            constexpr uint32_t kLooksInDirection = 3, kKindOfLook = 5;
            Store16(data + 1512, kLooksInDirection);
            Store32(data + 1516, kKindOfLook);
            Copy(data + 1520, direction, 12);
            Store8(data + 1567, 1);
        }
    }
    if (int16_t(next) == int32_t(kStay))
        Store16(route + 2, kMissing);
    return next;
})

// Does a character go on with what it does after a fight?
//   In:  r4 the behavior's memory {.., +47 (byte) there is something to inspect}
//   Out: r3 = the behavior that it should change to, or kGoOn
H3_REPLACE_INT(82539618, behavior_postcombat_check, {
    constexpr uint32_t kGoOn = behaviors::kGoOn, kNextBehavior = 127;
    return Load8(ctx.r4.u32 + 47) != 0 ? kNextBehavior : kGoOn;
})

// Does a character want to search for the enemy together with others? Not if the level's makers let it search by itself.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(8253B0F8, behavior_search_sync_wants, {
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(Call(ctx, base, actor_squad_task_allows_search, actor)))
        return 0;
    Call(ctx, base, squad_order_note_enemy_met, actor);
    return 3;
})

// Does it go on with that?
//   In:  r3 the character
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(8253B150, behavior_search_sync_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (True(Call(ctx, base, actor_squad_task_allows_search, actor)))
        return kStop;
    Call(ctx, base, squad_order_note_enemy_met, actor);
    return kGoOn;
})

// Several characters want to go after an enemy together. Does this one still wait for the others? It stops waiting when all are there, when
// somebody has given the sign, or after ten seconds.
//   In:  r3 the character; r4 the behavior's memory {.., +36 what they do together, .., +48 (2 bytes) ticks until it goes after the sign}
//   Out: r3 = kGoOn (waiting) or kStop
H3_REPLACE_INT(8253B908, behavior_pursuit_sync_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr uint32_t kMost = 10, kLongestSeconds = 10, kNoAnswer = 0x82032938;  // -1
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    // {.., +4 ten characters, 12 bytes each {who, +4 (2 bytes) not yet, ..}, .., +144 (byte) the sign was given, +148 whom they go after,
    // +152 when somebody last counted, +156 (2 bytes) for how many ticks they have waited, +160 what the enemy did: -1 isn't known, ..,
    // +188 ..}
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, Load32(memory + 36), kJointSize);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    bool stops = false;
    if (Load32(joint + 148) == kNone)
        stops = true;
    else if (Load8(joint + 144) == 0)
    {
        if (const uint32_t time = TlsSlot(ctx, kGameTime), now = Load32(time + 12); int32_t(Load32(joint + 152)) < int32_t(now))
        {
            // The first of them in this tick counts for all
            Store32(joint + 152, now);
            stops = true;
            for (uint32_t i = 0; i < kMost && stops; ++i)
            {
                const uint32_t member = joint + i * 12;
                if (Load32(member + 4) == kNone || Load16(member + 8) != 0)
                    continue;
                const uint32_t other = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kActors), Load32(member + 4));
                if (other != 0 && Load8(other + 820) != 0 && Load8(other + 9) != 0)
                    stops = false;
            }
            if (!stops)
            {
                const int32_t ticks = Short(joint + 156);
                if (ticks > Short(time + 4) * int32_t(kLongestSeconds))
                    stops = true;
                else
                    Store16(joint + 156, uint32_t(ticks + 1));
            }
        }
    }
    else
    {
        const int32_t ticks = int16_t(Load16(memory + 48) - 1);
        Store16(memory + 48, uint32_t(ticks));
        stops = ticks <= 0;
    }
    if (!stops)
        return kGoOn;

    // Off they go. This one now knows what the others know about where the enemy went
    Store8(joint + 144, 1);
    const uint32_t handle = Load32(data + 1196);
    const uint32_t facts = handle != kNone ? Facts(ctx, TlsElement(ctx, kProps, handle, 60)) : 0;
    if (facts == 0)
        return kStop;
    if (Real(joint + 160) != Real(kNoAnswer))
        Copy(facts + 76, joint + 164, 24);
    if (Real(joint + 188) != Real(kNoAnswer))
        Copy(facts + 108, joint + 192, 12);
    return kStop;
})

// Does a character go on shooting at the place where its enemy has disappeared? Until its time is over, and until the enemy is far from
// there.
//   In:  r3 the character; r4 the behavior's memory {.., +36 since when, .., +58 (2 bytes) for how many ticks}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(8253D188, behavior_suppressing_fire_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t properties = Call(ctx, base, actor_get_presearch_properties, actor);
    const uint32_t handle = Load32(data + 1196), place = frame.Address(0);
    if (properties == 0 || handle == kNone)
        return kStop;
    // Until its time is over
    if (int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(memory + 36)) <= Short(memory + 58))
        return kGoOn;
    const uint32_t known = TlsElement(ctx, kProps, handle, 60), facts = Facts(ctx, known);
    if (facts == 0)
        return kStop;
    // How far is the enemy really from where it is believed to be?
    Call(ctx, base, object_get_origin, Load32(known + 16), place);
    Call(ctx, base, ai_point_distance_squared_to_position, facts + 24, place);
    return Single(std::sqrt(ctx.f1.f64)) > Real(properties + 20) ? kStop : kGoOn;
})

// Lets a character go to the enemy that it has lost, to drive them out of their cover.
//   In:  r3 the character; r4 the behavior's memory {.., +44 (byte) goes quite near, .., +48 which enemy}
//   Out: r3 (bool) it goes on
// (name unconfirmed)
H3_REPLACE_INT(8253D758, actor_go_to_lost_enemy, {
    constexpr uint32_t kNear = 0x82022518, kLessNear = 0x82022C0C;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor), enemy = Load32(data + 1196);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // It has another enemy now
    if (enemy != Load32(memory + 48))
        return 0;
    if (Load8(data + 60) == 0)
        return 1;
    const uint32_t goal = EmptyGoal(frame.Address(0));
    Call(ctx, base, prop_reference_record_initialize, goal, enemy);
    // How near is enough: +40. When it needn't go quite near, +36 is the same
    const bool goesNear = Load8(memory + 44) != 0;
    const double near = Real(goesNear ? kNear : kLessNear);
    if (!goesNear)
        StoreFloat(goal + 36, near);
    StoreFloat(goal + 40, near);
    const uint32_t hasWay = Call(ctx, base, actor_set_destination, actor, goal, 0u);
    // No way: then it has at least noticed them, and thinks again
    if (!True(hasWay))
    {
        Call(ctx, base, actor_prop_set_noticed, actor, Load32(data + 1196), 1u, 1u);
        Store8(Actor(ctx, actor) + 60, 0);
    }
    return hasWay;
})

// Does a character want to drive its enemy out of their cover? Only if it doesn't see them, and there is a place to look at.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(8253D8D0, behavior_uncover_wants, {
    constexpr int32_t kLost = 3;
    constexpr uint32_t kAPlace = 1;
    const uint32_t data = Actor(ctx, ctx.r3.u32), handle = Load32(data + 1196);
    GuestFrame frame(ctx, base, 16);
    if (handle == kNone || Load8(data + 832) != 0)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, handle, 60), facts = Facts(ctx, known);
    // It must have lost sight of the enemy
    if (facts == 0 || int8_t(Load8(known + 28)) < kLost)
        return 0;
    return Load16(facts + 76) == kAPlace || !True(Call(ctx, base, prop_reference_seen_flag_40, known)) ? 3 : 0;
})

// The idea to get into a vehicle in which a friendly player sits: the nearest one; those of the character's own scene seem half as near.
//   In:  r3 the character
//   Out: r3 = NONE, always: it only notes the vehicle
H3_REPLACE_INT(8253DFB8, impulse_enter_friendly_vehicle, {
    constexpr uint32_t kIsOrdered = 4, kNoSeat = 0xFFFF, kVehicleType = 1u << 1;
    constexpr uint32_t kReach = 0x82022850, kTwo = 0x820242D8;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 128);
    // Not while it follows a script, and not when it is already on its way to a vehicle because of an order
    if (Load32(data + 2688) != kNone || Load8(data + 834) != 0)
        return kNone;
    if (Load32(data + 1360) != kNone && (Load16(data + 1372) & kIsOrdered) != 0)
        return kNone;

    const uint32_t players = frame.Address(20), place = frame.Address(0);
    uint32_t best = kNone;
    double nearest = Real(kLargest);
    Store32(players + 8, kNone);
    Store32(players + 4, kNone);
    Store32(players, TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use
    while (const uint32_t player = Call(ctx, base, data_iterator_next, players))
    {
        const uint32_t unit = Load32(player + 40);
        if (unit == kNone)
            continue;
        // Only friends
        if (!True(Call(ctx, base, teams_are_allied, Load32(player + 312), uint32_t(Short(data + 32)))) &&
            int32_t(Load32(player + 312)) != Short(data + 32))
            continue;
        // In which vehicle does the player sit?
        const uint32_t unitData = Data(ctx, unit);
        if (Load16(unitData + 582) == kNoSeat)
            continue;
        const uint32_t vehicle = Call(ctx, base, object_get_outermost_vehicle, Load32(unitData + 16));
        const uint32_t vehicleData = Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kVehicleType);
        // Is there a seat for it, and can it get there? (Those of its own scene may be twice as far away)
        if (vehicleData == 0 || !True(Call(ctx, base, actor_can_board_vehicle, actor, vehicle, 0u, 1u)))
            continue;
        const double weight = Real(Load32(vehicleData + 1280) == Load32(data + 48) ? kTwo : kOne);
        ctx.f1.f64 = Single(weight * Real(kReach));
        if (!True(Call(ctx, base, actor_object_reachable, actor, vehicle, 0u, 1u)))
            continue;
        Call(ctx, base, object_get_origin, vehicle, place);
        const double x = Single(Real(place) - Real(data + 856)), z = Single(Real(place + 8) - Real(data + 864));
        const double y = Single(Real(place + 4) - Real(data + 860));
        if (const double distance = Squares(z, x, y); distance < nearest)
        {
            best = vehicle;
            nearest = distance;
        }
    }
    if (best == kNone)
        return kNone;

    // It gets to know the vehicle, if it doesn't yet, and chooses it
    const uint32_t handle = Call(ctx, base, actor_find_prop_of_object, actor, best, 1u, 2u);
    if (handle != kNone && int8_t(Load8(TlsElement(ctx, kProps, handle, 60) + 28)) < 1)
        Call(ctx, base, actor_update_knowledge, actor, handle, 1u);
    Call(ctx, base, actor_set_vehicle_to_enter, actor, best, 0u);
    return kNone;
})

// The idea to fight the enemy with a vehicle that stands around: the best one that the character knows of and can get to, when that is
// nearer than half the way to the enemy.
//   In:  r3 the character
//   Out: r3 = NONE, always: it only notes the vehicle
H3_REPLACE_INT(8253E230, impulse_vehicle_entry_engage, {
    constexpr uint32_t kIsVehicle = 4, kStaysEmpty = 1u << 9, kSpecialKind = 5, kProblemSize = 76;
    constexpr uint32_t kFarthest = 0x82022BBC, kOwnScene = 0x82022B14, kOtherScene = 0x8202B128, kSpecial = 0x82026484, kMostTurns = 0x82058C34;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 368);
    // How it moves {.., +4 its width, ..}
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92)), own = data + 936;
    if (Load32(data + 2688) != kNone || Load32(data + 1360) != kNone || Load32(data + 1196) == kNone || movement == 0 || Load8(data + 60) == 0)
        return kNone;
    if (!True(Call(ctx, base, actor_unit_can_turn, actor)))
        return kNone;
    Call(ctx, base, actor_update_own_location, actor);
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, own)) || Load8(data + 917) == 0)
        return kNone;

    const uint32_t search = Call(ctx, base, shared_buffer_take), searchAt = frame.Address(16);
    const uint32_t enemy = TlsElement(ctx, kProps, Load32(data + 1196), 60);
    const uint32_t lengthAt = frame.Address(8), nearestAt = frame.Address(12), settings = frame.Address(32), problem = frame.Address(64);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    Store32(searchAt, search);
    double best = Real(kFarthest);
    uint32_t chosen = kNone;
    bool hasSearched = false;
    // Go through everything that it knows of
    for (uint32_t handle = Load32(Actor(ctx, actor) + 100), next = kNone; handle != kNone; handle = next)
    {
        const uint32_t known = TlsElement(ctx, kProps, handle, 60);
        next = Load32(known + 36);
        const int32_t awareness = int8_t(Load8(known + 28));
        if (Load8(known + 2) != kIsVehicle || awareness < 1 || awareness > 2)
            continue;
        // Is it a vehicle that somebody of the level's makers has given to the AI, or else the special kind (5)?
        const uint32_t vehicle = Load32(known + 16), vehicleData = Data(ctx, vehicle), tag = TagOf(Load32(vehicleData));
        if (Load32(vehicleData + 1280) == kNone && Call(ctx, base, vehicle_get_physics_type, vehicle) != kSpecialKind)
            continue;
        if ((Load32(tag + 780) & kStaysEmpty) != 0 || !True(Call(ctx, base, actor_can_board_vehicle, actor, vehicle, 1u, 1u)))
            continue;
        ctx.f1.f64 = zero;
        if (!True(Call(ctx, base, actor_object_reachable, actor, vehicle, 0u, 0u)))
            continue;
        // How far away it seems: nearer when it belongs to the character's scene; it also depends on how the fight goes
        const double scene = Real(Load32(vehicleData + 1280) == Load32(data + 48) ? kOwnScene : kOtherScene);
        const double kind = Call(ctx, base, vehicle_get_physics_type, vehicle) == kSpecialKind ? Real(kSpecial) : one;
        const int32_t danger = Short(data + 770);
        const double haste = danger >= 8 ? Real(kSpecial) : danger < 6 ? Real(kOwnScene) : one;
        const double distance = Single(Single(Single(Real(known + 52) * haste) * kind) * scene);
        if (!(distance < best))
            continue;
        const uint32_t position = Call(ctx, base, prop_reference_position, known), sector = position + 72;
        Call(ctx, base, target_find_way_place, actor, handle);
        if (!True(Call(ctx, base, pathfinding_sector_reference_valid, sector)))
            continue;
        // The first one: search the ways from here, with regard to where the enemy is
        if (!hasSearched)
        {
            const uint32_t enemyPlace = Call(ctx, base, prop_reference_position, enemy) + 4;
            Call(ctx, base, actor_get_pathfinding_settings, actor, settings);
            for (uint32_t at = 0; at < kProblemSize; at += 4)
                Store32(problem + at, 0);
            // {the width, +4 and +8 nobody, +12 where it begins, +28 on which piece of ground, +32 where the enemy is, +44 who that is,
            // +48 how much that counts, +52 half, .., +60 how far, .., +68 to +72 (bytes) switches}
            StoreFloat(problem, Real(movement + 4));
            Store8(problem + 69, 1);
            StoreFloat(problem + 64, zero);
            Store32(problem + 4, kNone);
            Store32(problem + 8, kNone);
            Store8(problem + 68, 1);
            Copy(problem + 12, data + 920, 16);
            StoreFloat(problem + 60, Real(kMostTurns));
            StoreFloat(problem + 48, one);
            StoreFloat(problem + 52, half);
            Store8(problem + 70, 1);
            StoreFloat(problem + 56, zero);
            Store8(problem + 72, 1);
            Store8(problem + 71, 0);
            Store32(problem + 28, Load32(own));
            Copy(problem + 32, enemyPlace, 12);
            Store32(problem + 44, Load32(enemy + 16));
            Call(ctx, base, path_search_prepare, problem, search, 0u, 0u, settings, 0u);
            Call(ctx, base, path_search_start, search);
            hasSearched = true;
        }
        // Is there a way, and doesn't it lead too close to the enemy?
        Call(ctx, base, path_measure, search, position + 76, Load32(sector), lengthAt, nearestAt, 0u);
        if (!(Real(lengthAt) < Real(kMostTurns)) || !(Real(nearestAt) > Single(Real(enemy + 52) * half)))
            continue;
        chosen = vehicle;
        best = distance;
    }
    if (chosen != kNone)
        Call(ctx, base, actor_set_vehicle_to_enter, actor, chosen, 0u);
    Call(ctx, base, shared_buffer_release, searchAt);
    return kNone;
})

// What does a character do that wants to get into a vehicle? It goes to the seat, and then climbs in.
//   In:  r3 the character; r4 the behavior's memory {.., +36 the angle at which it gets in, +40 (2 bytes) how often it has found no way,
//        +42 (2 bytes) for how many ticks it has been near, +44 (byte) it is almost there}
//   Out: r3 (bool) it goes on
H3_REPLACE_INT(8253E808, behavior_enter_vehicle_decide, {
    constexpr uint32_t kOnItsWay = 3, kMostTries = 5, kGiantKind = 2, kFarther = 0x82026484;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 352);
    // {vehicle, +4 seat, +8 where one gets in, +20 which way that is, .., +40 (byte) is very near, +41 (byte) looks at it, +42 (byte) is
    // near}
    const uint32_t seat = frame.Address(16);
    Call(ctx, base, actor_get_seat_to_enter, actor, seat);
    if (Load16(data + 1374) == 0xFFFF || Load32(data + 1360) == kNone || Load32(data + 1364) == kNone || Load16(data + 1376) != kOnItsWay)
        return 0;
    const double one = Real(kOne);
    // Near for a second: that has to do, however it stands
    if (Load8(seat + 42) == 0)
        Store16(memory + 42, 0);
    else
    {
        const int32_t ticks = int16_t(Load16(memory + 42) + 1);
        const double tickSeconds = Real(TlsSlot(ctx, kGameTime) + 8);
        Store16(memory + 42, uint32_t(ticks));
        if (!(Single(tickSeconds * Single(double(ticks))) < one))
        {
            Store8(seat + 41, 1);
            Store8(seat + 40, 1);
        }
    }

    uint32_t goesOn = 1;
    if (Load8(seat + 40) == 0)
    {
        if (Load8(data + 60) != 0)
        {
            // Go there
            const uint32_t place = frame.Address(128), sector = frame.Address(8), goesAround = frame.Address(0), goal = frame.Address(144);
            goesOn = 0;
            if (True(Call(ctx, base, vehicle_find_way_place, actor, Load32(data + 1360), seat + 8, place, sector, goesAround, 0u)))
            {
                const uint32_t kind = Call(ctx, base, vehicle_get_physics_type, Load32(data + 1360));
                EmptyGoal(goal);
                Call(ctx, base, path_point_record_initialize, goal, place, sector);
                Store32(goal + 24, Load8(goesAround) == 0 && kind != kGiantKind ? Load32(data + 1360) : kNone);
                goesOn = Call(ctx, base, actor_set_destination, actor, goal, 0u);
                Store32(data + 1720, Load32(data + 1720) & 0xEFFFFFFF);
            }
            if (True(goesOn))
                Store16(memory + 40, 0);
            else
            {
                // After a few tries it doesn't want the vehicle any more
                const int32_t tries = int16_t(Load16(memory + 40) + 1);
                Store16(memory + 40, uint32_t(tries));
                goesOn = 1;
                if (tries > int32_t(kMostTries))
                {
                    goesOn = 0;
                    Store8(Actor(ctx, actor) + 60, 0);
                    Call(ctx, base, actor_set_vehicle_to_enter, actor, kNone, 0u);
                }
            }
        }
    }
    else if (Load8(seat + 41) == 0)
        ClearGoal(ctx, base, actor);  // it has to turn first
    else
    {
        // Climb in {.., +4 the vehicle, +8 (2 bytes) the seat, +10 and +11 (bytes) nothing special}
        const uint32_t action = BeginAction(frame.Address(64), h3::native::actions::kVehicleEnter);
        Store32(action + 4, Load32(data + 1364));
        Store16(action + 8, Load16(data + 1374));
        goesOn = Call(ctx, base, object_submit_action, Load32(data + 20), action);
    }
    if (!True(goesOn))
        return goesOn;

    // Which way it will look, and whether it is almost there. Once it is, it has to be farther away again before it isn't
    ctx.f1.f64 = Real(seat + 24);
    ctx.f2.f64 = Real(seat + 20);
    Call(ctx, base, game_atan2);
    StoreFloat(memory + 36, Single(ctx.f1.f64));
    bool isNear = false;
    if (IsMoving(Actor(ctx, actor)))
    {
        const double limit = Load8(memory + 44) != 0 ? Real(kFarther) : one;
        Call(ctx, base, actor_path_get_length, actor, kNone);
        isNear = ctx.f1.f64 < limit;
    }
    else
    {
        const double x = Single(Real(seat + 8) - Real(data + 856)), z = Single(Real(seat + 16) - Real(data + 864));
        const double y = Single(Real(seat + 12) - Real(data + 860));
        isNear = Squares(z, x, y) < one;
    }
    Store8(memory + 44, isNear ? 1 : 0);
    return goesOn;
})

// The idea to get out of a vehicle: because the character wants another one, or, if it drives, so that a player can have the wheel.
//   In:  r3 the character
//   Out: r3 = NONE, always: it gets out right here
H3_REPLACE_INT(8253F220, impulse_vehicle_exit, {
    enum PlayerBits : uint32_t { kPlays = 1, kIsLeaving = 2 };
    constexpr uint32_t kSpecialKind = 5, kSeats = 64, kVehicleType = 1, kSeatsOff = 324, kMostUsers = 4;
    constexpr uint32_t kNearEnough = 0x820588BC, kWaitsLong = 0x82022850, kTwo = 0x820242D8;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), vehicle = Load32(data + 904);
    GuestFrame frame(ctx, base, 240);
    if (Load32(data + 2688) != kNone || vehicle == kNone || Load8(data + 902) != 0)
        return kNone;
    bool wantsOut = false, isUsual = true;  // (isUsual: it only does so where it's safe, I think)

    // The driver's seat of the vehicle: may a player have it? {.., +1398 (2 bytes) in how many ticks it gets out}
    // Gives false when the character shall not get out in this tick
    const auto MakeRoom = [&] {
        const uint32_t scratch = frame.Address(0), players = frame.Address(36), other = frame.Address(16);
        const double half = Real(kHalf);
        Store32(scratch, kNone);
        const uint32_t seat = Call(ctx, base, vehicle_find_driver_seat, Load32(data + 904), scratch), driven = Load32(scratch);
        const int32_t seatNumber = int16_t(seat);
        const auto IsVehicleWithSeat = [&] {
            return seatNumber >= 0 && seatNumber < int32_t(kSeats) && Load8(ObjectEntry(ctx, driven) + 3) == kVehicleType;
        };
        // Is that seat switched off? {.., +1296 one bit for each}
        if (IsVehicleWithSeat() && (Load32(Data(ctx, driven) + (uint32_t(seatNumber) / 32 + kSeatsOff) * 4) >> (seatNumber % 32) & 1) != 0)
            return false;
        // The driver, in a fight: wait first
        if (Load8(data + 901) != 0 && Short(data + 770) >= 3)
        {
            const int32_t before = Short(data + 1398);
            const int32_t ticks = int16_t(ppc::Fctiwz(Single(TicksPerSecond(ctx) * Real(kWaitsLong) + half)));
            if (before < ticks)
                Store16(data + 1398, uint32_t(ticks));
            return false;
        }
        bool nobodyWants = true;
        if (Load32(TlsSlot(ctx, kGame) + 16) != 1 || !FightsPlayers(ctx, base, data))
        {
            // Go through the friendly players: does one look at the seat, stand near the vehicle, or drive it?
            Store32(players + 8, kNone);
            Store32(players + 4, kNone);
            Store32(players, TlsSlot(ctx, kPlayers));
            while (const uint32_t player = Call(ctx, base, data_iterator_next, players))
            {
                const uint32_t bits = Load32(player + 4);
                if ((bits & kIsLeaving) != 0 || (bits & kPlays) == 0)
                    continue;
                if (True(Call(ctx, base, teams_are_enemies, uint32_t(Short(data + 32)), Load32(player + 312))))
                    continue;
                const uint32_t id = Load32(players + 4), looks = Call(ctx, base, user_record_find, id);
                int32_t user = -1;
                for (uint32_t i = 0; i < kMostUsers && user < 0; ++i)
                    if (Load32(TlsSlot(ctx, tls::kAiPlayerStates) + i * kUserSize) == id)
                        user = int32_t(i);
                // What a player at this console looks at {id, +4 the vehicle, +8 (2 bytes) the seat, +10 (2 bytes) for how long}
                if (looks != 0)
                {
                    if (Load32(looks + 4) == driven && Short(looks + 8) == seatNumber && Short(looks + 10) > 0)
                        nobodyWants = false;
                    if (nobodyWants && Short(data + 1420) == user)
                        nobodyWants = false;
                }
                if (const uint32_t unit = Load32(player + 40); nobodyWants && unit != kNone)
                {
                    const uint32_t unitData = Data(ctx, unit);
                    if (const int32_t sitsIn = Short(unitData + 582); sitsIn == -1)
                    {
                        Call(ctx, base, object_get_origin, Load32(data + 904), scratch);
                        Call(ctx, base, object_get_origin, unit, other);
                        const double z = Single(Real(other + 8) - Real(scratch + 8)), x = Single(Real(other) - Real(scratch));
                        const double y = Single(Real(other + 4) - Real(scratch + 4));
                        nobodyWants = !(Squares(x, z, y) < Real(kNearEnough));
                    }
                    else
                        nobodyWants = !(IsVehicleWithSeat() && Load32(unitData + 16) == driven && sitsIn == seatNumber);
                }
                if (nobodyWants)
                    continue;
                // Somebody does: give them a second
                const int32_t before = Short(data + 1398), ticks = int16_t(ppc::Fctiwz(Single(TicksPerSecond(ctx) + half)));
                if (before < ticks)
                    Store16(data + 1398, uint32_t(ticks));
                break;
            }
        }
        // Nobody wants the driver's seat, and this character isn't the driver: then it gets out, to take the wheel itself
        if (!nobodyWants || Load8(data + 901) != 0)
            return true;
        const double longest = Single(TicksPerSecond(ctx) * Real(kTwo));
        int32_t ticks = Short(data + 1398);
        if (ticks > ppc::Fctiwz(Single(longest + half)))
            ticks = int16_t(ppc::Fctiwz(Single(longest + half)));
        Store16(data + 1398, uint32_t(ticks));
        if (ticks > 0 || !True(Call(ctx, base, actor_consider_vehicle_seat, actor, driven, seat, 0u, 0u)))
            return true;
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, actor_set_vehicle_seat, actor, driven, seat, 0u, 0u);
        wantsOut = true;
        isUsual = false;
        return true;
    };

    if (vehicle != Load32(data + 1360) || Short(data + 1376) < 3)
    {
        // It should be in another vehicle, or not in this one any more
        Store16(data + 1398, 0);
        wantsOut = true;
        isUsual = false;
    }
    else if (Load8(data + 901) != 0 && Call(ctx, base, vehicle_get_physics_type, vehicle) == kSpecialKind)
    {
        // The driver of a special kind (5): get out if it has seen the enemy for ten ticks and can't turn its gun to them
        const uint32_t enemy = Load32(data + 1196), known = enemy != kNone ? TlsElement(ctx, kProps, enemy, 60) : 0;
        const uint32_t facts = known != 0 ? Facts(ctx, known) : 0;
        const int32_t awareness = facts != 0 ? int8_t(Load8(known + 28)) : 0;
        if (awareness >= 1 && awareness <= 2 && Short(facts + 2) >= 10
            && !True(Call(ctx, base, vehicle_gun_reaches_target, actor, vehicle, enemy)))
        {
            wantsOut = true;
            Store16(data + 1398, 0);
        }
    }
    else
    {
        // Nobody of its team is on the way to the driver's seat
        if (Call(ctx, base, vehicle_get_next_driver, vehicle, uint32_t(Short(data + 32))) == kNone && !MakeRoom())
            return kNone;
    }
    if (!wantsOut || Short(data + 1398) > 0)
        return kNone;
    const uint32_t action = BeginAction(frame.Address(48), h3::native::actions::kVehicleExit);
    Store8(action + 5, isUsual ? 1 : 0);
    Call(ctx, base, object_submit_action, Load32(data + 20), action);
    return kNone;
})

// The idea to jump out of a vehicle because of a danger: a grenade that sticks to it, for example.
//   In:  r3 the character
//   Out: r3 = NONE, always: it jumps out right here
H3_REPLACE_INT(8253F850, impulse_danger_vehicle_exit, {
    constexpr uint32_t kMovingThing = 3, kAnyKind = 0xFFFFFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), vehicle = Load32(data + 904);
    GuestFrame frame(ctx, base, 112);
    if (Load32(data + 2688) != kNone || vehicle == kNone || Load8(data + 902) != 0)
        return kNone;
    bool jumps = false;
    // Has it noticed the danger {.., +1220 (2 bytes) which kind, .., +1228 which object, .., +1236 what it knows of it}, and does nobody
    // drive?
    const uint32_t vehicleData = Data(ctx, vehicle);
    if (Load32(vehicleData + 664) == kNone && Load32(vehicleData + 364) == kNone && Load16(data + 1220) == kMovingThing &&
        int8_t(Load8(TlsElement(ctx, kProps, Load32(data + 1236), 60) + 28)) >= 1)
    {
        const uint32_t isInDanger = frame.Address(0);
        Store8(isInDanger, 0);
        ctx.f1.f64 = Real(kZero);
        if (True(Call(ctx, base, actor_test_danger, actor, 0u, 0u, isInDanger, 0u, 0u, 0u)))
            jumps = Load8(isInDanger) != 0;
    }
    // Does the thing stick to the character or to its vehicle?
    if (!jumps && Load16(data + 1220) == kMovingThing)
        if (const uint32_t thing = Call(ctx, base, object_try_and_get_and_verify_type, Load32(data + 1228), kAnyKind); thing != 0)
        {
            const uint32_t holder = Outermost(ctx, Load32(thing + 16));
            jumps = holder == Load32(data + 20) || holder == Load32(data + 904);
        }
    if (!jumps)
        return kNone;
    const uint32_t action = BeginAction(frame.Address(16), h3::native::actions::kVehicleExit);
    Store8(action + 5, 1);
    Call(ctx, base, object_submit_action, Load32(data + 20), action);
    return kNone;
})

// Does a driver want to pick somebody up?
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(8253FE80, behavior_vehicle_pickup_wants, {
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, actor_find_passenger, ctx.r3.u32) != kNone ? 3 : 0;
})

// Does a driver go on waiting for somebody to get in? A player has to go on looking at the vehicle; an AI character has to be on its way
// to it.
//   In:  r3 the character; r4 the behavior's memory {.., +36 for whom it waits}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(8253FF48, behavior_vehicle_pickup_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr int32_t kOnItsWay = 3;
    const uint32_t data = Actor(ctx, ctx.r3.u32), who = Load32(ctx.r4.u32 + 36);
    if (who == kNone)
        return kStop;
    // {.., +364 its AI character, .., +380 its player}
    const uint32_t unit = Data(ctx, who);
    // A player: which vehicle do they look at?
    if (const uint32_t player = Load32(unit + 380); player != kNone)
        return Load32(TlsSlot(ctx, tls::kAiPlayerStates) + uint32_t(Short(data + 1420)) * kUserSize) == player ? kGoOn : kStop;
    if (Load32(unit + 364) == kNone)
        return kStop;
    // An AI character: is it on its way to this one, and not in it yet?
    const uint32_t other = Actor(ctx, Load32(unit + 364)), vehicle = Load32(data + 904);
    if (Short(other + 1376) < kOnItsWay || Load32(other + 1360) != vehicle)
        return kStop;
    return Load32(other + 904) != vehicle ? kGoOn : kStop;
})

// Lets all who are on the way to a vehicle join in something that is done together.
//   In:  r3 the character that begins it; r4 what they do {.., +144 the vehicle, .., +150 (2 bytes) for how many}
//   Out: r3 = how many have joined
// (name unconfirmed)
H3_REPLACE_INT(82541860, joint_add_others_of_vehicle, {
    constexpr uint32_t kMost = 64, kSeatSize = 12, kIsNotForAi = 1u << 11, kFar = 0x82022850;
    constexpr int32_t kOnItsWay = 3;
    const uint32_t actor = ctx.r3.u32, which = ctx.r4.u32, joint = TlsElement(ctx, tls::kJointStates, which, kJointSize), data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 864);
    uint32_t joined = 0;
    // Is it meant for more than one?
    if (Short(joint + 150) <= 1)
        return 0;
    // Go through all seats {the vehicle, +4 (2 bytes) which seat, +8 its settings}
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, Load32(joint + 144), seats, countAt, kMost, 0u);
    const int32_t count = Short(countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t seat = seats + uint32_t(i) * kSeatSize;
        // Who is on the way to this seat? Those join
        if ((Load32(Load32(seat + 8)) & kIsNotForAi) != 0)
            continue;
        const uint32_t other = Call(ctx, base, vehicle_seat_get_next_user, Load32(seat), uint32_t(Short(seat + 4)),
            uint32_t(Short(data + 32)));
        // Only another one who is on the way already, or sits in it
        if (other == kNone || other == actor || Short(Actor(ctx, other) + 1376) < kOnItsWay)
            continue;
        // However far away they are
        ctx.f1.f64 = Real(kFar);
        if (True(Call(ctx, base, joint_invite_actor, actor, other, which)))
            ++joined;
    }
    return joined;
})

// Each tick of a character that turns a vehicle over again, alone or with others: it goes to its place at the vehicle, waits until all are
// ready, and pushes.
//   In:  r3 the character; r4 its own data for this {.., +48 its place, .., +64 .., +68 (2 bytes) its number, +70 (2 bytes) bits}; r5 what
//        they do together {.., +126 (2 bytes) how many they are, +128 (byte) how far they are, .., +144 the vehicle, +148 (2 bytes) how
//        many are ready, .., +152 in which direction they push, +164 (2 bytes) the next number}
//   Out: r3 (bool) it goes on
// (name unconfirmed)
H3_REPLACE_INT(82541A68, joint_flip_vehicle_update, {
    enum Bits : uint32_t { kIsReady = 1, kIsAtPlace = 2, kHasPlace = 4, kIsNear = 8 };
    constexpr uint32_t kNoNumber = 0xFFFF, kAllThere = 1, kSlow = 0x8203385C, kNear = 0x82022DB8, kFacing = 0x8202215C;
    constexpr uint32_t kIsVehicle = 2;
    const uint32_t actor = ctx.r3.u32, own = ctx.r4.u32, joint = ctx.r5.u32, flip = joint + 144, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    if (Load32(flip) == kNone)
        return 0;
    // Everybody gets a number
    if (Load16(own + 68) == kNoNumber && Load8(joint + 128) == kAllThere)
    {
        Store16(own + 68, Load16(flip + 20));
        Store16(flip + 20, Load16(flip + 20) + 1);
    }
    if (Load16(own + 68) == kNoNumber)
        return 1;

    // Does the vehicle lie still?
    const uint32_t velocity = frame.Address(8);
    Call(ctx, base, object_get_velocities, Load32(flip), velocity, 0u);
    const bool isStill = Single(std::sqrt(Squares(Real(velocity + 8), Real(velocity + 4), Real(velocity)))) < Real(kSlow);
    if (isStill)
    {
        const auto Tell = [&](uint32_t isReady) { Call(ctx, base, flip_vehicle_set_ready, actor, isReady, own, flip); };
        if ((Load16(own + 70) & kHasPlace) == 0)
        {
            Store16(own + 70, Load16(own + 70) & ~kIsAtPlace);
            Tell(0);
        }
        else
        {
            if ((Load16(own + 70) & kIsAtPlace) == 0)
            {
                // Has it come to its place? It is enough to be near, when its way is over or it touches the vehicle
                const uint32_t known = Call(ctx, base, actor_find_prop_of_object, actor, Load32(flip), 0u, 0u);
                Call(ctx, base, ai_point_distance_squared, data + 920, own + 48);
                const double distance = Single(std::sqrt(ctx.f1.f64)), near = Real(kNear);
                if (known != kNone && Load8(TlsElement(ctx, kProps, known, 60) + 6) == kIsVehicle && distance < near)
                    Store16(own + 70, Load16(own + 70) | kIsAtPlace | kIsNear);
                if ((Load16(own + 70) & kIsAtPlace) == 0 && (Load16(own + 70) & kIsNear) != 0 && distance < near)
                {
                    Store16(own + 70, Load16(own + 70) | kIsAtPlace);
                    ClearGoal(ctx, base, actor);
                }
                if (Load16(Actor(ctx, actor) + 1828) == 2)
                    Store16(own + 70, Load16(own + 70) | kIsAtPlace | kIsNear);
            }
            // It is ready when it also looks where it has to push
            if ((Load16(own + 70) & kIsAtPlace) != 0)
            {
                const double rest = Single(Real(data + 948) * Real(flip + 16) + Single(Real(data + 944) * Real(flip + 12)));
                if (Single(Real(flip + 8) * Real(data + 940) + rest) > Real(kFacing))
                    Tell(1);
            }
        }
        // All are ready: push
        if (Load16(flip + 4) == Load16(joint + 126))
        {
            const uint32_t action = BeginAction(frame.Address(48), h3::native::actions::kVehicleFlip);
            Store32(action + 4, Load32(data + 20));
            Call(ctx, base, object_submit_action, Load32(flip), action);
        }
    }
    else
    {
        // No: it needs a new place later
        Call(ctx, base, flip_vehicle_set_ready, actor, 0u, own, flip);
        Store16(own + 70, Load16(own + 70) & ~(kIsAtPlace | kHasPlace));
    }

    // Go to its place; first find one
    if (Load8(data + 60) == 0 || !isStill || (Load16(own + 70) & kIsAtPlace) != 0)
        return 1;
    if (!True(Call(ctx, base, flip_vehicle_choose_side, actor, own, flip)))
        return 0;
    const uint32_t goesAround = frame.Address(0), sector = frame.Address(20), place = frame.Address(32), goal = frame.Address(112);
    Store8(goesAround, 0);
    Call(ctx, base, ai_point_get_world_position, own + 48, velocity);
    if (!True(Call(ctx, base, vehicle_find_way_place, actor, Load32(flip), velocity, place, sector, goesAround, 0u)))
        return 1;
    EmptyGoal(goal);
    Call(ctx, base, path_point_record_initialize, goal, place, sector);
    Store32(goal + 24, Load8(goesAround) == 0 ? Load32(flip) : kNone);
    const uint32_t hasWay = Call(ctx, base, actor_set_destination, actor, goal, 0u);
    if (!True(hasWay))
        Store8(Actor(ctx, actor) + 60, 0);
    return hasWay;
})

// Does a character go on with leaping onto the thing behind which its enemy hides? Once it is there it looks down at them.
//   In:  r3 the character; r4 the behavior's memory {.., +36 (byte) it has begun to leap, +37 (byte) it has leapt, .., +40 which thing}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(825427F0, behavior_leap_on_cover_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr uint32_t kFastest = 0x82058714, kGesture = 51, kNothing = 0xFFFF;
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor), thing = Load32(memory + 40);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (Load32(data + 1196) == kNone || thing == kNone || (Load32(data + 1208) != thing && Load8(memory + 37) == 0))
        return kStop;
    // Not onto something that moves
    const uint32_t vector = frame.Address(0);
    Call(ctx, base, object_get_velocities, thing, vector, 0u);
    if (Load8(memory + 36) == 0 && !(Squares(Real(vector + 8), Real(vector + 4), Real(vector)) < Real(kFastest)))
        return kStop;
    // In the air, or its body is still busy with something {.., +358 (2 bytes) where what its body does is {.., +32 (2 bytes)}}
    const uint32_t unit = Data(ctx, Load32(data + 20));
    if (Load8(unit + 154) != 0 || Load8(memory + 37) == 0)
        return kGoOn;
    const uint32_t body = unit + uint32_t(Short(unit + 358));
    if (Load32(body) != 0 || Load16(body + 32) == kNothing)
        return kGoOn;
    // It has landed: a gesture towards the enemy, and that was it
    const uint32_t enemy = Call(ctx, base, prop_reference_get_state, Load32(data + 1196));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(vector + i, Single(Real(enemy + 4 + i) - Real(data + 856 + i)));
    Call(ctx, base, actor_make_gesture, actor, kGesture, 0u, vector);
    return kStop;
})

// What does a character do that wants to leap onto the thing behind which its enemy hides? It goes there, and leaps.
//   In:  r3 the character; r4 the behavior's memory {.., +36 (byte) it has begun to leap, +37 (byte) it has leapt, .., +40 which thing,
//        +44 where in the map of ways it is, +48 the place}
//   Out: r3 (bool) it goes on
H3_REPLACE_INT(82542958, behavior_leap_on_cover_decide, {
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor), thing = Load32(memory + 40);
    GuestFrame frame(ctx, base, 144);
    // It must still be the same thing, unless it has leapt already
    if (thing == kNone)
        return 0;
    if (Load32(data + 1208) != thing && Load8(memory + 37) == 0)
        return 1;
    if (Load8(memory + 36) != 0)
    {
        // It leaps: is it still on the ground? Then ask its body whether it is on its way
        const uint32_t unit = Load32(data + 20);
        if (Load8(Data(ctx, unit) + 154) != 0)
            return 0;
        if (True(Call(ctx, base, unit_state_ask_at_28, unit)))
            Store8(memory + 37, 1);
        return 1;
    }
    // Go to the place from which it can leap
    const uint32_t goal = EmptyGoal(frame.Address(0));
    Call(ctx, base, path_point_record_initialize, goal, memory + 48, memory + 44);
    Store32(goal + 24, Load32(memory + 40));
    return True(Call(ctx, base, actor_set_destination, actor, goal, 0u)) ? 1 : 0;
})

// Does a character want to jump onto its enemy's vehicle, to throw the driver out?
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(82544090, behavior_vehicle_board_wants, {
    constexpr uint32_t kVehicleType = 1, kSeatFlag = 11;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), handle = Load32(data + 1196);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (handle == kNone || Load32(data + 904) != kNone || Load32(data + 20) == kNone)
        return 0;
    // How this kind of character does that {bits, +4 from how near, .., +12 up to which speed}. What isn't there is taken from the kind
    // that it is made from {.., +16 which that is, .., +324 how many, +328 where}
    uint32_t properties = 0;
    for (uint32_t kind = Load32(data + 92); kind != kNone && properties == 0;)
    {
        const uint32_t character = TagOf(kind);
        if (int32_t(Load32(character + 324)) > 0)
        {
            properties = Load32(character + 328);
            break;
        }
        kind = Load32(character + 16);
    }
    const uint32_t known = TlsElement(ctx, kProps, handle, 60), position = Call(ctx, base, prop_reference_position, known);
    const int32_t awareness = int8_t(Load8(known + 28));
    if (properties == 0 || awareness < 1 || awareness > 2)
        return 0;
    const uint32_t vehicle = Load32(position + 68), velocity = frame.Address(0);
    if (vehicle == kNone)
        return 0;
    if (True(Call(ctx, base, actor_has_weapon_that_shoots, actor)) && !(Real(known + 52) < Real(properties + 4)))
        return 0;
    // Is it slow enough?
    Call(ctx, base, object_get_velocities, vehicle, velocity, 0u);
    const double fastest = Real(properties + 12);
    if (!(Squares(Real(velocity + 8), Real(velocity + 4), Real(velocity)) < Single(fastest * fastest)))
        return 0;
    // Does the enemy sit in a vehicle, and not in a seat that protects them?
    const uint32_t enemy = Data(ctx, Load32(known + 16)), sitsIn = Load32(enemy + 16);
    if (sitsIn == kNone || Load8(ObjectEntry(ctx, sitsIn) + 3) != kVehicleType)
        return 0;
    if (True(Call(ctx, base, unit_seat_test_flag, sitsIn, Load16(enemy + 582), kSeatFlag)))
        return 0;
    // Is there a place where one can climb on?
    return True(Call(ctx, base, actor_choose_seat_to_board, actor, Load32(position + 68), 0u, 0u, 0u, 0u)) ? 3 : 0;
})
