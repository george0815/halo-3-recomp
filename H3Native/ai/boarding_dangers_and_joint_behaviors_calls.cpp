// Functions for the AI: how its characters jump onto vehicles, notice dangers, do things together, climb over walls and look around.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"
#include "types/way_links.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820AFED8, actor_movement_kind);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BD0C0, actor_find_free_direction);
H3_GAME_FUNCTION(820BF570, unit_get_overlay_animation_name);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7AA0, actor_get_pathfinding_settings);
H3_GAME_FUNCTION(820C84E0, actor_leave_isolated_ground);
H3_GAME_FUNCTION(820C8898, actor_get_morph_form);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820CD3D8, actor_get_path_settings);
H3_GAME_FUNCTION(820CD5F0, path_search_prepare);
H3_GAME_FUNCTION(820CD758, path_search_start);
H3_GAME_FUNCTION(820D1370, actor_object_delay_ticks);
H3_GAME_FUNCTION(820D1508, actor_choose_where_to_look);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820D9170, unit_choose_seat_side);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211AD78, actor_choose_position);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(821963B0, actor_get_direction_to_goal);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354FD8, object_animation_get_times);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82361D58, unit_get_animation_end);
H3_GAME_FUNCTION(824FF018, ai_bring_forward_to_unit);
H3_GAME_FUNCTION(82501738, actor_squad_has_low_rank_member);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(82515190, path_point_record_initialize);
H3_GAME_FUNCTION(82515218, destination_record_set_point);
H3_GAME_FUNCTION(825174E0, actor_jump_to_point);
H3_GAME_FUNCTION(8251A480, actor_get_seat_to_enter);
H3_GAME_FUNCTION(8251A9D8, actor_consider_vehicle_seat);
H3_GAME_FUNCTION(82528F90, actor_object_get_hoist_type);
H3_GAME_FUNCTION(82529100, climb_height_fits);
H3_GAME_FUNCTION(82529978, actor_find_vault_marker);
H3_GAME_FUNCTION(82529D40, actor_find_nearest_marker);
H3_GAME_FUNCTION(8253ECE8, vehicle_find_way_place);
H3_GAME_FUNCTION(82544260, behavior_vehicle_board_choose);
H3_GAME_FUNCTION(82546B70, isolation_go_to_friend);
H3_GAME_FUNCTION(82546E50, isolation_go_to_vehicle);
H3_GAME_FUNCTION(82547058, isolation_try_all_directions);
H3_GAME_FUNCTION(82548C30, actor_area_is_closer_to);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(825537B8, actor_find_prop_of);
H3_GAME_FUNCTION(82558478, actor_joint_behavior_can_continue);
H3_GAME_FUNCTION(825584F0, joint_ask_others);
H3_GAME_FUNCTION(82558808, joint_end);
H3_GAME_FUNCTION(82558E88, joint_order_others);
H3_GAME_FUNCTION(825592F0, ai_order_member_done);
H3_GAME_FUNCTION(825618E8, actor_has_firing_position_near);
H3_GAME_FUNCTION(82562D28, object_get_first_marked_entry);
H3_GAME_FUNCTION(82564570, target_note_possible_lines);
H3_GAME_FUNCTION(82565AE8, order_move_get_direction);
H3_GAME_FUNCTION(82567F30, actor_remember_obstacle);
H3_GAME_FUNCTION(82568C40, path_smooth_to);
H3_GAME_FUNCTION(82568ED0, actor_random_delay_ticks);
H3_GAME_FUNCTION(82570A10, clump_has_closer_actor);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::EmptyGoal;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace way_links = h3::native::way_links;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::ShiftBit;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    constexpr uint32_t kJointSize = 204;  // slot: things that several characters do together, see actor_join_joint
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

    // Does a character see or hear somebody whom it knows of {.., +28 (byte) how well: 1 and 2 it does, 3 and more it has lost them}?
    bool IsNoticed(uint32_t known)
    {
        const int32_t awareness = int8_t(Load8(known + 28));
        return awareness >= 1 && awareness <= 2;
    }

    // How this kind of character jumps onto vehicles {bits, +4 from how near, +8 until how far, +12 up to which speed, +16 every how many
    // seconds it hits the vehicle}. What isn't there is taken from the kind that it is made from {.., +16 which that is, .., +324 how
    // many, +328 where}
    uint32_t BoardingProperties(uint32_t data)
    {
        for (uint32_t kind = Load32(data + 92); kind != kNone;)
        {
            const uint32_t character = TagOf(kind);
            if (int32_t(Load32(character + 324)) > 0)
                return Load32(character + 328);
            kind = Load32(character + 16);
        }
        return 0;
    }

    // What a joint behavior is like, by its number: things that several characters do together {.., +76 a function that begins it, +80 one
    // that ends it, .., +88 one that decides what next, +92 one for each tick, +96 one that finds others, +100 who may join, +104 (2
    // bytes) and +106 (2 bytes) how many at least and at most, +108 how many seconds they wait for each other}
    uint32_t JointDescription(uint32_t member) { return Load32(kBehaviorTable + uint32_t(Short(member)) * 12); }

    // Lets a character look at something, by this kind of look
    void LookInDirection(uint32_t data, uint32_t direction)
    {
        constexpr uint32_t kStrongly = 4, kADirection = 5;
        Store16(data + 1512, kStrongly);
        Store32(data + 1516, kADirection);
        Copy(data + 1520, direction, 12);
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

// Does a character go on with jumping onto its enemy's vehicle? As long as the enemy sits in the same seat and it isn't too fast.
//   In:  r3 the character; r4 the behavior's memory {.., +36 what it knows of the one in the seat, +40 the vehicle, +44 the part of it,
//        .., +54 (2 bytes) the seat, +56 (byte) it is on the vehicle}
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(82544550, behavior_vehicle_board_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    constexpr uint32_t kFaster = 0x8202B128;  // 1.2
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t properties = BoardingProperties(data);
    const uint32_t enemy = Load32(data + 1196), vehicle = Load32(memory + 40), sitting = Load32(memory + 36);
    if (enemy == kNone || vehicle == kNone || sitting == kNone || properties == 0)
        return kStop;
    if (Load8(memory + 56) != 0 && Load32(data + 904) == kNone)
        return kStop;
    const uint32_t enemyPosition = Call(ctx, base, prop_reference_position, TlsElement(ctx, kProps, enemy, 60));
    const uint32_t known = TlsElement(ctx, kProps, sitting, 60), unit = Data(ctx, Load32(known + 16));
    const uint32_t position = Call(ctx, base, prop_reference_position, known), facts = Facts(ctx, known);
    // It has to see them, or to have seen them for some ticks
    if (!IsNoticed(known) && (facts == 0 || Short(facts + 2) < 6))
        return kStop;
    if (True(Call(ctx, base, actor_has_weapon_that_shoots, actor)) && Real(known + 52) > Real(properties + 8))
        return kStop;
    // Are both still in that vehicle, and the one in the same seat?
    if (Load32(position + 68) != vehicle || Load32(unit + 16) != Load32(memory + 44) || Load16(unit + 582) != Load16(memory + 54) ||
        Load32(enemyPosition + 68) != vehicle)
        return kStop;
    // It may be a little faster now than when the character began
    const uint32_t velocity = frame.Address(0);
    Call(ctx, base, object_get_velocities, vehicle, velocity, 0u);
    const double speed = Squares(Real(velocity), Real(velocity + 4), Real(velocity + 8));
    const double fastest = Single(Real(properties + 12) * Real(kFaster));
    return speed > Single(fastest * fastest) ? kStop : kGoOn;
})

// What does a character do that wants to jump onto its enemy's vehicle? It runs there, climbs on, and hits the vehicle again and again.
//   In:  r3 the character; r4 the behavior's memory {.., +36 what it knows of the enemy, +40 the vehicle, +44 the part of it, .., +48 when
//        it last hit, +52 (2 bytes) the seat where it climbs on, .., +56 (byte) it is on the vehicle, +57 (byte) it has begun, +58 (byte)
//        it flies, +59 (byte) it is near, +60 in which direction it climbs on, +72 (2 bytes) how often it has found no way}
//   Out: r3 (bool) it goes on
H3_REPLACE_INT(82544770, behavior_vehicle_board_decide, {
    namespace actions = h3::native::actions;
    constexpr uint32_t kUsualSeconds = 0x82022850, kEntering = 84, kUnreachable = 16;
    constexpr int32_t kMostTries = 3, kMostPathTries = 32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 384);
    const uint32_t body = Load32(data + 20), unit = Data(ctx, body);

    if (Load32(unit + 16) == Load32(memory + 44) && Load16(unit + 582) == Load16(memory + 52))
    {
        // It is on the vehicle. Which animation does its body play there? (the numbers are names)
        const uint32_t animation = frame.Address(0), second = frame.Address(16);
        if (!True(Call(ctx, base, object_get_attachment_pair, body, second, animation)))
            return 0;
        if (Load32(animation) == kEntering)
            return 1;
        const uint32_t properties = BoardingProperties(data);
        const double seconds = properties != 0 && Real(properties + 16) > Real(kZero) ? Real(properties + 16) : Real(kUsualSeconds);
        const uint32_t name = Load32(animation);
        Store8(memory + 56, 1);
        if (name != names::kIdle)
            return 1;
        if (Load8(memory + 57) == 0)
        {
            Call(ctx, base, unit_begin_plain_task, body, uint32_t(actions::kVehicleBoard));
            Store8(memory + 57, 1);
            return 1;
        }
        // That has taken long enough: it doesn't work
        const uint32_t time = TlsSlot(ctx, kGameTime);
        if (const uint32_t last = Load32(memory + 48); last != kNone)
        {
            if (int32_t(Load32(time + 12) - last) > ppc::Fctiwz(Single(TicksPerSecond(ctx) * seconds + Real(kHalf))))
                return 0;
        }
        const uint32_t action = BeginAction(frame.Address(144), actions::kMeleeAi);
        if (!True(Call(ctx, base, object_submit_action, body, action)))
            return 0;
        if (Load32(memory + 48) == kNone)
            Store32(memory + 48, Load32(time + 12));
        return 1;
    }

    uint32_t goesOn = 1;
    if (Load32(data + 904) != kNone)
        return 1;
    // Choose the best side of the vehicle
    if (Load8(data + 60) != 0)
    {
        goesOn = Call(ctx, base, behavior_vehicle_board_choose, actor, memory);
        if (!True(goesOn))
            return goesOn;
    }
    // {vehicle, +4 seat, +8 where one gets in, +20 which way that is, .., +40 (byte) is very near, +41 (byte) looks at it, ..}
    const uint32_t seat = frame.Address(32);
    if (!True(Call(ctx, base, actor_consider_vehicle_seat, actor, Load32(memory + 44), Load16(memory + 52), Load8(memory + 58), seat)))
        return goesOn;
    if (Load8(seat + 40) != 0 && Load8(seat + 41) != 0)
    {
        // It is there: climb on
        const uint32_t action = BeginAction(frame.Address(80), actions::kVehicleEnter);
        Store32(action + 4, Load32(memory + 44));
        Store16(action + 8, Load16(memory + 52));
        return True(Call(ctx, base, object_submit_action, Load32(data + 20), action)) ? goesOn : 0;
    }

    const uint32_t place = seat + 8;
    if (Load8(data + 60) != 0)
    {
        // Go there. One that flies doesn't need ground
        const uint32_t way = frame.Address(16), sector = frame.Address(0), goesAround = frame.Address(4), goal = frame.Address(208);
        const uint32_t flies = Load8(memory + 58);
        bool hasWay = false;
        if (True(Call(ctx, base, vehicle_find_way_place, actor, Load32(memory + 44), place, way, sector, goesAround, flies)))
        {
            EmptyGoal(goal);
            if (Load8(memory + 58) == 0)
                Call(ctx, base, path_point_record_initialize, goal, way, sector);
            else
                Call(ctx, base, destination_record_set_point, goal, way);
            Store32(goal + 24, Load8(goesAround) == 0 ? Load32(memory + 40) : kNone);
            hasWay = True(Call(ctx, base, actor_set_destination, actor, goal, 0u));
            if (hasWay)
                Store32(data + 1720, Load32(data + 1720) & 0xEFFFFFFF);
        }
        if (!hasWay)
        {
            const int32_t tries = int16_t(Load16(memory + 72) + 1);
            Store16(memory + 72, uint32_t(tries));
            if (Load8(data + 825) != 0 || Short(data + 2012) >= kMostPathTries)
                goesOn = 0;
            if (tries > kMostTries)
            {
                // Remember that this enemy can't be reached
                if (const uint32_t enemy = Load32(memory + 36); enemy != kNone)
                {
                    const uint32_t known = TlsElement(ctx, kProps, enemy, 60);
                    Store8(known + 31, Load8(known + 31) | kUnreachable);
                }
                goesOn = 0;
            }
        }
    }

    // Is it almost there, whatever the height? Then it turns the way in which it will climb on
    const double x = Single(Real(place) - Real(data + 856)), y = Single(Real(place + 4) - Real(data + 860));
    const bool isNear = Single(std::sqrt(Single(x * x + Single(y * y)))) < Real(kOne);
    Store8(memory + 59, isNear ? 1 : 0);
    if (isNear)
        Copy(memory + 60, seat + 20, 12);
    return goesOn;
})

// Does a character want to creep up to its enemy? Only if its body can hide {.., +372 bits}.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(82545D28, behavior_stalk_wants, {
    constexpr uint32_t kCanHide = 8;
    const uint32_t body = Load32(Actor(ctx, ctx.r3.u32) + 20);
    return body != kNone && (Load32(Data(ctx, body) + 372) & kCanHide) != 0 ? 3 : 0;
})

// Does a character want to go around its enemy? Only if that is allowed, and it knows them for some ticks.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(825462F8, behavior_flank_wants, {
    constexpr uint32_t kMayNotFlank = 0x20000;
    const uint32_t data = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    if ((Load32(data + 816) & kMayNotFlank) != 0 || int16_t(Call(ctx, base, actor_target_memory_get, data)) < 6)
        return 0;
    return Real(data + 1008) > Real(kZero) ? 3 : 0;
})

// What does a character do that stands where no way leads on? It tries one thing after the other: a place that it can still reach, the
// seat of its vehicle, jumping down, going straight on, and in the end just a jump.
//   In:  r3 the character; r4 the behavior's memory {.., +36 bits for what it has tried, +40 an angle, +44 (2 bytes) how often it has
//        tried it all, +46 (byte) it has found a place}
//   Out: r3 = 1
H3_REPLACE_INT(82547450, behavior_cure_isolation_decide, {
    namespace actions = h3::native::actions;
    enum Tried : uint32_t { kPlaces = 1, kSeat = 2, kEdges = 4, kFree = 8, kGround = 16, kClimbsIn = 32 };
    constexpr uint32_t kOnItsWay = 3, kIsIsolated = 32, kQuerySize = 5924, kWants = 4;
    constexpr uint32_t kLongest = 0x82032900, kLeavesGround = 0x4000, kUp = 0x8203AAE4;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, memory = ctx.r4.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 6368);

    // It is on its way to a vehicle: perhaps it is near enough to climb in
    const uint32_t seat = frame.Address(112);
    uint32_t hasSeat = 0;
    if (Load32(data + 904) == kNone && Load32(data + 1360) != kNone && Load16(data + 1376) == kOnItsWay)
    {
        hasSeat = Call(ctx, base, actor_get_seat_to_enter, actor, seat);
        if (True(hasSeat) && Load8(seat + 40) != 0)
        {
            if (Load8(seat + 41) == 0)
            {
                // It has to turn first
                ctx.f1.f64 = Real(seat + 24);
                ctx.f2.f64 = Real(seat + 20);
                Call(ctx, base, game_atan2);
                StoreFloat(memory + 40, Single(ctx.f1.f64));
            }
            else
            {
                const uint32_t action = BeginAction(frame.Address(160), actions::kVehicleEnter);
                Store32(action + 4, Load32(data + 1364));
                Store16(action + 8, Load16(data + 1374));
                Call(ctx, base, object_submit_action, Load32(data + 20), action);
            }
            Store32(memory + 36, Load32(memory + 36) | kClimbsIn);
            Store32(data + 1720, Load32(data + 1720) & ~kIsIsolated);
            return 1;
        }
    }
    // Nothing to do any more, or it sits in a vehicle
    if ((Load32(data + 1720) & kIsIsolated) != 0 || Load8(data + 896) != 0)
        return 1;
    // A flood creature may change its form, for example into one that can climb
    if (Call(ctx, base, actor_get_morph_form, actor) == 0 && !True(Call(ctx, base, unit_has_active_stimulus, Load32(data + 20))))
        Call(ctx, base, actor_change_form, actor, 2u, 0u, 0u);
    // It isn't climbing in; and does it stand on ground that the ways know?
    Store32(memory + 36, Load32(memory + 36) & ~kClimbsIn);
    if (Load8(data + 60) == 0)
        return 1;

    // Is there any good place that it can reach?
    const uint32_t bufferAt = frame.Address(24), noneAt = frame.Address(0), sectorAt = frame.Address(32), query = frame.Address(336);
    Store32(sectorAt, kNone);
    Store16(data + 2054, 1);
    uint32_t buffer = Call(ctx, base, shared_buffer_take);
    Store8(noneAt, 0);
    Store32(bufferAt, buffer);
    for (uint32_t at = 0; at < kQuerySize; at += 4)
        Store32(query + at, 0);
    Store16(query, kWants);
    Store8(query + 21, 1);
    Store8(query + 92, 1);
    Call(ctx, base, actor_choose_position, actor, query, 0u, sectorAt, buffer, noneAt);
    // There is one: done
    if (Load16(data + 2054) == 0)
        Store8(memory + 46, 1);
    Call(ctx, base, shared_buffer_release, bufferAt);
    if (Load8(memory + 46) != 0)
        return 1;

    // No. Look how far it gets from here at all
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
    const double rounds = Single(double(std::min(Short(memory + 44), 5)));
    const uint32_t settings = frame.Address(224), problem = frame.Address(256);
    Call(ctx, base, actor_update_own_location, actor);
    Call(ctx, base, actor_get_pathfinding_settings, actor, settings);
    Call(ctx, base, actor_get_path_settings, actor, problem);
    Store8(problem + 70, 1);
    // Not farther than 20 units
    StoreFloat(problem + 60, Real(kLongest));
    buffer = Call(ctx, base, shared_buffer_take);
    Store32(bufferAt, buffer);
    Call(ctx, base, path_search_prepare, problem, buffer, 0u, 0u, settings, 0u);
    const uint32_t search = True(Call(ctx, base, path_search_start, buffer)) ? buffer : 0;

    // Then one thing after the other, each only once in a round; the first that works is enough
    bool works = false;
    const auto HasTried = [&](uint32_t which) { return works || (Load32(memory + 36) & which) != 0; };
    const auto Note = [&](uint32_t which, uint32_t result) {
        works = True(result);
        Store32(memory + 36, Load32(memory + 36) | which);
    };
    if ((Load32(memory + 36) & kPlaces) == 0)
    {
        ctx.f1.f64 = rounds;
        Note(kPlaces, Call(ctx, base, isolation_go_to_friend, actor, search));
    }
    if (True(hasSeat) && !HasTried(kSeat))
        Note(kSeat, Call(ctx, base, isolation_go_to_vehicle, actor, seat, memory, search));
    // Jump down somewhere
    if (!HasTried(kEdges))
    {
        ctx.f1.f64 = rounds;
        Note(kEdges, Call(ctx, base, isolation_try_all_directions, actor, search));
    }
    // Straight on, for those that may leave the ground of the ways
    if (!works && movement != 0 && (Load32(movement) & kLeavesGround) != 0 && !HasTried(kGround))
    {
        ctx.f1.f64 = rounds;
        Note(kGround, Call(ctx, base, actor_leave_isolated_ground, actor, search));
    }
    // And in the end just a jump forward
    if (!HasTried(kFree))
    {
        ctx.f2.f64 = Real(kOne);
        ctx.f1.f64 = Real(kZero);
        Note(kFree, Call(ctx, base, ai_bring_forward_to_unit, Load32(data + 20), 1u));
    }
    if (!works)
    {
        // Nothing has worked: begin again. One that hangs on a wall leaps off it {.., +108 which way is up for it, .., +358 (2 bytes)
        // where the state of its body is}
        Store32(memory + 36, 0);
        Store16(memory + 44, Load16(memory + 44) + 1);
        const uint32_t unit = Data(ctx, Load32(data + 20));
        if (Load32(unit + uint32_t(Short(unit + 358))) == h3::native::motor_states::kClimb)
        {
            const uint32_t place = frame.Address(8), action = BeginAction(frame.Address(48), actions::kLeapAnticipation);
            Call(ctx, base, object_get_origin, Load32(data + 20), place);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(place + i, Single(Real(unit + 108 + i) + Real(place + i)));
            Copy(action + 16, kUp, 12);
            Copy(action + 4, place, 12);
            Call(ctx, base, object_submit_action, Load32(data + 20), action);
        }
    }
    Call(ctx, base, shared_buffer_release, bufferAt);
    return 1;
})

// Does a character want to guard the edge of its squad's area? If its enemy is far enough away, and it can't get to them.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(82548DF8, behavior_perimeter_wants, {
    constexpr uint32_t kFar = 0x8202A1A4, kThree = 0x820242D4, kReach = 0x82024264, kTwo = 0x820242D8, kMissing = 0xFFFF;  // 4; 3; 5; 2
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 64);
    if (True(Call(ctx, base, actor_squad_has_low_rank_member, actor)))
        return 0;
    if (True(Call(ctx, base, prop_is_attached, Load32(data + 1196))))
        return 3;
    if (Load8(data + 60) == 0)
        return 0;
    const uint32_t known = TlsElement(ctx, kProps, Load32(data + 1196), 60), position = Call(ctx, base, prop_reference_position, known);
    const uint32_t facts = Facts(ctx, known);
    // Is the enemy somewhere on the map of ways, and known for more than seven ticks?
    if (facts == 0 || (Load16(position + 72) == kMissing && Load16(position + 74) == kMissing) || Short(facts + 2) <= 7)
        return 0;
    // From how near it would rather attack. Those that follow a script are three times as careful
    const uint32_t charge = Call(ctx, base, actor_get_charge_properties, actor);
    const double zero = Real(kZero), three = Real(kThree);
    const bool isCareful = Load8(data + 834) != 0;
    double nearest = charge != 0 && Real(charge + 104) > zero ? Real(charge + 104) : Real(kFar);
    if (isCareful)
        nearest = Single(nearest * three);
    if (Real(known + 52) < nearest)
        return 0;
    double reach = charge != 0 && Real(charge + 100) > zero ? Real(charge + 100) : Real(kReach);
    if (isCareful)
        reach = Single(reach * three);
    ctx.f1.f64 = reach;
    if (True(Call(ctx, base, actor_has_firing_position_near, actor, position + 76, Load32(position + 72))))
        return 0;
    ctx.f1.f64 = Real(kTwo);
    return True(Call(ctx, base, actor_area_is_closer_to, actor, position + 4)) ? 0 : 3;
})

// Asks others to join in something that a character wants to do together with them.
//   In:  r3 the character; r4 its own data for this {(2 bytes) which joint behavior, ..}; r5 the joint behavior's state (its number in the
//        table); r6 whom it asks: 1 those that r9 finds, 2 all in its clump; r7 (2 bytes) how many there have to be, with itself; r9 the
//        function that finds them; f1 how many seconds it waits for them, or less than zero: forever
//   Out: r3 (bool) somebody was asked
// (name unconfirmed)
H3_REPLACE_INT(825584F0, joint_ask_others, {
    enum Whom : uint32_t { kFound = 1, kClump = 2 };
    constexpr uint32_t kOrders = 10, kNoOrder = 0xFFFF;
    const uint32_t actor = ctx.r3.u32, member = ctx.r4.u32, handle = ctx.r5.u32, whom = ctx.r6.u32, least = ctx.r7.u32, find = ctx.r9.u32;
    const double seconds = ctx.f1.f64;
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, handle, kJointSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const bool isForever = seconds < Real(kZero);
    int32_t ticks = 0;
    if (!isForever)
        ticks = std::max(ppc::Fctiwz(Single(TicksPerSecond(ctx) * seconds + Real(kHalf))), 2);

    // The question {(2 bytes) which joint behavior, +2 (2 bytes) 0, +4 whom, +8 its state, +12 until when}
    const uint32_t order = frame.Address(0);
    Store32(order + 8, handle);
    Store16(order, Load16(member));
    Store32(order + 12, isForever ? kNone : Load32(TlsSlot(ctx, kGameTime) + 12) + uint32_t(ticks));
    Store32(order + 4, whom);
    Store32(joint + 132, whom);
    Store16(joint + 140, uint32_t(ticks));
    Store16(order + 2, 0);

    // Ask those that the function finds. With itself, are they enough?
    if (whom == kFound)
    {
        const int32_t count = int16_t(CallIndirect(ctx, base, find, actor, handle, member)) + 1;
        if (count < int16_t(least))
            return 0;
        Call(ctx, base, joint_order_others, actor, order);
        return 1;
    }
    const uint32_t clump = Load32(Actor(ctx, actor) + 108);
    if (whom != kClump || clump == kNone)
        return 0;
    // Leave it for the clump: it has ten places for such questions
    const uint32_t orders = TlsElement(ctx, kActorSquads, clump, 264) + 104;
    for (uint32_t i = 0; i < kOrders; ++i)
    {
        const uint32_t place = orders + i * 16;
        if (Load16(place) != kNoOrder && Load32(place + 8) != kNone)
            continue;
        Copy(place, order, 16);
        break;
    }
    // Now the joint behavior waits for answers from this clump
    Store8(joint + 128, 1);
    Store32(joint + 136, Load32(Actor(ctx, actor) + 108));
    return 1;
})

// Lets a character begin something that it does together with others, or join in.
//   In:  r3 the character; r4 its own data for this {(2 bytes) which joint behavior, .., +40 (2 bytes) how far they are, .., +44 (byte) it
//        is the first and has to ask others}
//   Out: r3 (bool) it has begun
// (name unconfirmed)
H3_REPLACE_INT(82558718, joint_begin, {
    const uint32_t actor = ctx.r3.u32, member = ctx.r4.u32, description = JointDescription(member);
    GuestFrame frame(ctx, base, 48);
    // Each joint behavior has its own function to begin with
    const uint32_t begin = Load32(description + 76);
    if (begin == 0)
        return 0;
    const uint32_t handle = CallIndirect(ctx, base, begin, actor, member);
    if (handle == kNone)
        return 0;
    // It is the first: ask the others
    if (Load8(member + 44) != 0)
    {
        ctx.f1.f64 = Real(description + 108);
        const uint32_t isAsked = Call(ctx, base, joint_ask_others, actor, member, handle, Load32(description + 100),
            uint32_t(Load16(description + 104)), 0u, Load32(description + 96));
        if (!True(isAsked))
        {
            // Nobody to ask: it's over again
            Call(ctx, base, joint_end, actor, member);
            return isAsked;
        }
        // It joins in: go on where the others are
        Store16(member + 40, uint32_t(int32_t(int8_t(Load8(TlsElement(ctx, tls::kJointStates, handle, kJointSize) + 128)))));
        return isAsked;
    }
    Store16(member + 40, uint32_t(int32_t(int8_t(Load8(TlsElement(ctx, tls::kJointStates, handle, kJointSize) + 128)))));
    return 1;
})

// A character stops with what it does together with others.
//   In:  r3 the character; r4 its own data for this {(2 bytes) which joint behavior, .., +36 the state that they share}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82558808, joint_end, {
    const uint32_t actor = ctx.r3.u32, member = ctx.r4.u32, joint = TlsElement(ctx, tls::kJointStates, Load32(member + 36), kJointSize);
    GuestFrame frame(ctx, base, 32);
    if (joint == 0)
        return ctx.r3.u32;
    if (const uint32_t end = Load32(JointDescription(member) + 80); end != 0)
        CallIndirect(ctx, base, end, actor, member, joint);
    return Call(ctx, base, ai_order_member_done, actor, member);
})

// Does a character go on with what it does together with others?
//   In:  r3 the character; r4 its own data for this
//   Out: r3 (bool) it does
// (name unconfirmed)
H3_REPLACE_INT(825588A8, joint_check, {
    const uint32_t actor = ctx.r3.u32, member = ctx.r4.u32, description = JointDescription(member), handle = Load32(member + 36);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, handle, kJointSize);
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, actor_joint_behavior_can_continue, actor, member, handle))) return 0;
    const uint32_t check = Load32(description + 88);
    return check != 0 ? CallIndirect(ctx, base, check, actor, member, joint) : 1;
})

// Each tick of something that a character does together with others.
//   In:  r3 the character; r4 its own data for this
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82558950, joint_update, {
    const uint32_t member = ctx.r4.u32, update = Load32(JointDescription(member) + 92);
    if (update == 0)
        return ctx.r3.u32;
    return CallIndirect(ctx, base, update, ctx.r3.u32, member, TlsElement(ctx, tls::kJointStates, Load32(member + 36), kJointSize));
})

// What does a character do next in a behavior that it shares with others?
//   In:  r3 the character; r4 (2 bytes) how deep this behavior is in the others; r5 where to put a request to the behavior below
//   Out: r3 = what it does, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82558B38, joint_decide, {
    constexpr uint32_t kDepths = 314;
    const uint32_t actor = ctx.r3.u32, depth = ctx.r4.u32, request = ctx.r5.u32, data = Actor(ctx, actor);
    const int32_t level = int16_t(depth);
    // What it remembers about the behavior at this depth
    const uint32_t member = level >= 0 && level < 8 ? data + uint32_t(Short(data + (uint32_t(level) + kDepths) * 2)) + 116 : 0;
    GuestFrame frame(ctx, base, 64);
    const uint32_t description = JointDescription(member);
    // Are there still enough others?
    if (!True(Call(ctx, base, actor_joint_behavior_can_continue, actor, member, Load32(member + 36))))
        return kNone;
    // The joint behavior's own function decides
    return CallIndirect(ctx, base, Load32(description + 88), actor, depth, request, TlsElement(ctx, tls::kJointStates, Load32(member + 36),
        kJointSize));
})

// One of the rules by which the AI rates the places where a character could stand: by the kind of cover that a place has.
//   In:  r4 the search {.., +1920 how many points a place could get, .., +1984 and +1986 (bytes) this rule counts}; r5 the place {.., +8
//        (2 bytes) its kind, .., +76 (byte) it is possible, .., +88 its points}, or 0 to only count the points
//   Out: r3 (bool) the place is still possible
// (name unconfirmed)
H3_REPLACE_INT(82561330, position_rate_by_kind, {
    constexpr uint32_t kBest = 0x820397E4, kGood = 0x820242D4;
    const uint32_t search = ctx.r4.u32, place = ctx.r5.u32;
    if (Load8(search + 1984) != 0 && Load8(search + 1986) != 0)
    {
        // Only how many points there could be
        if (place == 0)
        {
            StoreFloat(search + 1920, Single(Real(search + 1920) + Real(kBest)));
            return 1;
        }
        // Two kinds of cover are the best, one is good, all others give nothing
        const uint32_t kind = Load16(place + 8);
        const double points = kind == 2 || kind == 4 ? Real(kBest) : kind == 3 ? Real(kGood) : Real(kZero);
        StoreFloat(place + 88, Single(points + Real(place + 88)));
    }
    return place != 0 ? Load8(place + 76) : 1;
})

// Brings up to date what a character knows about the danger that it has noticed: a blow, a thing that burns down, a grenade or a vehicle.
//   In:  r3 the character {.., +1220 (2 bytes) which kind, +1222 (2 bytes) .., +1224 and +1225 (bytes) what it could do, .., +1227 (byte)
//        it hits this one for sure, +1228 the object, .., +1236 what it knows about it, +1240 how far it reaches, +1244 where it is, +1256
//        how it moves, +1268 where it will be, +1280 how far away, +1284 (squared) and +1288 how far from its way, +1292 the middle of its
//        way, +1304 (2 bytes) in how many ticks}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82563240, actor_update_danger, {
    enum DangerKind : int32_t { kNoDanger = 0, kBlow = 1, kBurning = 2, kProjectile = 3, kVehicle = 4 };
    enum ObjectType : uint32_t { kVehicleType = 1, kProjectileType = 5 };
    constexpr uint32_t kAnyKind = 0xFFFFFFFF, kSeconds = 0x82026484, kSlow = 0x82058814, kReach = 0x82022850;
    constexpr uint32_t kStrikesDown = 80, kStrikes = 10;  // names of animations
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 192);
    if (Short(data + 1220) <= kNoDanger)
        return ctx.r3.u32;
    const uint32_t handle = Load32(data + 1228), thing = Call(ctx, base, object_try_and_get_and_verify_type, handle, kAnyKind);
    if (thing == 0)
    {
        Store16(data + 1220, kNoDanger);
        return ctx.r3.u32;
    }

    const uint32_t place = data + 1244, velocity = data + 1256, ahead = data + 1268, middle = data + 1292, own = frame.Address(32);
    Call(ctx, base, object_get_origin, handle, place);
    Call(ctx, base, object_get_velocities, Load32(data + 1228), velocity, 0u);
    const auto DistanceSquared = [](uint32_t from, uint32_t to) {
        const double y = Single(Real(from + 4) - Real(to + 4)), z = Single(Real(from + 8) - Real(to + 8));
        return Squares(y, z, Single(Real(from) - Real(to)));
    };
    // How far is it away now {.., +12 where the character is, ..}?
    if (True(Call(ctx, base, actor_damage_or_copy, actor, place, own)))
    {
        StoreFloat(data + 1280, Single(std::sqrt(DistanceSquared(place, own + 12))));
        StoreFloat(data + 1284, DistanceSquared(middle, own + 12));
    }
    // Where will it be, and where is the middle of its way until then? A circle around that contains all of it
    const double half = Real(kHalf);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(ahead + i, Single(Real(velocity + i) * Real(kSeconds) + Real(place + i)));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(middle + i, Single(Single(Real(place + i) + Real(ahead + i)) * half));
    StoreFloat(data + 1288, Single(Real(data + 1240) + Single(std::sqrt(DistanceSquared(place, middle)))));

    // Does the character see it?
    const uint32_t known = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kProps), Load32(data + 1236));
    bool isNoticed = known != 0 && IsNoticed(known);
    bool hitsForSure = false;
    const uint32_t scratch = frame.Address(0);
    switch (Short(data + 1220))
    {
    case kBlow: {
        // Somebody strikes. Is the animation for it still playing {.., +336 (2 bytes) where the state of its animations is {.., +128 (2
        // bytes) bits, .., +144 the name}}? It comes when that ends
        const uint32_t who = Load32(data + 1228), unit = Data(ctx, who), animations = unit + uint32_t(Short(unit + 336));
        const bool strikesDown = (Load16(animations + 128) >> 6 & 1) != 0 && Load32(animations + 144) == kStrikesDown;
        if (!strikesDown && Call(ctx, base, unit_get_overlay_animation_name, who) != kStrikes)
        {
            Store16(data + 1220, kNoDanger);
            break;
        }
        Call(ctx, base, object_animation_get_times, who, scratch);
        const double rest = Single(Real(scratch) - ctx.f1.f64);
        Store16(data + 1304, ToWhole(Single(TicksPerSecond(ctx) * rest + half)));
        break;
    }
    case kBurning:
        hitsForSure = (Load32(thing + 352) >> 3 & 1) != 0;
        break;
    case kProjectile: {
        // A grenade that sticks to the character hits for sure
        uint32_t ticks = 0xFFFF;
        if (const uint32_t body = Load32(data + 20); body != kNone && Load32(thing + 16) == body)
            hitsForSure = true;
        ctx.r3.u64 = Load32(data + 1228);  // a leftover that the original gives back
        const uint32_t type = Load8(ObjectEntry(ctx, Load32(data + 1228)) + 3);
        if (type == kVehicleType)
        {
            // Something that is about to explode
            Store16(scratch, ticks);
            if (!True(Call(ctx, base, object_get_first_marked_entry, Load32(data + 1228), scratch)))
                Store16(data + 1220, kNoDanger);
            ticks = Load16(scratch);
        }
        else if (type == kProjectileType)
        {
            // {.., +412 how much of its fuse is gone, 0 to 1, +416 how much of that goes in each tick}
            const double gone = Real(thing + 412), perTick = Real(thing + 416), zero = Real(kZero);
            if (gone > zero && perTick > zero)
                ticks = ToWhole(Single(Single(Single(Real(kOne) - gone) / perTick) + half));
        }
        Store16(data + 1304, ticks);
        break;
    }
    case kVehicle: {
        // It must be fast enough, and near {the vehicle's definition: .., +4 its size}
        const uint32_t vector = frame.Address(8), definition = TagOf(Load32(thing));
        Call(ctx, base, object_get_velocities, Load32(data + 1228), vector, 0u);
        if (Squares(Real(vector + 8), Real(vector + 4), Real(vector)) < Real(kSlow) ||
            Real(data + 1280) > Single(Real(definition + 4) + Real(kReach)))
        {
            Store16(data + 1220, kNoDanger);
            break;
        }
        // To see its driver is enough
        if (!isNoticed && Load32(thing + 664) != kNone)
            if (const uint32_t driver = Call(ctx, base, actor_find_prop_of, actor, Load32(thing + 664)); driver != kNone)
                isNoticed = IsNoticed(TlsElement(ctx, kProps, driver, 60));
        break;
    }
    }

    // It hasn't seen the thing, but others may have, or it hits for sure: now it knows. (The original also has a part here that can never
    // be reached: it looks at the enemy's driver when it is noticed and not noticed.)
    if (!isNoticed && Load32(data + 1236) != kNone && (Load16(data + 1222) != 0 || hitsForSure))
        Call(ctx, base, actor_learn_about_object, actor, Load32(data + 1228), 0u, kNone, 0u, Load32(data + 1236), kNone, kNone);
    Store8(data + 1227, hitsForSure ? 1 : 0);
    if (hitsForSure)
    {
        // Neither diving away nor curling up helps
        Store8(data + 1224, 0);
        Store8(data + 1225, 0);
    }
    return ctx.r3.u32;
})

// How much does a character notice of somebody in a tick? By what that one is, and by how well the character sees or hears them.
//   In:  r3 the character; r4 whom, as it knows them; r5 (2 bytes) how well, 0 to 3
//   Out: f1 = 0 nothing, to 1 everything at once
// (name unconfirmed)
H3_REPLACE_FLOAT(825642A8, actor_get_noticing_speed, {
    enum Speed : uint32_t { kNever = 0, kHalfAsFast = 1, kUsual = 2, kTwiceAsFast = 3, kAtOnce = 4 };
    enum KnownKind : int32_t { kPlayerOrAi = 1, kThing = 3, kSound5 = 5, kSound7 = 7 };  // (I am not sure what 5 to 7 are)
    constexpr uint32_t kTwo = 0x820242D8, kIsWeapon = 3;
    // For each way in which the character may be moving, see actor_movement_kind: for how well 0 to 3
    static constexpr uint32_t kSpeeds[4][4] = {
        { kNever, kHalfAsFast, kUsual, kTwiceAsFast },
        { kNever, kHalfAsFast, kUsual, kTwiceAsFast },
        { kNever, kUsual, kAtOnce, kAtOnce },
        { kNever, kNever, kUsual, kAtOnce },
    };
    const uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32;
    const int32_t howWell = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double zero = Real(kZero), one = Real(kOne);
    // How well its kind of character notices things
    const uint32_t properties = Call(ctx, base, actor_get_perception_properties, actor);
    if (properties == 0)
        return zero;
    const uint32_t known = TlsElement(ctx, kProps, handle, 60);
    const int32_t kind = int8_t(Load8(known + 2));
    if (kind < 1 || kind > 8)
        return zero;
    const double tickSeconds = Real(TlsSlot(ctx, kGameTime) + 8);
    if (kind == kThing)
    {
        // A weapon that lies around may take its time {its definition: .., +448 how many seconds}
        const uint32_t object = Load32(known + 16);
        if (Load8(ObjectEntry(ctx, object) + 3) != kIsWeapon)
            return one;
        const double seconds = Real(TagOf(Load32(Data(ctx, object))) + 448);
        return seconds > zero ? Single(tickSeconds / seconds) : one;
    }
    // Somebody in a vehicle can't be missed, nor can these other things
    if (kind == kPlayerOrAi ? Load32(Call(ctx, base, prop_reference_position, known) + 68) != kNone : kind < kSound5 || kind > kSound7)
        return one;
    const uint32_t moves = Call(ctx, base, actor_movement_kind, actor);
    const double seconds = Real(properties + 36);
    double speed = seconds > zero ? Single(tickSeconds / seconds) : one;
    // Usually as fast as the tag says; faster or slower by the table above
    switch (kSpeeds[moves & 3][howWell & 3])
    {
    case kNever:
        return zero;
    case kAtOnce:
        return one;
    case kHalfAsFast:
        speed = Single(speed * Real(kHalf));
        break;
    case kTwiceAsFast:
        speed = Single(speed * Real(kTwo));
        break;
    }
    // Between nothing and everything
    return !(speed > zero) ? zero : speed >= one ? one : speed;
})

// Chooses what a clump of characters says about a target, and whether anything at all.
//   In:  r3 the clump {.., +18 (2 bytes) its team, .., +60 (2 bytes) how many it are, .., +81 (byte) .., +84 what it does}; r4 the target,
//        or NONE; r5 the occasion, 1 to 5; r6 (bool) somebody has said something already; r7 where to put the number of the line, or 0
//   Out: r3 (bool) there is something to say
// (name unconfirmed)
H3_REPLACE_INT(82564678, clump_choose_line_about_target, {
    enum Bits50 : uint32_t { kLinesNoted = 16, kCanFollow = 1, kHasSaidIt = 1 };
    constexpr uint32_t kTargetSize = 196, kIsDead = 4, kPlayersTeam = 1, kNothing = 0xFFFFFFFF;
    constexpr int32_t kMany = 3;
    const uint32_t clump = ctx.r3.u32, handle = ctx.r4.u32, occasion = ctx.r5.u32, out = ctx.r7.u32;
    const bool isSecond = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = TlsElement(ctx, kActorSquads, clump, 264), target = handle != kNone ? TlsElement(ctx, kTargets, handle, kTargetSize) : 0;
    const int32_t team = Short(data + 18), count = Short(data + 60);
    const bool isFriendly = team == int32_t(kPlayersTeam) || True(Call(ctx, base, teams_are_allied, uint32_t(team), kPlayersTeam));
    // Do they know enough about the target? The players' friends also talk about one that they have only heard of
    const bool isKnown = target != 0 && Load8(target + 43) != 0 && (isFriendly || Load8(target + 45) != 0);
    const bool isDead = target != 0 && (Load32(Data(ctx, Load32(target + 8)) + 276) & kIsDead) != 0;
    // Many friends of the players don't all talk
    const bool isCrowd = isFriendly && count >= kMany;

    uint32_t line = kNothing;
    // (The numbers of the lines are those of the AI's dialogue)
    switch (occasion)
    {
    // Occasion 1 is only for a single character
    case 1:
        if (Load16(data + 60) == 1)
            line = 54;
        break;
    // Occasion 2 is for one or two that know the target; the line depends on what they do
    case 2:
        if (isKnown && count < kMany)
            line = Load32(data + 84) == 1 ? 8 : 9;
        break;
    // Occasions 3 and 4 are for a target that lives; +20 of it is a count that must be small
    case 3:
        if (isKnown && !isDead && (isSecond || (Short(target + 20) < 7 && !isCrowd)))
            line = 20;
        break;
    case 4:
        if (isKnown && !isDead && !isCrowd)
            line = 27;
        break;
    case 5: {
        if (target == 0)
            break;
        // Which lines are possible for this target? Worked out once
        if ((Load8(target + 50) & kLinesNoted) == 0)
            Call(ctx, base, target_note_possible_lines, clump, handle);
        if ((Load8(target + 50) & kCanFollow) != 0 && (Load8(target + 51) & kHasSaidIt) == 0)
        {
            line = 3;
            break;
        }
        const uint32_t does = Load32(data + 84);
        // Depending on what the clump does just now
        if (does == 1 || does == 2)
        {
            if (Load16(target + 2) != 1)
                break;
            if (Load8(data + 81) == 0)
                line = 6;
            else if (isKnown && !(isSecond && isCrowd))
                line = 4;
        }
        else if ((does == 4 || does == 5) && isKnown && !(isSecond && isCrowd))
        {
            const int32_t times = Short(target + 20);
            if (times == 0)
                line = 4;
            else if (times > 1 && !isDead)
                line = does == 5 ? 12 : 11;
        }
        break;
    }
    }
    // Tell which line it is, if the caller wants to know
    if (out != 0)
        Store16(out, line);
    return line != kNothing ? 1 : 0;
})

// Lets a character look along a wall, or away from it, when it comes to a place at the wall.
//   In:  r3 the character; r4 whose place counts, mostly its own body; r5 how exactly {.., +4 how far before the wall}; r6 the place {..,
//        +6 (2 bytes) bits, +8 (2 bytes) which way to look, +12 the direction away from the wall, +24 a point of the wall}
//   Out: r3 = 0 it is there, 2 it goes on
// (name unconfirmed)
H3_REPLACE_INT(82565CC0, actor_look_along_wall, {
    enum Way : int32_t { kAway = 0, kAtTheWall = 1, kToOneSide = 2, kToTheOtherSide = 3 };
    namespace states = h3::native::motor_states;
    constexpr uint32_t kMovesToWall = 8, kMinusOne = 0x82032938, kUp = 0x8203AAE4;
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, limits = ctx.r5.u32, wall = ctx.r6.u32, data = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t direction = frame.Address(0), away = wall + 12;
    // How far is it before the wall?
    Call(ctx, base, object_get_origin, object, direction);
    const double x = Single(Real(direction) - Real(wall + 24)), y = Single(Real(direction + 4) - Real(wall + 28));
    const double z = Single(Real(direction + 8) - Real(wall + 32));
    const double before = Single(Real(away) * x + Single(Real(away + 8) * z + Single(Real(away + 4) * y)));
    const uint32_t answer = before > Real(limits + 4) ? 0 : 2;
    if ((Load16(wall + 6) & kMovesToWall) != 0)
        Call(ctx, base, order_move_get_direction, actor, object, wall);
    if (Load8(data + 7) != 0)
        return answer;

    // Its body: away from the wall
    Store8(data + 1568, 1);
    Copy(data + 1576, away, 12);
    // Which way is up? For one that climbs that is not the world's up {.., +108 its own, .., +358 (2 bytes) where the state of its body is}
    const uint32_t unit = Data(ctx, object), state = Load32(unit + uint32_t(Short(unit + 358)));
    const uint32_t up = state == states::kClimb || state == states::kLeap ? unit + 108 : kUp;
    const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
    const double awayX = Real(away), awayY = Real(away + 4), awayZ = Real(away + 8);
    const auto SetDirection = [&](double toX, double toY, double toZ) {
        StoreFloat(direction, toX);
        StoreFloat(direction + 4, toY);
        StoreFloat(direction + 8, toZ);
    };
    // Its eyes. A direction at a right angle to two others is their "cross product"
    switch (Short(wall + 8))
    {
    case kAway:
        Copy(direction, away, 12);
        break;
    case kAtTheWall: {
        const double minus = Real(kMinusOne);
        SetDirection(Single(awayX * minus), Single(awayY * minus), Single(awayZ * minus));
        break;
    }
    case kToOneSide:
        SetDirection(Single(upY * awayZ - Single(upZ * awayY)), Single(awayX * upZ - Single(upX * awayZ)),
                     Single(upX * awayY - Single(awayX * upY)));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        break;
    case kToTheOtherSide:
        SetDirection(Single(upZ * awayY - Single(upY * awayZ)), Single(awayZ * upX - Single(awayX * upZ)),
                     Single(awayX * upY - Single(awayY * upX)));
        Call(ctx, base, vector3d_normalize, direction);
        break;
    default:
        break;  // the original looks at a place as if it were a direction then
    }
    LookInDirection(data, direction);
    return answer;
})

// Lets a character that follows a script lead a player somewhere, or wait for one: it goes to whoever is nearest, stops when it is near
// enough, and goes on when they are too far away.
//   In:  r3 the character; r5 the state of this step of the script {.., +1 (byte) bits}; r7 the script {.., +288 to +308 at whom it looks
//        and aims, .., +372 (byte) it doesn't go to anybody now, +373 (byte) it has been near, +376 to whom, +380, +384 and +388 how near,
//        how near to begin, and how far, all squared}
//   Out: r3 = 2 it goes on, 0 there is nobody
// (name unconfirmed)
H3_REPLACE_INT(82567160, command_go_to_player, {
    enum Answer : uint32_t { kNobody = 0, kGoesOn = 2 };
    constexpr uint32_t kScriptSize = 392, kUnits = 4099, kNoSeat = 0xFFFF;
    constexpr uint32_t kPart = 0x82022B14;  // 0.75
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, step = ctx.r5.u32, data = Actor(ctx, actor);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, ctx.r7.u32, kScriptSize);
    GuestFrame frame(ctx, base, 272);
    const uint32_t place = frame.Address(8);
    // How far is somebody away, squared?
    const auto DistanceTo = [&](uint32_t object) {
        Call(ctx, base, object_get_origin, object, place);
        const double y = Single(Real(place + 4) - Real(data + 860)), z = Single(Real(place + 8) - Real(data + 864));
        return Squares(y, z, Single(Real(place) - Real(data + 856)));
    };

    if (Load8(script + 372) != 0)
    {
        // Nobody chosen yet: the nearest player, if one is near enough
        if (Load32(script + 376) == kNone)
        {
            const uint32_t players = frame.Address(36);
            double nearest = Real(script + 384);
            Store32(players + 8, kNone);
            Store32(players + 4, kNone);
            Store32(players, TlsSlot(ctx, kPlayers));
            // Go through all entries of the table that are in use
            while (const uint32_t player = Call(ctx, base, data_iterator_next, players))
            {
                const uint32_t unit = Load32(player + 40);
                if (unit == kNone)
                    continue;
                if (const double distance = DistanceTo(unit); distance < nearest)
                {
                    nearest = distance;
                    Store32(script + 376, unit);
                }
            }
            if (const uint32_t chosen = Load32(script + 376); chosen != kNone)
            {
                // Look at them
                Store8(script + 302, 1);
                Store16(script + 304, 1);
                Store32(script + 308, chosen);
                Store8(script + 288, 1);
                Store16(script + 292, 1);
                Store32(script + 296, chosen);
                Store8(script + 301, 1);
            }
        }
        // Near enough to begin: now it goes there
        if (const uint32_t chosen = Load32(script + 376); chosen != kNone && DistanceTo(chosen) < Real(script + 384))
            Store8(script + 372, 0);
    }

    uint32_t answer = kGoesOn;
    bool goes = false;
    if (Load8(script + 372) == 0)
    {
        goes = true;
        if (const uint32_t chosen = Load32(script + 376); chosen == kNone)
            answer = kNobody;
        else if (const double distance = DistanceTo(chosen); distance < Real(script + 380))
        {
            // Near enough: stop
            goes = false;
            if (IsMoving(Actor(ctx, actor)))
                ClearGoal(ctx, base, actor);
            if (Load8(script + 373) == 0)
            {
                // It is there for the first time: this step of the script counts as done
                Store8(script + 373, 1);
                Store8(step + 1, Load8(step + 1) & 0xFD);
            }
        }
        else if (distance > Real(script + 388))
        {
            // Too far away: let them go
            goes = false;
            Store8(script + 372, 1);
        }
    }
    const uint32_t chosen = Load32(script + 376);
    // Everything else is only for one that goes, and that stands on known ground
    if (!goes || Load8(data + 60) == 0 || chosen == kNone)
        return answer;

    const uint32_t goesAround = frame.Address(0), way = frame.Address(32), sector = frame.Address(48), goal = frame.Address(64);
    const auto IsUnit = [&](uint32_t object) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kUnits) != 0; };
    bool hasPlace = false;
    uint32_t near = kNone;
    if (IsUnit(chosen) && Load8(data + 825) == 0)
    {
        // Somebody in a vehicle: go to the side where one could get in
        const uint32_t unit = Data(ctx, chosen);
        if (const uint32_t seat = Load16(unit + 582); seat != kNoSeat)
        {
            Store8(goesAround, 0);
            if (Call(ctx, base, unit_choose_seat_side, Load32(data + 20), Load32(unit + 16), seat, way, place) == kNone)
                Call(ctx, base, object_get_origin, Load32(script + 376), place);
            hasPlace = True(Call(ctx, base, vehicle_find_way_place, actor, Load32(unit + 16), place, way, sector, goesAround, 0u));
            if (hasPlace && Load8(goesAround) == 0)
                near = Load32(unit + 16);
        }
    }
    if (!hasPlace)
    {
        // To the one themself. A character that flies goes to their head
        Call(ctx, base, object_get_ai_place, Load32(script + 376), sector, way);
        if (Load8(data + 825) != 0)
        {
            const uint32_t object = Load32(script + 376);
            if (IsUnit(object))
                Call(ctx, base, object_get_head_position, object, place);
            else
                Call(ctx, base, object_get_center_of_mass, object, place);
            Call(ctx, base, reference_frame_point_to_local, Load16(way + 12), place, way);
        }
        near = Load32(script + 376);
    }
    // The new goal {.., +24 which object is near it, .., +36 how near is enough}
    EmptyGoal(goal);
    if (Load8(data + 825) == 0)
        Call(ctx, base, path_point_record_initialize, goal, way, sector);
    else
        Call(ctx, base, destination_record_set_point, goal, way);
    Store32(goal + 24, near);
    if (const double limit = Real(script + 380); limit > Real(kZero))
        StoreFloat(goal + 36, Single(Single(std::sqrt(limit)) * Real(kPart)));
    Call(ctx, base, actor_set_destination, actor, goal, 0u);
    return answer;
})

// Lets a character climb up or vault over something that is in its way. First it turns to it.
//   In:  r3 the character; r4 the thing; r5 the step of its way {(2 bytes) bits}; r6 where to put the direction to turn to; r7 where to
//        put which way is up (0, 0, 0 = as usual)
//   Out: r3 (bool) it does, or turns
// (name unconfirmed)
H3_REPLACE_INT(82568098, actor_climb_on_way, {
    namespace actions = h3::native::actions;
    // What the step of the way asks for: one bit for each kind of link
    constexpr uint32_t kVaults = 1 << way_links::kVault, kHoists = 1 << way_links::kHoist;
    enum Name : uint32_t { kNameEnter = 84, kNameVault = 279, kNameHoist = 460, kNameHoistCrouch = 461, kNameHoistStand = 462 };  // of animations
    constexpr uint32_t kVaultFacing = 0x8202215C, kHoistFacing = 0x82022160;
    constexpr uint32_t kFarther = 0x8200146C, kLooksThere = 0x82028BEC;
    constexpr uint32_t kHasTurned = 1, kTurns = 0x400, kTurnsBack = 0x200;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, step = ctx.r5.u32, directionOut = ctx.r6.u32, upOut = ctx.r7.u32;
    const uint32_t data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 432);
    // Can it do what the way asks for?
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92)), bits = Load16(step);
    uint32_t kind = 0;
    double facing = 0;
    if ((bits & kVaults) == 0)
    {
        if ((bits & kHoists) != 0 && (Load32(movement + 28) & (way_links::kCanHoistCrouch | way_links::kCanHoistStand)) != 0)
        {
            kind = way_links::kHoist;
            facing = Real(kHoistFacing);
        }
    }
    else if ((Load32(movement + 28) & (way_links::kCanVaultStep | way_links::kCanVaultCrouch)) != 0)
    {
        kind = way_links::kVault;
        facing = Real(kVaultFacing);
    }
    if (kind == 0)
        return 0;

    const uint32_t direction = frame.Address(0), place = frame.Address(16), action = frame.Address(32);
    const uint32_t end = frame.Address(96), marker = frame.Address(160), own = data + 856;
    const auto Body = [&] { return Load32(data + 20); };
    const double zero = Real(kZero);
    // Notes that it has tried, for this thing
    const auto NoteTry = [&](uint32_t isDone) { Call(ctx, base, actor_remember_obstacle, actor, object, kind, isDone); };
    const auto GiveUp = [&] {
        Copy(upOut, kZeroVector, 12);
        NoteTry(0);
    };

    // The place at the thing {.., +72 the direction away from it}
    ctx.f1.f64 = Real(movement + 4);
    const uint32_t isFound = kind == way_links::kVault ? Call(ctx, base, actor_find_vault_marker, actor, object, 0u, marker, place)
                                            : Call(ctx, base, actor_find_nearest_marker, actor, object, 0u, marker, place);
    if (!True(isFound))
    {
        GiveUp();
        return 0;
    }
    // Which animation, by the height; and what to use if it has none like that
    uint32_t animation = kNameVault, other = kNone;
    if (kind == way_links::kHoist)
    {
        ctx.f1.f64 = Single(Real(place + 8) - Real(own + 8));
        const uint32_t height = Call(ctx, base, actor_object_get_hoist_type, Body());
        animation = height == 1 ? kNameHoistCrouch : height == 2 ? kNameHoistStand : kNameHoist;
        other = height == 1 || height == 2 ? uint32_t(kNameHoist) : kNone;
    }
    // Where does it end {.., +40 how far it goes}?
    if (!True(Call(ctx, base, unit_get_animation_end, Body(), animation, uint32_t(kNameEnter), 0u, 3u, end)) &&
        !True(Call(ctx, base, unit_get_animation_end, Body(), other, uint32_t(kNameEnter), 0u, 3u, end)))
    {
        GiveUp();
        return 0;
    }

    // Is it near enough, and is the thing in front of it?
    StoreFloat(direction + 8, zero);
    StoreFloat(direction, Single(Real(place) - Real(own)));
    StoreFloat(direction + 4, Single(Real(place + 4) - Real(own + 4)));
    const double distance = (Call(ctx, base, vector3d_normalize, direction), ctx.f1.f64);
    if (!(distance > zero) || !(distance < Single(Real(end + 40) * Real(kFarther))))
        return 0;
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    const double ahead = Single(Real(data + 940) * x + Single(Real(data + 944) * y + Single(Real(data + 948) * z)));
    if (!(ahead > zero))
        return 0;
    // It has to be done at about a right angle to the edge
    const double across = Single(Real(marker + 80) * z + Single(Real(marker + 76) * y + Single(Real(marker + 72) * x)));
    if (std::fabs(across) < facing)
    {
        GiveUp();
        return 0;
    }
    if (!(ahead > Real(kLooksThere)))
    {
        // It has to turn first
        Copy(directionOut, direction, 12);
        Copy(upOut, kZeroVector, 12);
        Store32(data + 1720, (Load32(data + 1720) & ~(kHasTurned | kTurnsBack)) | kTurns);
        return 1;
    }

    // Now do it {.., +4 the place, +16 the direction, +28 the thing, +32 (byte) 1}
    BeginAction(action, 0);
    bool tries = true;
    if (kind == way_links::kVault)
    {
        const uint32_t settings = frame.Address(96);
        Call(ctx, base, actor_get_pathfinding_settings, actor, settings);
        tries = True(Call(ctx, base, climb_height_fits, own, place, settings));
    }
    uint32_t isDone = 0;
    if (tries)
    {
        Store32(action, kind == way_links::kVault ? uint32_t(actions::kVault) : uint32_t(actions::kHoist));
        Store8(action + 32, 1);
        Store32(action + 28, object);
        Copy(action + 16, direction, 12);
        Copy(action + 4, place, 12);
        isDone = Call(ctx, base, object_submit_action, Body(), action);
        if (True(isDone))
        {
            Store32(data + 1892, kNone);
            Store16(data + 1896, 0);
        }
    }
    NoteTry(isDone);
    if (True(isDone))
        return 1;
    // It couldn't vault: perhaps a usual jump leads there
    if (kind == way_links::kVault && True(Call(ctx, base, actor_jump_to_point, actor, place, 1u)))
    {
        Store32(data + 1892, kNone);
        Store16(data + 1896, 0);
    }
    GiveUp();
    return 1;
})

// Chooses where a character looks when nothing special is going on: around itself while it stands, along its way while it goes, and at
// things that interest it; each for a while.
//   In:  r3 the character {.., +2220 and +2224 for how many ticks it looks there with its body and its weapon, +2228 where its body looks
//        {kind, +4 ..}, 20 bytes, +2248 the same for its weapon, .., +2272 the last direction}; r4 the direction of its way; r5 (bool) its
//        weapon has a direction of its own; r6 (2 bytes) not 0: it moves; r7 where to put the direction; r8 and r9 passed on
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(825690D8, actor_look_around, {
    enum LookKind : uint32_t { kADirection = 5, kAnObject = 7 };
    constexpr uint32_t kHasTurned = 1, kMustTurn = 0x200, kIsTurning = 0x400, kFewest = 0x82022B14, kLookSize = 20;
    const uint32_t actor = ctx.r3.u32, way = ctx.r4.u32, out = ctx.r7.u32, isPlaceOut = ctx.r8.u32, placeOut = ctx.r9.u32;
    const bool aims = True(ctx.r5.u32), isMoving = int16_t(ctx.r6.u32) != 0;
    const uint32_t moving = isMoving ? 1 : 0, data = Actor(ctx, actor), bodyLook = data + 2228, weaponLook = data + 2248;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    uint32_t isNew = 0;

    // Something is in its way: look into a direction that is free
    if (isMoving && Load8(data + 60) != 0 && (Load32(data + 1720) & kMustTurn) != 0)
    {
        const uint32_t wanted = frame.Address(24), free = frame.Address(8), isOther = frame.Address(0);
        if (!True(Call(ctx, base, actor_get_direction_to_goal, bodyLook, actor, 3u, 0u, wanted, 0u, 0u)))
            Copy(wanted, data + 2272, 12);
        isNew = Call(ctx, base, actor_find_free_direction, actor, 1u, data + 844, wanted, free, isOther);
        if (Load8(isOther) != 0)
        {
            Store32(data + 2220, Call(ctx, base, actor_random_delay_ticks, actor, 1u, moving));
            Store32(data + 2224, Call(ctx, base, actor_random_delay_ticks, actor, 0u, moving));
            Store32(bodyLook, kADirection);
            Copy(bodyLook + 4, free, 12);
            Copy(weaponLook, bodyLook, kLookSize);
            Store32(data + 1720, Load32(data + 1720) | kIsTurning);
        }
    }

    if (!True(isNew))
    {
        // Is the time over for where its body looks, or can't it look there any more? Then choose something else
        const auto KeepsLooking = [&] {
            if (Load32(data + 2220) == 0)
                return false;
            if ((Load32(data + 1720) & kHasTurned) == 0 && Load32(bodyLook) == kAnObject)
                return true;
            return True(Call(ctx, base, path_smooth_to, actor, way, 1u, bodyLook));
        };
        if (!KeepsLooking())
        {
            isNew = Call(ctx, base, actor_choose_where_to_look, actor, way, 1u, 1u, bodyLook);
            if (True(isNew))
            {
                if (Load32(bodyLook) == kAnObject)
                {
                    // At an object for as long as it is interesting, more or less
                    const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660D + 0x3C6EF35F;
                    Store32(seedAt, seed);
                    const double ticks = ToReal(Call(ctx, base, actor_object_delay_ticks, actor, Load32(bodyLook + 4)));
                    const double random = Single(Single(double(seed >> 16)) * Real(kRandomToUnit));
                    const uint32_t time = ToWhole(Single(ticks * Single(random * Real(kHalf) + Real(kFewest))));
                    Store32(data + 2220, time);
                    Store32(data + 2224, time);
                }
                else
                    Store32(data + 2220, Call(ctx, base, actor_random_delay_ticks, actor, 1u, moving));
                Copy(weaponLook, bodyLook, kLookSize);
            }
        }
        // The same for its weapon
        if (aims && (Load32(data + 2224) == 0 || !True(Call(ctx, base, path_smooth_to, actor, way, 0u, weaponLook))))
            isNew = Call(ctx, base, actor_choose_where_to_look, actor, way, 0u, 0u, weaponLook);
        if (True(isNew))
        {
            const uint32_t time = Load32(weaponLook) == kAnObject ? Call(ctx, base, actor_object_delay_ticks, actor, Load32(weaponLook + 4))
                                                                  : Call(ctx, base, actor_random_delay_ticks, actor, 0u, moving);
            Store32(data + 2224, time);
            Store32(data + 2220, uint32_t(std::max(int32_t(time), int32_t(Load32(data + 2220)))));
        }
    }

    // And which direction is that? If there is none, forwards
    if (!True(Call(ctx, base, actor_get_direction_to_goal, aims ? weaponLook : bodyLook, actor, moving + 2, 0u, out, isPlaceOut, placeOut)))
        Copy(out, data + 940, 12);
    return 1;
})

// Finds which part of the map of ways belongs to a thing of the level that can move, such as a door or an elevator.
//   In:  r3 the thing {.., +148 which one it is in the level, .., +154 (byte) its type}; r4 (2 bytes) in which part of the level
//   Out: r3 = the number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8256A538, object_get_level_way_part, {
    enum LevelType : int32_t { kScenery = 6, kMachine = 7, kCrate = 10, kGiant = 12 };  // (guesses, except for the numbers)
    constexpr uint32_t kNoList = 0xFFFF;
    const uint32_t data = Data(ctx, ctx.r3.u32), own = data + 148;
    const int32_t part = int16_t(ctx.r4.u32);
    GuestFrame frame(ctx, base, 80);
    // Was it placed by the level's makers?
    if (const int32_t origin = int8_t(Load8(own + 7)); origin != 0 && origin != 1)
        return kNone;
    // For each type: {.., +10 (2 bytes) where the list of its things is in the level, .., +14 (2 bytes) how large each is}
    const uint32_t type = Load32(kObjectTypes + uint32_t(int32_t(int8_t(Load8(own + 6)))) * 4);
    if (Load16(type + 10) == kNoList)
        return kNone;
    const uint32_t list = Load32(kScenario) + uint32_t(Short(type + 10)), size = uint32_t(Short(type + 14));
    const int32_t count = int32_t(Load32(list));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = Load32(list + 4) + uint32_t(i) * size;
        if (!True(Call(ctx, base, object_ids_equal, entry + 56, own)))
            continue;
        if (entry == 0)
            return kNone;
        // Its list of parts of the map of ways {how many, +4 where}, one for each part of the level
        uint32_t parts = 0;
        switch (int8_t(Load8(data + 154)))
        {
        case kScenery:
        case kCrate:
            parts = entry + 112;
            break;
        case kMachine:
            parts = entry + 96;
            break;
        case kGiant:
            parts = entry + 120;
            break;
        default:
            return kNone;
        }
        if (part < 0 || part >= int32_t(Load32(parts)))
            return kNone;
        return Load16(Load32(parts + 4) + uint32_t(part) * 4 + 2);
    }
    return kNone;
})

// May a character already turn to the next step of its way, before it has quite reached the end of this one? That rounds off the corners.
//   In:  r3 the character {.., +1836 its path {.., +62 (byte) how many steps, +63 (byte) which one, +64 the steps, 28 bytes each {(2
//        bytes) kind, +4 where in the map of ways, .., +12 the place}}}; r4 the direction in which it goes; f1 how far it is from the end
//        of the step
//   Out: r3 (bool) it may
// (name unconfirmed)
H3_REPLACE_INT(8256DF90, actor_may_cut_corner, {
    constexpr uint32_t kUsualWidth = 0x8203385C, kLeastReach = 0x82022838, kStepSize = 28, kUsualStep = 0xFFFF;
    const uint32_t actor = ctx.r3.u32, direction = ctx.r4.u32, data = Actor(ctx, actor);
    const double rest = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // How wide it is, and how early it may turn {.., +4 its width, +8 how early}
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
    double reach = Real(kUsualWidth);
    if (movement != 0)
        reach = Real(movement + 8) > Real(kLeastReach) ? Real(movement + 8) : Real(kLeastReach);
    if (!(rest < reach))  // "Not a number" (NaN) has to go the same way here as on the console
        return 0;

    const uint32_t path = data + 1836, now = path + uint32_t(int32_t(int8_t(Load8(path + 63)))) * kStepSize + 64;
    const int32_t index = int8_t(Load8(path + 63));
    const bool isLast = int8_t(Load8(path + 62)) - 1 == index;
    const uint32_t next = now + kStepSize, vector = frame.Address(64), rested = frame.Address(80), to = frame.Address(96);
    const double zero = Real(kZero);
    if (isLast)
        return 1;
    // Two special kinds of steps: only if they don't lead back
    if (const int32_t kind = Short(next); kind == 1 || kind == 6)
    {
        Call(ctx, base, marker_points_vector, now + 12, next + 12, vector);
        const double sideways = Single(Real(direction + 4) * Real(vector + 4) + Single(Real(direction + 8) * Real(vector + 8)));
        return Single(Real(direction) * Real(vector) + sideways) < zero ? 0 : 1;
    }
    // All other special steps begin anywhere
    if (Load16(next) != kUsualStep)
        return 1;
    // Nor does it matter while its body does something of its own (state 0 = it just moves)
    const uint32_t unit = Data(ctx, Load32(data + 20));
    if (Load32(unit + uint32_t(Short(unit + 358))) != 0)
        return 1;
    // How far is it still, along the line of this step?
    if (index - 1 >= 0)
        Call(ctx, base, marker_points_vector, now + 12 - kStepSize, now + 12, vector);
    else
        Call(ctx, base, marker_points_vector, path + 4, now + 12, vector);
    Call(ctx, base, point_to_marker_point_vector, data + 856, now + 12, rested);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, vector);
    const double sideways = Single(Real(vector + 4) * Real(rested + 4) + Single(Real(vector + 8) * Real(rested + 8)));
    const double along = Single(Real(rested) * Real(vector) + sideways);
    if (along < Single(reach * Real(kHalf)))
        return 1;

    // It is near, but not at the end yet. Can it go straight to the end of the next step?
    if (Load16(next) != kUsualStep)
        return 0;
    Call(ctx, base, actor_update_own_location, actor);
    // It must stand on known ground
    if (Load8(data + 917) == 0 || !True(Call(ctx, base, pathfinding_sector_reference_valid, data + 936)))
        return 0;
    const double width = movement != 0 ? Real(movement + 4) : Real(kUsualWidth);
    Call(ctx, base, ai_point_get_world_position, data + 920, rested);
    Call(ctx, base, ai_point_get_world_position, next + 12, to);
    StoreFloat(vector, Single(Real(to) - Real(rested)));
    StoreFloat(vector + 8, zero);
    StoreFloat(vector + 4, Single(Real(to + 4) - Real(rested + 4)));
    Call(ctx, base, vector3d_normalize, vector);
    const double length = ctx.f1.f64;
    // Is anything in the way, at the width of its body?
    if (!(length > zero))
        return 0;
    // (see path_find_obstacle for these)
    Store32(frame.Address(52), 0);
    Store8(frame.Address(47), 0);
    Store32(frame.Address(60), to);
    Store32(frame.Address(4), vector);
    Store8(frame.Address(31), 0);
    Store8(frame.Address(39), 1);
    ctx.f1.f64 = width;
    ctx.f2.f64 = length;
    const uint32_t start = Load32(data + 936), goal = Load32(next + 4);
    return True(Call(ctx, base, path_find_obstacle, 0u, 0u, kNone, 2u, 1u, rested, start, goal)) ? 0 : 1;
})

// Does a swarm go on attacking? As long as it has an enemy.
//   In:  r3 the character
//   Out: r3 = kGoOn or kStop
H3_REPLACE_INT(825709A0, behavior_swarm_attack_check, {
    enum Answer : uint32_t { kGoOn = behaviors::kGoOn, kStop = 0xFFFFFFFF };
    return Load32(Actor(ctx, ctx.r3.u32) + 1196) == kNone ? kStop : kGoOn;
})

// Does a character want to help others that attack? If one of them is nearer to the enemy.
//   In:  r3 the character
//   Out: r3 = how much it wants to, 0 or 3
H3_REPLACE_INT(82570B18, behavior_support_attack_wants, {
    constexpr uint32_t kNear = 0x8202A1A4;  // 4
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = Real(kNear);
    return True(Call(ctx, base, clump_has_closer_actor, ctx.r3.u32)) ? 3 : 0;
})
