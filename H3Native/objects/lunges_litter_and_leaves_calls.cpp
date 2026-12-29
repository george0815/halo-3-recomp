// How characters lunge, step off vehicles and glide to places, how animations of scenery begin, which things that lie around are too many,
// and the leaves that fall from trees.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AC2E8, attachment_get_world_matrix);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820B1F00, pathfinding_surface_find);
H3_GAME_FUNCTION(820BBCF0, basis_from_forward_with_up_fallback);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820ECEA8, object_stop_bodies);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(820EDF58, animation_layers_move_on);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(8210A968, animation_state_has_resource_data);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(821545C0, matrix4x3_transform_points);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(8216E020, device_draw_corners_now);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8225A5E8, object_move_following_bodies);
H3_GAME_FUNCTION(822757A8, player_note_lost_vehicle);
H3_GAME_FUNCTION(8228AD38, line_test_with_result);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(8228EE88, animation_start_custom);
H3_GAME_FUNCTION(822FA9F0, animation_channel_advance_to);
H3_GAME_FUNCTION(822FB030, animation_channel_get_offset);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FC740, animation_graph_find_keyed_entry);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8232DFE0, unit_ask_to_change_seat);
H3_GAME_FUNCTION(823309E0, object_wake_neighbors);
H3_GAME_FUNCTION(82335E48, bounds_dequantize_point);
H3_GAME_FUNCTION(82335F20, point_quantize_in_box);
H3_GAME_FUNCTION(82336098, quaternion_normalize_pack_shorts);
H3_GAME_FUNCTION(82336128, quaternion_shorts_to_matrix);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82356528, unit_begin_animation_at);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82359438, movement_plan_make);
H3_GAME_FUNCTION(8235F5D0, creature_bend_legs);
H3_GAME_FUNCTION(82361278, scenery_animation_begin);
H3_GAME_FUNCTION(82362D08, object_recycling_group_move);
H3_GAME_FUNCTION(82362DE0, object_groups_split);
H3_GAME_FUNCTION(82363190, recycling_groups_make);
H3_GAME_FUNCTION(823638B8, recycling_groups_collect_sorted);
H3_GAME_FUNCTION(82363D40, garbage_choose_oldest);
H3_GAME_FUNCTION(82364070, linked_entry_move);
H3_GAME_FUNCTION(823697D8, vector_turn_away);
H3_GAME_FUNCTION(8236BB88, leaf_system_find_light);
H3_GAME_FUNCTION(8236BD10, leaf_system_prepare_drawing);
H3_GAME_FUNCTION(823AB968, unit_tell_seat_exit);
H3_GAME_FUNCTION(8245A6E8, vector3d_pack);
H3_GAME_FUNCTION(82505670, prop_references_in_range);
H3_GAME_FUNCTION(825271E8, unit_is_not_being_taken_over);
H3_GAME_FUNCTION(82527330, creature_attack_unit);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Bits of object types: 0 a character on foot, 1 a vehicle, 12 a creature. Those three can be controlled ("units")
    constexpr uint32_t kUnitTypes = 0x1003, kVehicleType = 1;
    constexpr uint32_t kUp = 0x8203AAE4, kForward = 0x8203AACC, kLargestDistance = 0x82021694, kLowest = 0x82022024;
    constexpr uint32_t kUsual = 226;            // the name of an animation "for any" weapon or way of moving
    constexpr uint32_t kGroupSize = 20;
    constexpr uint32_t kLeafSystemSize = 2380, kLeafSize = 36, kLeafCount = 64;
    constexpr uint32_t kRandomTimes = 0x19660D, kRandomPlus = 0x3C6EF35F;

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsUnit(uint32_t type) { return (ShiftBit(type) & kUnitTypes) != 0; }
    // How long one tick is in seconds, how many a second has, and which one it is now
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    int32_t Now(const PPCContext& ctx) { return int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)); }
    // The nearest whole number of ticks for a time in seconds
    uint32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        return uint32_t(h3::native::cseries::ppc::Fctiwz(Single(TicksPerSecond(ctx) * seconds + Real(kHalf))));
    }
    // Only a guest in somebody else's game: the host decides what happens there
    bool IsGuest(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }

    using namespace h3::native::cseries::vectors;
    // Keeps a number between two others. A number that isn't one (NaN) becomes the lowest, as in the original
    double Clamp(double value, double lowest, double highest)
    {
        const double raised = value > lowest ? value : lowest;
        if (!(raised < highest))
            return highest;
        return raised;
    }
    // The entry of a group of things {.., +2 how many, +4 the first of them, +8 the middle}
    uint32_t Group(const PPCContext& ctx, uint32_t group) { return Load32(TlsSlot(ctx, tls::kRecyclingGroups) + 68) + (group & 0xFFFF) * kGroupSize; }

    // A random direction out of a table with 1,026 of them
    uint32_t RandomDirection(uint32_t seed)
    {
        constexpr uint32_t kDirections = 0x820361A8;
        return kDirections + uint32_t(int32_t(int16_t((NextRandom(seed) >> 16) * 1026 >> 16))) * 12;
    }
}

// Begins a movement of the whole body, if the body may do that now.
//   In:  r3 the unit's handle; r4 the function that carries on; r5 which movement; r6 how it moves; r7 1: also put the unit at a new place;
//        r8 that place; r9 its new front; r10 the animation (these are passed on in another order); on the stack: bits, 1: don't ask if it
//        may, and where to put 1 if only the usual animation could begin, or 0
//   Out: r3 = the movement's entry, or 0
H3_REPLACE_INT(82356738, unit_begin_body_movement, {
    const uint32_t unit = ctx.r3.u32, carriesOn = ctx.r4.u32, movement = ctx.r5.u32, action = ctx.r6.u32, how = ctx.r7.u32;
    const uint32_t moves = ctx.r8.u32, place = ctx.r9.u32, forward = ctx.r10.u32;
    // The ninth to the eleventh value have no registers
    const uint32_t bits = uint32_t(int32_t(int16_t(Load16(ctx.r1.u32 + 86) | 1))), doesNotAsk = Load8(ctx.r1.u32 + 95);
    const uint32_t isUsualAt = Load32(ctx.r1.u32 + 100);
    GuestFrame frame(ctx, base, 112);
    const uint32_t isUsual = frame.Address(0);
    if (isUsualAt != 0)
        Store8(isUsualAt, 0);
    if (doesNotAsk == 0 && !True(Call(ctx, base, motor_action_may_begin, unit, movement, bits)))
        return 0;
    Store8(isUsual, 0);
    if (!True(Call(ctx, base, unit_begin_animation_at, unit, action, how, moves, place, forward, isUsual)))
        return 0;
    // Only an animation of its own gets an entry; with the usual one the unit just goes on
    const uint32_t wasUsual = Load8(isUsual);
    uint32_t entry = 0;
    if (wasUsual == 0)
        entry = Call(ctx, base, motor_slot_begin, unit, 0u, 1u, bits, carriesOn, movement);
    if (isUsualAt != 0)
        Store8(isUsualAt, wasUsual);
    return entry;
})

// Lets a unit get out of a vehicle that it sits in.
//   In:  r3 the unit's handle; r4 the animation; r5 where to put if it was a vehicle itself (a gun on a tank for example), or 0
//   Out: r3 = 1 if it got out
// (name unconfirmed)
H3_REPLACE_INT(82356FB8, unit_get_out, {
    constexpr uint32_t kAction = 47, kStaysLocked = 30;
    const uint32_t unit = ctx.r3.u32, animation = ctx.r4.u32, wasVehicleAt = ctx.r5.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (wasVehicleAt != 0)
        Store8(wasVehicleAt, 0);
    const uint32_t vehicle = Load32(data + 16);
    if (vehicle == kNone)
        return 0;
    const int32_t seat = Short(data + 582);
    if (seat == -1)
        return 0;
    // A gun on a tank only stops; a person needs an animation for getting out
    Call(ctx, base, unit_begin_plain_task, unit, kAction);
    if (Load8(data + 154) == kVehicleType)
    {
        Call(ctx, base, unit_start_and_keep_movement, unit, 0u, 0u, 0u, 0u, 0u);
        if (wasVehicleAt != 0)
            Store8(wasVehicleAt, 1);
    }
    else
    {
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        ctx.f1.f64 = Real(kZero);
        if (!True(Call(ctx, base, unit_request_animation, unit, kUsual, kUsual, kUsual, animation, 0u, 2u, 29u)))
            return 0;
        Call(ctx, base, object_set_hidden, unit, 0u);
        Call(ctx, base, unit_tell_seat_exit, unit);
        Call(ctx, base, player_note_lost_vehicle, unit, vehicle);
    }
    // Somebody else may have the seat now
    if (!Bit(Load32(Data(ctx, vehicle) + 372), kStaysLocked))
        Call(ctx, base, unit_ask_to_change_seat, vehicle, seat, 0u, 0u, 0u);
    return 1;
})

// Moves an animation on that must arrive at a certain picture at a certain time with a certain speed (a door, a vehicle's part): it gets
// faster, keeps its speed, and gets slower.
//   In:  r3 the object's handle; r4 the plan {where it is (0 to 1), +4 how fast, +8 how much time is left, +12 when it stops getting
//        faster, +16 when it begins to get slower (both as time left), +20 the speed in between, +24 the last speed, +28 where it ends}; r5
//        passed on; r6 the animation; f1 where it would be; r8 where to put where it is, or 0
//   Out: r3 = 1 if it arrived
// (name unconfirmed)
H3_REPLACE_INT(823595A8, object_move_animation_by_plan, {
    constexpr uint32_t kTiny = 0x820298A0, kMinusTiny = 0x82001FE4, kTwo = 0x820242D8;
    constexpr uint32_t kWhenEventsHappen = 0x820EBB20;  // the function that is called for an animation's sounds and effects
    const uint32_t object = ctx.r3.u32, plan = ctx.r4.u32, events = ctx.r5.u32, animation = ctx.r6.u32, whereAt = ctx.r8.u32;
    const uint32_t data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    double where = ctx.f1.f64;
    uint32_t hasArrived = 0;
    if (AnimationIsPlaying(animation))
    {
        const double tick = TickSeconds(ctx), zero = Real(kZero), one = Real(kOne);
        // A speed of nothing would never get anywhere
        if (const double speed = Real(plan + 4); std::fabs(speed) < Real(kTiny))
            StoreFloat(plan + 4, speed < zero ? Real(kMinusTiny) : Real(kTiny));
        double left = Single(Real(plan + 8) - tick);
        if (!(left > zero))
            left = zero;
        StoreFloat(plan + 8, left);
        // The time is over: it is at the end, with the last speed
        if (std::fabs(left) < Real(kAlmostNothing))
        {
            const double last = Real(plan + 24), end = Real(plan + 28);
            hasArrived = 1;
            StoreFloat(plan + 8, zero);
            StoreFloat(plan + 4, last);
            StoreFloat(plan, end);
        }
        else if (left < Single(tick * Real(kTwo)))
        {
            const double now = Real(plan);
            StoreFloat(plan, Single(Single(Single(Real(plan + 28) - now) / left) + now));
        }
        else
        {
            const auto Until = [&](double time) {
                const double t = Single(left - time);
                return t > zero ? t : zero;
            };
            // How long does each of the three parts still last: getting faster, keeping the speed, getting slower?
            const double begins = Until(Real(plan + 12)), slower = Real(plan + 16), keeps = Until(slower);
            const double ends = left > slower ? slower : left, between = Real(plan + 20), speed = Real(plan + 4);
            // Which part is it in, and how much does the speed change in one second?
            double change;
            if (begins > zero)
                // It still gets faster, up to the speed in between
                change = Single(Single(between - speed) / begins);
            else if (keeps > zero)
                change = Single(Single(between - speed) / keeps);
            else
                change = Single(Single(Real(plan + 24) - speed) / ends);
            // The new speed, which never goes beyond the one that is wanted
            const double lowest = speed > between ? between : speed, highest = speed > between ? speed : between;
            const double next = Single(change * tick + speed);
            StoreFloat(plan + 4, next);
            const double now = Clamp(next, lowest, highest);
            StoreFloat(plan + 4, now);
            const double end = Real(plan + 28), last = Real(plan + 24);
            StoreFloat(plan, Single(now * tick + Real(plan)));
            ctx.f1.f64 = end;
            ctx.f2.f64 = left;
            ctx.f3.f64 = begins;
            ctx.f4.f64 = ends;
            ctx.f5.f64 = now;
            ctx.f6.f64 = last;
            Call(ctx, base, movement_plan_make, plan);
        }
        where = Real(plan);
        if (where > zero)
        {
            if (!(where < one))
                where = one;
        }
        else
            where = zero;
        StoreFloat(plan, where);
        ctx.f1.f64 = where;
        Call(ctx, base, animation_channel_advance_to, animation, 0u, events, kWhenEventsHappen, object);
        Store32(data + 352, Load32(data + 352) | 4);
    }
    if (whereAt != 0)
        StoreFloat(whereAt, where);
    return hasArrived;
})

// Stands an object upright again, if its tag says so and it is tilted.
//   In:  r3 the object's handle {.., +84 the place, +96 forward, +108 up}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235C1E8, object_stand_upright, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), forward = data + 96, up = data + 108;
    if (Load32(data + 16) != kNone || Bit(Load32(data + 4), 7) || !Bit(Load32(TagData(Load32(data)) + 248), 0))
        return object;
    ppc::FlushModeOff flushModeOff(ctx);
    if (std::fabs(Single(Real(up + 8) - Real(kOne))) < Real(kAlmostNothing))
        return object;
    GuestFrame frame(ctx, base, 64);
    // Its front stays as it was, as far as possible: across up and the old side
    Copy(up, kUp, 12);
    const Vector u = ReadVector(up), f = ReadVector(forward);
    const Vector side = {Single(f.z * u.y - Single(f.y * u.z)), Single(f.x * u.z - Single(u.x * f.z)),
                         Single(u.x * f.y - Single(f.x * u.y))};
    StoreFloat(forward + 4, Single(u.x * side.z - Single(u.z * side.x)));
    StoreFloat(forward + 8, Single(u.y * side.x - Single(u.x * side.y)));
    StoreFloat(forward, Single(u.z * side.y - Single(u.y * side.z)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, forward);
    if (ctx.f1.f64 == Real(kZero))
        Copy(forward, kForward, 12);
    return Call(ctx, base, object_move_and_tell, object, data + 84, forward, up, data + 28, 0u);
})

// A thing will blow up soon, such as a grenade that lies still: notes in how many ticks, somewhere between the two times in its tag, and starts
// the effect that shows this. Does nothing if the time runs already.
//   In:  r3 the thing's handle {.., +354 (2 bytes) how many ticks are left}. Tag: +340 and +344 the shortest and the longest time in seconds,
//        +360 the effect
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235CF48, item_begin_detonation, {
    const uint32_t item = ctx.r3.u32, data = Data(ctx, item), tag = TagData(Load32(data));
    if (Load16(data + 354) != 0)
        return h3::native::game::tls::kObjects;  // (a leftover)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t owner = frame.Address(24);
    const double least = Real(tag + 340), range = Single(Real(tag + 344) - least);
    const double seconds = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * range + least);
    Copy(owner, data + 192, 12);
    Store32(frame.Address(4), 1);  // the tenth value, which has no register
    ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
    const uint32_t result = Call(ctx, base, effect_start_at_object, Load32(tag + 360), owner, 0u, item);
    Store16(data + 354, ToTicks(ctx, seconds));
    return result;
})

// A character lunges or flies at others: does it hit somebody on its way in this tick? Then it hurts them and holds on to them, or bounces
// off.
//   In:  r3 the unit's handle. Tag: +248 bits (4 lets go of shields, 5 holds on), +464 the damage, +480 another one for shields
//   Out: r3 = 1 if it hit somebody
// (name unconfirmed)
H3_REPLACE_INT(8235D800, unit_lunge_hits_others, {
    constexpr uint32_t kObject = 4, kFoot = 0;
    constexpr uint32_t kWhat = 6144, kWhat2 = 7;  // what the line hits
    constexpr uint32_t kTenth = 0x82022DBC, kFastest = 0x820021A8, kSlowest = 0x82022DB8, kShortTime = 0x8203385C;  // 0.1; 1.7; 0.4; 0.2
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), place = data + 32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 624);
    const uint32_t speedAt = frame.Address(16), normal = frame.Address(32), point = frame.Address(48), way = frame.Address(64);
    const uint32_t hit = frame.Address(96), damage = frame.Address(208), found = frame.Address(368), canBeInfected = frame.Address(0);
    const uint32_t room = frame.Address(8);
    Call(ctx, base, object_get_velocities, unit, speedAt, 0u);
    const Vector speed = ReadVector(speedAt);
    const double fast = Single(std::sqrt(Single(speed.x * speed.x + Single(speed.z * speed.z + Single(speed.y * speed.y)))));
    if (!(fast > Real(kAlmostNothing)))
        return 0;
    // Look a bit further than its own size
    const double reach = Single(Real(data + 44) + Real(kTenth)), scale = Single(reach / fast);
    WriteVector(way, {Single(scale * speed.x), Single(speed.y * scale), Single(speed.z * scale)});
    int32_t count = 0;
    if (Load32(data + 368) == 0)
        if (const uint32_t list = ListIn(data, 374); list != 0 && Load32(list + 4) != kNone)
        {
            ctx.f1.f64 = reach;
            count = int16_t(Call(ctx, base, prop_references_in_range, Load32(list + 4), place, 0u, found));
        }

    // Which enemy on foot is hit first?
    uint32_t victim = kNone, roomThere = 0;
    int32_t part = 0, node = 0, material = 0;
    double nearest = Real(kLargestDistance);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t other = Load32(found + uint32_t(i) * 4), entry = ObjectEntry(ctx, other);
        if (!IsUnit(Load8(entry + 3)))
            continue;
        const uint32_t otherData = Load32(entry + 12);
        // Not those that are dead, and only enemies
        if (Bit(Load32(otherData + 276), 2))
            continue;
        if (!True(Call(ctx, base, teams_are_enemies, uint32_t(Short(data + 366)), Load32(otherData + 376))))
            continue;
        Store32(room, kWhat);
        Store32(room + 4, kWhat2);
        Store16(hit + 32, 0xFFFF);
        if (!True(Call(ctx, base, line_test_with_result, other, Whole{Load64(room)}, place, way, kNone, kNone, hit))
            || Load32(hit) != kObject) continue;
        const uint32_t hitObject = Load32(hit + 60);
        if (Load8(ObjectEntry(ctx, hitObject) + 3) != kFoot || !(Real(hit + 4) < nearest))
            continue;
        victim = hitObject;
        nearest = Real(hit + 4);
        part = Short(hit + 66);
        node = Short(hit + 64);
        material = Short(hit + 90);
        roomThere = Load32(hit + 24);
        Copy(point, hit + 8, 12);
        Copy(normal, hit + 36, 12);
    }
    if (victim == kNone)
        return 0;
    Store32(room, roomThere);

    const uint32_t tag = TagData(Load32(data));
    Store8(canBeInfected, 0);
    uint32_t damageTag = Load32(tag + 464);
    bool letsGo = false;
    if (Real(Data(ctx, victim) + 252) > Real(kZero))  // it has a shield
    {
        letsGo = Bit(Load32(tag + 248), 4);
        if (Load32(tag + 480) != kNone)
            damageTag = Load32(tag + 480);
    }
    // Now the damage. But a victim that can be infected is needed alive: the infection form will take it over
    const uint32_t mayHurt = Call(ctx, base, unit_is_not_being_taken_over, victim, canBeInfected);
    if (damageTag != kNone && True(mayHurt) && Load8(canBeInfected) == 0)
    {
        Store16(damage + 128, 0xFFFF);
        Call(ctx, base, object_placement_data_initialize, damage, damageTag);
        Call(ctx, base, unit_get_damage_owner, unit, damage + 8);
        Store32(damage + 32, roomThere);
        Copy(damage + 36, point, 12);
        Copy(damage + 48, place, 12);
        Call(ctx, base, object_cause_damage, damage, victim, part, node, material, normal);
    }
    if (letsGo)
        Call(ctx, base, object_break_completely, unit, kNone, kNone, 0u, 0u);
    else if (True(mayHurt) && Bit(Load32(tag + 248), 5))
    {
        if (!True(Call(ctx, base, creature_attack_unit, unit, victim)))
        {
            // Hold on to it, with the front to the body
            const uint32_t forward = frame.Address(192), up = frame.Address(80);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(speedAt + i, -Real(normal + i));
            Call(ctx, base, basis_from_forward_with_up_fallback, speedAt, data + 108, speedAt, forward, up);
            Call(ctx, base, object_move_and_tell, unit, point, speedAt, up, room, 0u);
            Call(ctx, base, object_attach_to_bone, victim, unit, part);
            Store8(data + 568, ToTicks(ctx, Real(kShortTime)));
        }
    }
    else
    {
        // Bounce off: the part of the speed that goes into the body is turned around
        const Vector n = ReadVector(normal);
        double back = Single(-Single(n.x * speed.x + Single(n.z * speed.z + Single(n.y * speed.y))) * Real(kFastest));
        if (back < Real(kSlowest))
            back = Real(kSlowest);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speedAt + i, Single(Real(normal + i) * back + Real(data + 120 + i)));
        Call(ctx, base, object_set_velocities_and_wake, unit, speedAt, 0u);
    }
    return 1;
})

// Finds the floor below a place for a character: where would its middle be if it stood there?
//   In:  r3 the unit's handle; r4 the place; r5 where to put where the search began, or 0; r6 where to put how far it went, or 0; r7 where
//        to put the result. Tag: +800 the size
//   Out: r3 = 1 if there is a floor
// (name unconfirmed)
H3_REPLACE_INT(8235EC08, unit_find_floor, {
    constexpr uint32_t kTwo = 0x820242D8;
    const uint32_t unit = ctx.r3.u32, place = ctx.r4.u32, startAt = ctx.r5.u32, wayAt = ctx.r6.u32, result = ctx.r7.u32;
    const uint32_t data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t way = frame.Address(0), start = frame.Address(16), hit = frame.Address(32);
    const double high = Single(Real(tag + 800) * Real(kTwo));
    WriteVector(start, {Real(place), Real(place + 4), Single(Real(place + 8) + high)});
    WriteVector(way, {Real(kZero), Real(kZero), -Single(high * Real(kTwo))});
    // Tell the caller where it looks, if they want to know
    if (startAt != 0)
        Copy(startAt, start, 12);
    if (wayAt != 0)
        Copy(wayAt, way, 12);
    Store16(hit + 32, 0xFFFF);
    Copy(result, place, 12);
    // Only the level itself counts, no other things
    if (!True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestLevelOnly)}, 0u, start, way, unit, kNone, kNone, hit)))
        return 0;
    // Not further up or down than its own size
    const double size = Real(tag + 800), now = Real(data + 92);
    Copy(result, hit + 8, 12);
    StoreFloat(result + 8, Clamp(Real(result + 8), Single(now - size), Single(now + size)));
    return 1;
})

// Moves a character along with an animation that carries it through the level (climbing, getting up), and in the end lets its body be
// simulated or removes what it wore.
//   In:  r3 the unit's handle; r4 1: also begin with the bones that it has now
//   Out: r3 = 1 if the animation is at its end
// (name unconfirmed)
H3_REPLACE_INT(823607B0, unit_update_moving_animation, {
    constexpr uint32_t kDead = 13756, kDeadTicks = 13760;       // in the data: bits (4 a new body, 6 it is dead, 7 it lies), and since when
    constexpr uint32_t kMostTicks = 254, kLies = 128, kShortTime = 0x820226CC;  // 0.7 seconds
    constexpr uint32_t kPartOf52 = 0x4EC4EC4F;                  // to divide by 52, the size of a bone's matrix
    const uint32_t unit = ctx.r3.u32, usesBones = ctx.r4.u32, data = Data(ctx, unit), animations = ListIn(data, 336), top = animations + 52;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const double zero = Real(kZero);

    // While it plays: how far did the animation go in this tick?
    const auto Move = [&]() -> uint32_t {
        if (!True(Call(ctx, base, animation_state_has_resource_data, animations))
            || True(Call(ctx, base, animation_state_needs_start, animations))) return 0;
        if (True(Call(ctx, base, animation_layers_move_on, animations)) || (Load16(animations + 128) & 1) != 0)
            return 0;
        const uint32_t turn = frame.Address(0), moved = frame.Address(16), forward = frame.Address(32), matrix = frame.Address(48);
        Copy(forward, data + 96, 12);
        const uint32_t playing = AnimationIsPlaying(top) ? top : animations;
        if (Load16(playing + 10) >= 0x8000)
            return 1;
        const uint32_t animation = Call(ctx, base, animation_graph_get_animation, TagData(Load32(playing)), Load32(playing + 8));
        if (animation == 0 || (Load16(animation + 22) >> 1 & 1) != 0)
            return 1;
        double angle = zero;
        if (AnimationIsPlaying(top) || AnimationIsPlaying(animations))
        {
            Call(ctx, base, animation_channel_get_offset, AnimationIsPlaying(top) ? top : animations, moved, turn);
            angle = Real(turn);
        }
        else
            Copy(moved, kZeroVector, 12);
        // Move and turn it by that
        const uint32_t up = data + 108;
        Call(ctx, base, matrix4x3_from_forward_and_up, matrix, data + 96, up);
        Call(ctx, base, matrix4x3_transform_vector, matrix, moved, turn);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(moved + i, Single(Real(turn + i) + Real(data + 84 + i)));
        if (!(std::fabs(angle) < Real(kAlmostNothing)))
        {
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            ctx.f1.f64 = Single(ctx.f1.f64);
            ctx.f2.f64 = cosine;
            Call(ctx, base, vector3d_rotate_about_axis, forward, up);
        }
        Call(ctx, base, object_move_and_tell, unit, moved, forward, up, 0u, 0u);
        return 1;
    };
    // Now the bodies and the bones follow
    const uint32_t isPlaying = Move();
    Call(ctx, base, object_stop_bodies, unit);
    if (Bit(Load32(data + kDead), 4))
        Call(ctx, base, object_remove_bodies_from_world, unit);
    Call(ctx, base, object_place_with_children, unit);
    if (True(usesBones))
    {
        const uint32_t size = uint32_t(Short(data + 314)), count = uint32_t(uint64_t(size) * kPartOf52 >> 32) >> 4;
        Call(ctx, base, creature_bend_legs, unit, count, ListIn(data, 316));
    }
    uint32_t isNew = 0;
    if (Bit(Load32(data + kDead), 4))
    {
        Call(ctx, base, object_wake_physics, unit);
        isNew = 1;
    }
    Store32(data + kDead, Load32(data + kDead) & ~0x10u);
    if (!Bit(Load32(data + kDead), 6))
    {
        Call(ctx, base, object_move_following_bodies, unit, isNew);
        return isPlaying;
    }
    // It is dead: after a short time only its body lies there
    const uint32_t ticks = std::min(uint32_t(Load8(data + kDeadTicks)) + 1, kMostTicks);
    Store8(data + kDeadTicks, ticks);
    if (ticks != ToTicks(ctx, Real(kShortTime)))
        return isPlaying;
    Store32(data + kDead, Load32(data + kDead) | kLies);
    Call(ctx, base, object_restart_body, unit, 0u);
    if (Call(ctx, base, object_group_index_get, unit) == kNone)
        return isPlaying;
    // What it wore goes away: the things attached to it that have the mark for that
    for (uint32_t child = Load32(Data(ctx, unit) + 12); child != kNone;)
    {
        const uint32_t childData = Data(ctx, child), next = Load32(childData + 8);
        if (Bit(Load32(childData + 172), 4))
            Call(ctx, base, object_delete, child);
        child = next;
    }
    return isPlaying;
})

// On what does a unit stand? It looks at most once per tick and keeps the answer.
//   In:  r3 the unit's handle; where to put (each may be 0): r6 the material's name and number, r7 the place, r8 and r9 two numbers of the
//        surface
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82360D68, unit_get_ground, {
    constexpr uint32_t kWhen = 13864, kKept = 13868, kHigher = 0x82022DB8, kDeep = 0x82000A3C;  // 0.4; -4
    const uint32_t unit = ctx.r3.u32, materialAt = ctx.r6.u32, placeAt = ctx.r7.u32, firstAt = ctx.r8.u32, secondAt = ctx.r9.u32;
    const uint32_t data = Data(ctx, unit), kept = data + kKept;  // {+4 the object, +8 the material, +16, +20 the numbers, +24 the place}
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    bool isThere = true;
    // Not looked yet in this tick: a line from a bit above its place straight down
    if (Now(ctx) > int32_t(Load32(data + kWhen)))
    {
        const uint32_t start = frame.Address(0), way = frame.Address(16), hit = frame.Address(32);
        Store16(hit + 32, 0xFFFF);
        Store32(data + kWhen, uint32_t(Now(ctx)));
        Call(ctx, base, object_get_origin, unit, start);
        StoreFloat(start + 8, Single(Real(start + 8) + Real(kHigher)));
        WriteVector(way, {Real(kZero), Real(kZero), Real(kDeep)});
        isThere = True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestSight)}, 0u, start, way, kNone, kNone, kNone, hit));
        if (isThere)
        {
            Copy(kept + 24, hit + 8, 12);
            Store16(kept, Load32(hit + 72));
            Store32(kept + 4, Load32(hit + 80));
            Store32(kept + 16, Load32(hit + 60));
            Store32(kept + 20, Load32(hit + 68));
            // On an object, the material is found through the map of ways
            if (const uint32_t object = Load32(hit + 80); object != kNone)
                Store32(kept + 8, Call(ctx, base, pathfinding_surface_find, uint32_t(int32_t(int16_t(Load32(hit + 72)))), object,
                    Load32(hit + 56), Load32(hit + 60), Load32(hit + 68), hit + 8));
            else
            {
                Store16(kept + 8, 0xFFFF);
                Store16(kept + 10, 0xFFFF);
            }
        }
    }
    // Give what the caller wants to know
    if (isThere)
    {
        if (placeAt != 0)
            Copy(placeAt, kept + 24, 12);
        if (firstAt != 0)
            Store32(firstAt, Load32(kept + 16));
        if (secondAt != 0)
            Store32(secondAt, Load32(kept + 20));
        if (materialAt != 0)
        {
            const uint32_t name = Load16(kept + 8), number = Load16(kept + 10);
            Store16(materialAt, name);
            Store16(materialAt + 2, number);
        }
        return ctx.r3.u32;
    }
    // Nothing below: only its own place is known
    if (placeAt != 0)
        Call(ctx, base, object_get_origin, unit, placeAt);
    if (firstAt != 0)
        Store32(firstAt, kNone);
    if (secondAt != 0)
        Store32(secondAt, kNone);
    if (materialAt != 0)
    {
        Store16(materialAt, 0xFFFF);
        Store16(materialAt + 2, 0xFFFF);
    }
    return ctx.r3.u32;
})

// Lets scenery play its usual animation, over and over.
//   In:  r3 the object's handle
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823610A0, scenery_animation_idle, {
    constexpr uint32_t kIsIdle = 1;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    Store32(data + 352, Load32(data + 352) & ~kIsIdle);
    if (Load16(Data(ctx, object) + 336) == 0xFFFF)
        return object;
    // Without animations there is nothing to play
    const uint32_t graph = Load32(ListIn(data, 336) + 124);
    if (graph == kNone)
        return object;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, scenery_animation_begin, object, graph, names::kIdle, 0u, kNone, 0u, 1u);
    // Note that it is only the usual animation, so that others may take its place
    if (True(result))
        Store32(data + 352, Load32(data + 352) | kIsIdle);
    return result;
})

// Begins an animation of a piece of scenery (a flag, a crane, a door).
//   In:  r3 the object's handle; r4 the tag with its animations; r5 the animation's name; r6 at which picture it begins; r7 a unit or
//        cinematic that it belongs to, or -1; r8 1: only once; r9 1: change softly from what it does now
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(82361278, scenery_animation_begin, {
    constexpr uint32_t kOnce = 31, kLoops = 0x4001, kSoftly = 2;
    constexpr uint32_t kPictureSeconds = 0x8202AED4, kPicturesPerSecond = 0x8202AF7C;  // 1/30; 30
    const uint32_t object = ctx.r3.u32, graph = ctx.r4.u32, name = ctx.r5.u32, picture = ctx.r6.u32, belongsTo = ctx.r7.u32;
    const uint32_t mode = ctx.r8.u32, softly = ctx.r9.u32;
    if (object == kNone || graph == kNone || name == 0)
        return 0;
    const uint32_t data = Data(ctx, object);
    if (Load16(data + 336) == 0xFFFF)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t animations = ListIn(data, 336), tag = TagData(Load32(data)), found = frame.Address(0);
    // Another set of animations than the one that it uses now
    if (Load32(animations + 124) != graph && !True(Call(ctx, base, animations_choose_set, animations, graph, Load32(tag + 64), 1u)))
        return 0;
    Call(ctx, base, animation_graph_find_keyed_entry, found, TagData(Load32(animations + 124)), name);
    if (Short(found + 2) < 0)
        return 0;
    const uint32_t bits = ((True(mode) ? kLoops : kOnce) | kSoftly) & ~(True(softly) ? 0u : kSoftly);
    if (!True(Call(ctx, base, animation_start_custom, animations, Load32(found), bits)))
        return 0;
    const double seconds = Single(Single(double(int16_t(picture))) * Real(kPictureSeconds));
    // Go to the picture where it begins
    if (AnimationIsPlaying(animations))
    {
        ctx.f1.f64 = Single(seconds * Real(kPicturesPerSecond));
        Call(ctx, base, animation_state_seek, animations);
    }
    Store32(data + 352, Load32(data + 352) & ~1u);
    Call(ctx, base, object_wake, object);
    Store32(data + 364, belongsTo);
    if (belongsTo != kNone)
    {
        // For a film scene: it is put to the middle of the level, as the animation says where it is
        if (Load32(data + 16) != kNone)
            Call(ctx, base, objects_detach, object);
        if (Bit(Load32(data + 172), 7))
            Call(ctx, base, object_remove_bodies_from_world, object);
        Call(ctx, base, object_move_and_tell, object, kZeroVector, kForward, kUp, 0u, 0u);
        Call(ctx, base, object_wake, object);
        Call(ctx, base, object_set_frozen, object, 0u);
    }
    Call(ctx, base, object_set_fixed_in_physics, object, 1u);
    Call(ctx, base, object_place_with_children, object);
    Call(ctx, base, object_set_active, object);
    return 1;
})

// Puts all things that lie around (weapons, bodies...) into groups of those that are near each other, so that the game can remove some
// where there are too many.
//   In:  r3 {1 if it was done already, +4 how many boxes, then each: +8 .., +12 the group, +16 the box around it (lowest and highest x, y,
//        z)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82363190, recycling_groups_make, {
    constexpr uint32_t kDistance = 0x82F09D00;  // how far apart two groups can be so that they give things to each other (squared)
    const uint32_t groups = ctx.r3.u32;
    if (Load8(groups) != 0)
        return groups;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t outer = frame.Address(0), inner = frame.Address(16);  // searches {the entry, +4 the table, +8 the handle, +12 where}
    const auto Table = [&] { return TlsSlot(ctx, tls::kRecyclingGroups); };
    const auto Next = [&](uint32_t search) {
        // Go through all entries of the table that are in use
        const uint32_t entry = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, entry);
        return entry;
    };

    // Forget the old groups, and put everything into one
    Store8(groups, 1);
    BeginTableSearch(outer + 4, Table());
    while (Next(outer) != 0)
        Call(ctx, base, datum_delete, Table(), Load32(outer + 8));
    Store32(groups + 4, 0);
    const uint32_t first = Call(ctx, base, datum_new, Table());
    if (first == kNone)
        return ctx.r3.u32;
    const uint32_t firstEntry = Group(ctx, first), box = groups + 16;
    Store32(firstEntry + 4, kNone);
    Store16(firstEntry + 2, 0);
    Store32(groups + 4, 1);
    Store32(groups + 12, first);
    for (uint32_t i = 0; i < 24; i += 8)
    {
        StoreFloat(box + i, Real(kLargestDistance));
        StoreFloat(box + i + 4, Real(kLowest));
    }
    // All things that lie around are in one list
    for (uint32_t object = Load32(TlsSlot(ctx, tls::kObjectGlobals) + 8); object != kNone;)
    {
        // In each thing's data: +282 bits (3 it is in a group), +284 the next one, +292 its group, +296 the next in the group
        const uint32_t data = Data(ctx, object);
        Store8(data + 282, Load8(data + 282) & 0xF7);
        Store32(data + 292, kNone);
        Store32(data + 296, kNone);
        const bool hostDecides = IsGuest(ctx) && Load32(data + 208) != kNone;
        if (!hostDecides && Load32(data + 16) == kNone)
        {
            const uint32_t count = Load16(firstEntry + 2), before = Load32(firstEntry + 4);
            Store32(firstEntry + 4, object);
            Store16(firstEntry + 2, count + 1);
            Store32(data + 292, first);
            Store32(data + 296, before);
            Call(ctx, base, real_rectangle3d_enclose_point, box, data + 32);
        }
        object = Load32(Data(ctx, object) + 284);
    }
    if (Load16(firstEntry + 2) == 0)
        Call(ctx, base, datum_delete, Table(), first);
    else
    {
        // Split it, and its parts, until each is small
        Store32(groups + 4, 1);
        Store32(groups + 12, first);
        for (int32_t i = 0; i < int32_t(Load32(groups + 4)); ++i)
            Call(ctx, base, object_groups_split, groups, uint32_t(i));
    }

    // Two groups that are near each other: give each thing to the one whose middle is nearer
    const auto SquareTo = [](const Vector& a, const Vector& b) {
        const double x = Single(a.x - b.x), y = Single(a.y - b.y), z = Single(a.z - b.z);
        return Single(x * x + Single(z * z + Single(y * y)));
    };
    BeginTableSearch(outer + 4, Table());
    for (uint32_t a = Next(outer); a != 0; a = Next(outer))
    {
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(inner + i, Load32(outer + i));
        uint32_t b = Call(ctx, base, data_iterator_next, inner + 4);
        const uint32_t handleA = Load32(outer + 8);
        Store32(inner, b);
        for (; b != 0; b = Next(inner))
        {
            const uint32_t handleB = Load32(inner + 8);
            const auto GiveNearer = [&](uint32_t from, uint32_t to, uint32_t fromHandle, uint32_t toHandle) {
                uint32_t before = kNone;
                for (uint32_t object = Load32(from + 4); object != kNone;)
                {
                    const uint32_t data = Data(ctx, object), next = Load32(data + 296);
                    ctx.r3.u64 = object;
                    const Vector place = ReadVector(data + 32);
                    if (SquareTo(place, ReadVector(to + 8)) < SquareTo(place, ReadVector(from + 8)))
                        Call(ctx, base, object_recycling_group_move, object, before, fromHandle, toHandle);
                    else
                        before = object;
                    object = next;
                }
                ctx.r3.u64 = kNone;
            };
            if (SquareTo(ReadVector(b + 8), ReadVector(a + 8)) < Real(kDistance))
            {
                GiveNearer(a, b, handleA, handleB);
                GiveNearer(b, a, handleB, handleA);
            }
            // A group without things isn't needed any more
            if (Load16(b + 2) == 0)
                Call(ctx, base, datum_delete, Table(), handleB);
        }
        if (Load16(a + 2) == 0)
            Call(ctx, base, datum_delete, Table(), handleA);
    }
    return ctx.r3.u32;
})

// Makes the groups of things that lie around, and a list of those that could be removed.
//   In:  r4 the groups; r6 where to put a 0, or 0
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82363CE8, recycling_groups_prepare, {
    const uint32_t groups = ctx.r4.u32, answer = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, recycling_groups_make, groups);
    Call(ctx, base, recycling_groups_collect_sorted, groups);
    if (answer != 0)
        Store8(answer, 0);
    return 0;
})

// Removes things that lie around in places where the level allows only a few: a script says how many may stay in an area, and until when
// the rest must go.
//   In:  r3 the groups
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82364208, recycling_areas_update, {
    constexpr uint32_t kBoxSize = 68, kMostGroups = 128, kGroupStep = 32;
    const uint32_t groups = ctx.r3.u32;
    if (Load32(TlsSlot(ctx, tls::kRecyclingVolumes)) == kNone)
        return groups;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t center = frame.Address(8), corner = frame.Address(24), kinds = frame.Address(40), matrix = frame.Address(64);
    Call(ctx, base, recycling_groups_make, groups);
    Call(ctx, base, recycling_groups_collect_sorted, groups);
    if (int32_t(Load32(groups + 4)) <= 0)
        return ctx.r3.u32;
    const int32_t now = Now(ctx);
    for (uint32_t area = Load32(TlsSlot(ctx, tls::kRecyclingVolumes)); area != kNone;)
    {
        // {.., +4 the next one, +8 which box in the level, +12 how many may stay, +16 until when}
        const uint32_t entry = TlsSlot(ctx, tls::kRecyclingVolumes) + area * 20 + 8, next = Load32(entry + 4), which = Load32(entry + 8);
        const uint32_t box = Load32(Load32(kScenario) + 612) + which * kBoxSize;
        const int32_t most = int32_t(Load32(entry + 12)), left = int32_t(Load32(entry + 16) - uint32_t(now));

        // Looks at one area: where is it, and what lies in it?
        const auto Update = [&] {
            if (!True(Call(ctx, base, attachment_get_world_matrix, box, matrix)))
                return;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(corner + i, Single(Real(box + 48 + i) * Real(kHalf)));
            Call(ctx, base, matrix4x3_transform_point, matrix, corner, center);
            const double size = Real(box + 60);
            if (int32_t(Load32(groups + 4)) >= int32_t(kMostGroups))
                return;
            const uint32_t group = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kRecyclingGroups));
            if (group == kNone)
                return;
            // A new group for what is in this box
            // Its box is a cube around the middle, as high as the area
            const uint32_t entryNew = Group(ctx, group), count = Load32(groups + 4), listed = groups + 8 + count * kGroupStep;
            const Vector c = ReadVector(center);
            Store32(groups + 4, count + 1);
            Store32(listed + 4, group);
            Store16(entryNew + 2, 0);
            Store32(entryNew + 4, kNone);
            Copy(entryNew + 8, center, 12);
            StoreFloat(listed + 8, Single(c.x - size));
            StoreFloat(listed + 12, Single(c.x + size));
            StoreFloat(listed + 16, Single(c.y - size));
            StoreFloat(listed + 20, Single(c.y + size));
            StoreFloat(listed + 24, Single(c.z - size));
            StoreFloat(listed + 28, Single(c.z + size));
            for (int32_t i = 0; i < int32_t(count); ++i)
            {
                // Do the boxes touch each other? Then look at all things in the other group
                const uint32_t other = groups + 8 + uint32_t(i) * kGroupStep;
                bool touches = true;
                for (uint32_t k = 8; k < 32; k += 8)
                {
                    const double low = Real(listed + k), low2 = Real(other + k), high = Real(listed + k + 4), high2 = Real(other + k + 4);
                    if ((low > low2 ? low : low2) > (high > high2 ? high2 : high))
                        touches = false;
                }
                if (!touches)
                    continue;
                uint32_t before = kNone;
                for (uint32_t object = Load32(Group(ctx, Load32(other + 4)) + 4); object != kNone;)
                {
                    const uint32_t data = Data(ctx, object), nextObject = Load32(data + 296);
                    if (True(Call(ctx, base, marker_volume_contains_point, Load32(entry + 8), data + 32)))
                        Call(ctx, base, object_recycling_group_move, object, before, Load32(data + 292), group);
                    else
                        before = object;
                    object = nextObject;
                }
            }

            // How many are too many? Remove them one after the other until the time is over
            int32_t tooMany = Short(entryNew + 2);
            if (tooMany <= most)
                return;
            tooMany -= most;
            Store32(kinds, 0);
            Store32(kinds + 4, 1);
            Store32(kinds + 8, 3);
            if (left > 0)
            {
                if (left < tooMany)
                    tooMany = tooMany / left;
                else if (left > tooMany)
                    tooMany = now % (left / tooMany) == 0 ? 1 : 0;
                else
                    tooMany = 1;
            }
            // First those that nobody will miss
            for (uint32_t kind = 0; tooMany > 0 && kind < 3;)
            {
                const uint32_t object = Call(ctx, base, garbage_choose_oldest, Load32(kinds + kind * 4), entryNew, now);
                if (object == kNone)
                {
                    ++kind;
                    continue;
                }
                Call(ctx, base, object_wake_neighbors, object, 0u);
                Call(ctx, base, object_delete_at_once, Call(ctx, base, object_recycling_candidate_set, object, 0u, kNone));
                --tooMany;
            }
        };
        Update();
        if (left <= 0)
        {
            // Put it back into the list of areas that nobody uses
            const uint32_t areas = TlsSlot(ctx, tls::kRecyclingVolumes);
            Call(ctx, base, linked_entry_move, area, areas, areas + 4);  // its time is over
        }
        area = next;
    }
    return ctx.r3.u32;
})

// Draws the leaves that fall from one tree or bush. Each is a small bent shape of twelve corners that flutters.
//   In:  r3 which tree (leaf system); r4 in which pass (only 5)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236A5D8, leaf_system_draw, {
    constexpr uint32_t kPass = 5, kIsThere = 1;
    // Where the corners are, from -1 to 1 (x is 0), and which corners the 14 triangles have
    constexpr uint32_t kLow = 0x82058BB4, kHigh = 0x82058BB0, kMiddle = 0x82032938;  // -0.34; 0.32; -1
    constexpr uint32_t kSmall = 0x82035544, kTwo = 0x820242D8, kFlutter = 0x8202B10C;  // 0.02; 2; 0.15
    constexpr uint32_t kCorners[12][2] = {{kLow, kMiddle}, {kHigh, kMiddle}, {kMiddle, kLow}, {kLow, kLow}, {kHigh, kLow}, {kOne, kLow},
                                          {kMiddle, kHigh}, {kLow, kHigh}, {kHigh, kHigh}, {kOne, kHigh}, {kLow, kOne}, {kHigh, kOne}};
    constexpr uint8_t kTriangles[42] = {0, 2, 3, 3, 1, 0, 3, 4, 1, 1, 4, 5, 2, 6, 3, 3, 6, 7, 7, 8, 3,
                                        3, 8, 4, 4, 8, 5, 5, 8, 9, 6, 10, 7, 7, 10, 8, 8, 10, 11, 11, 9, 8};
    constexpr uint32_t kShape = 0x827372E4, kShapes = 0x82001D00, kVertexSize = 32;
    const uint32_t which = ctx.r3.u32, pass = ctx.r4.u32;
    if (pass != kPass)
        return which;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2176);
    const uint32_t texture = frame.Address(4), matrix = frame.Address(384), place = frame.Address(424), corners = frame.Address(448);
    const uint32_t vertices = frame.Address(592);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const uint32_t system = Load32(TlsSlot(ctx, tls::kLeafSystems) + 68) + (which & 0xFFFF) * kLeafSystemSize, tag = TagData(Load32(system + 8));
    Call(ctx, base, leaf_system_find_light, which);

    uint32_t isReady = 1, currentKind = kNone, seed = 0, seedOfSize = kRandomPlus;
    bool isFirst = true;
    for (uint32_t i = 0; i < kLeafCount; ++i, seed += kLeafSize * 65536 + 2891, seedOfSize += 0x78A774CF)
    {
        // {the place (three short numbers), +6 bits, +7 its kind, .., +16 how it is turned, .., +24 its picture}
        const uint32_t leaf = system + 12 + i * kLeafSize;
        ctx.r3.u64 = leaf + 16;  // (a leftover)
        if ((Load8(leaf + 6) & kIsThere) == 0)
            continue;
        double left = zero, right = one, top = zero, bottom = one, size = Real(kSmall);
        uint32_t random = seed;
        Call(ctx, base, quaternion_shorts_to_matrix, leaf + 16, matrix);
        Call(ctx, base, bounds_dequantize_point, leaf, system + 2316, place);
        if (isFirst)
        {
            isFirst = false;
            isReady = Call(ctx, base, leaf_system_prepare_drawing, which) & 0xFF;
        }
        if (isReady == 0)
            continue;
        // How large it is: always the same for the same leaf
        const uint32_t kind = Load8(leaf + 7);
        int32_t part = 0, picture = 0;
        if (int32_t(kind) < int32_t(Load32(tag + 76)))
        {
            const uint32_t entry = Load32(tag + 80) + kind * 60;
            const double least = Real(entry + 12);
            part = Load16(entry);
            if (least != zero && Real(entry + 16) != zero)
            {
                random = seedOfSize;
                size = Single(Single(Single(double(seedOfSize >> 16)) * Real(kRandomToUnit)) * Single(Real(entry + 16) - least) + least);
            }
        }
        if (const uint32_t bitmap = Load32(tag + 20); bitmap != kNone)
            if (const uint32_t bitmapData = TagData(bitmap); int32_t(Load32(bitmapData + 96)) > 0)
            {
                const int32_t count = int32_t(Load32(bitmapData + 96));
                if (int32_t(Load32(bitmapData + 84)) > 0)
                    if (const uint32_t parts = Load32(bitmapData + 88); part < int32_t(Load32(parts + 52)))
                    {
                        // Which part of the picture shows this kind
                        const uint32_t entry = Load32(parts + 56) + uint32_t(part) * 32;
                        picture = Short(entry);
                        left = Real(entry + 8);
                        right = Real(entry + 12);
                        top = Real(entry + 16);
                        bottom = Real(entry + 20);
                    }
                if (kind != currentKind)
                {
                    currentKind = kind;
                    Store32(texture, kNone);
                    const int32_t wanted = picture > 0 ? picture : 0;
                    Call(ctx, base, bitmap_get_image_texture, bitmap, wanted < count ? wanted : count, texture, frame.Address(368), 0u);
                    Call(ctx, base, device_choose_texture, 0u, texture);
                    Call(ctx, base, device_set_texture_clamp, 0u, 1u, 1u, 1u);
                    if (Load32(kSamplerSettings) != 2)
                    {
                        const uint32_t device = Load32(kGraphicsDevice);
                        Store32(kSamplerSettings, 2);
                        Call(ctx, base, texture_set_filter_mode, device, 0u, 2u, 2u);
                    }
                }
            }

        // The corners' places in the picture {.., +12 across, +16 down}
        const double wide = Single(right - left), high = Single(bottom - top);
        for (uint32_t k = 0; k < 42; ++k)
        {
            const uint32_t* const corner = kCorners[kTriangles[k]];
            const uint32_t vertex = vertices + k * kVertexSize;
            StoreFloat(vertex + 12, Single(Single(Single(Real(corner[0]) + one) * wide) * half + left));
            StoreFloat(vertex + 16, Single(Single(Single(Real(corner[1]) + one) * high) * half + top));
        }
        // And in the level: each corner is bent a bit to the front or back
        for (uint32_t k = 0; k < 12; ++k)
        {
            const uint32_t corner = corners + k * 12;
            random = random * kRandomTimes + kRandomPlus;
            StoreFloat(corner + 8, Single(Real(kCorners[k][1]) * size));
            StoreFloat(corner + 4, Single(Real(kCorners[k][0]) * size));
            const double bent = Single(Single(double(random >> 16)) * Real(kRandomToUnit));
            StoreFloat(corner, Single(Single(Single(bent * Real(kTwo) - one) * size) * Real(kFlutter) + Single(zero * size)));
        }
        Call(ctx, base, matrix4x3_transform_points, matrix, 12u, corners, corners);
        for (uint32_t k = 0; k < 42; ++k)
            Copy(vertices + k * kVertexSize, corners + kTriangles[k] * 12u, 12);
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kGraphicsDevice), 0u);
        const uint32_t shape = Load32(kShape);
        const uint32_t count = Load32(kShapes + shape * 8) * 14 + Load32(kShapes + 4 + shape * 8);
        Call(ctx, base, device_draw_corners_now, Load32(kGraphicsDevice), shape, count, vertices, kVertexSize);
    }
    return ctx.r3.u32;
})

// Lets a new leaf fall from a tree when it is time: at a random place, turned by chance, and of a random kind.
//   In:  r3 which tree (leaf system {.., +8 its tag, +12 64 leaves, .., +2316 the box around them, .., +2340 the middle, .., +2356 how long
//        until the next leaf, +2360 how likely all kinds are together}); f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236AC90, leaf_system_add_leaf, {
    constexpr uint32_t kMinusOne = 0x82032938, kMostTurn = 0x820589E8, kAngle = 0x82000CA0;
    const uint32_t which = ctx.r3.u32, system = Load32(TlsSlot(ctx, tls::kLeafSystems) + 68) + (which & 0xFFFF) * kLeafSystemSize;
    const uint32_t tag = TagData(Load32(system + 8));
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), left = Single(Real(system + 2356) - ctx.f1.f64);
    StoreFloat(system + 2356, left);
    if (left > zero || !(Real(system + 2360) > zero))
        return which;
    uint32_t leaf = system + 12, i = 0;
    for (; i < kLeafCount && (Load8(leaf + 6) & 1) != 0; ++i)
        leaf += kLeafSize;
    if (i == kLeafCount)
        return which;
    GuestFrame frame(ctx, base, 160);
    const uint32_t vector = frame.Address(0), place = frame.Address(16);
    Store8(leaf + 6, Load8(leaf + 6) | 1);

    const uint32_t kSeed = h3::hooks::LocalRandomSeedAddress();  // the shared one, a thread's own off the main thread
    // Somewhere around the middle
    Copy(place, system + 2340, 12);
    const uint32_t direction = RandomDirection(kSeed);
    const double size = Real(tag + 60), away = Single(NextRandomUnit(kSeed) * size);
    for (uint32_t k = 0; k < 12; k += 4)
        StoreFloat(place + k, Single(Real(direction + k) * away + Real(place + k)));
    Call(ctx, base, point_quantize_in_box, leaf, system + 2316, place);

    // How it is turned, and around which axis it spins
    const double most = Real(kMostTurn);
    Copy(place, RandomDirection(kSeed), 12);
    ctx.f1.f64 = most;
    Call(ctx, base, vector_turn_away, place, 0u, place);
    const Vector axis = ReadVector(place);
    StoreFloat(vector, Single(axis.y - Single(axis.z * zero)));
    StoreFloat(vector + 4, Single(Single(axis.z * zero) - axis.x));
    StoreFloat(vector + 8, Single(axis.x * zero - Single(axis.y * zero)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, vector);
    Store32(leaf + 12, Call(ctx, base, vector3d_pack, vector));
    Store32(leaf + 8, Call(ctx, base, vector3d_pack, place));
    const double angle = ppc::LoadDouble(kAngle);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    WriteVector(place, {Single(sine * axis.x), Single(axis.y * sine), Single(axis.z * sine)});
    StoreFloat(place + 12, Single(ctx.f1.f64));
    Call(ctx, base, quaternion_normalize_pack_shorts, leaf + 16, place);
    Store8(leaf + 7, 0);
    Store16(leaf + 32, 0);
    Store16(leaf + 34, 0);

    // Its kind: each has a number that says how likely it is
    const uint32_t random = NextRandom(kSeed) >> 16;
    double chance = Single(Single(Single(double(random)) * Real(kRandomToUnit)) * Real(system + 2360));
    const int32_t kinds = int32_t(Load32(tag + 76));
    for (int32_t k = 0; k < kinds; ++k)
    {
        const uint32_t kind = Load32(tag + 80) + uint32_t(k) * 60;
        if (chance < Real(kind + 4))
        {
            Store8(leaf + 7, uint32_t(k));
            StoreFloat(leaf + 24, Real(kind + 48));
            break;
        }
        chance = Single(chance - Real(kind + 4));
    }

    // Where it flies: never up
    Copy(vector, RandomDirection(kSeed), 12);
    if (const uint32_t kind = Load8(leaf + 7); int32_t(kind) < int32_t(Load32(tag + 76)))
        if (const double heavy = Real(Load32(tag + 80) + kind * 60 + 8); heavy > zero)
            StoreFloat(vector + 8, Single(Real(vector + 8) - heavy));
    if (Real(vector + 8) > zero)
        StoreFloat(vector + 8, Single(Real(vector + 8) * Real(kMinusOne)));
    const Vector way = ReadVector(vector);
    const double length = Single(std::sqrt(Single(way.z * way.z + Single(way.y * way.y + Single(way.x * way.x)))));
    if (!(std::fabs(length) < Real(kAlmostNothing)))
    {
        const double scale = Single(Real(kOne) / length);
        WriteVector(vector, {Single(scale * way.x), Single(way.y * scale), Single(scale * way.z)});
    }
    Store32(leaf + 28, Call(ctx, base, vector3d_pack, vector));
    // When the next one falls
    const double unit = NextRandomUnit(kSeed), least = Real(tag + 24);
    StoreFloat(system + 2356, Single(Single(Real(tag + 28) - least) * unit + least));
    return ctx.r3.u32;
})
