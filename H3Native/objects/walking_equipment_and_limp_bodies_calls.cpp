// How characters move on the ground and how dead bodies fall: turning to where one looks, jumping, taking out equipment such as a shield,
// and becoming a limp body, lying still, or flying through the air again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C1638, animation_channel_is_first);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820DA3D8, object_follow_early_mover);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DCD80, animation_state_pair_export);
H3_GAME_FUNCTION(820DD308, animation_state_pair_equal);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E6440, biped_update_walk_side);
H3_GAME_FUNCTION(820E6660, object_turn_to_direction);
H3_GAME_FUNCTION(820E6800, biped_reset_aiming);
H3_GAME_FUNCTION(820E6C18, biped_plan_and_move);
H3_GAME_FUNCTION(820E8418, object_has_mode_animation);
H3_GAME_FUNCTION(820E8C70, biped_move);
H3_GAME_FUNCTION(820E8FE8, object_aim_animations_update);
H3_GAME_FUNCTION(820EE690, biped_push_out_of_ground);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCD70, object_time_to_hit);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821206A0, animation_choose_transition);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(821215C8, object_animation_find_current);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(821B9B38, game_has_room_for_more);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821EC898, matrix4x3_from_vector_to_vector);
H3_GAME_FUNCTION(82254858, body_update_all_parts);
H3_GAME_FUNCTION(8225DC48, object_find_body_of_node);
H3_GAME_FUNCTION(822FB898, animation_channel_get_primary_keyframe_time);
H3_GAME_FUNCTION(822FB998, animation_channel_get_duration);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(82320230, object_set_display_part);
H3_GAME_FUNCTION(823202D0, object_note_pose);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(8232F940, object_leave_carrier);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82345970, object_place_near);
H3_GAME_FUNCTION(82346538, object_hit_touched_surface);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354B38, object_set_planar_forward);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(82361B20, object_get_keyframe_state);
H3_GAME_FUNCTION(8237F460, unit_create_equipment_in_hand);
H3_GAME_FUNCTION(82380C30, unit_take_out_equipment);
H3_GAME_FUNCTION(82380DA8, unit_throw_equipment);
H3_GAME_FUNCTION(82382FB0, biped_limit_turn);
H3_GAME_FUNCTION(82383248, biped_update_turning);
H3_GAME_FUNCTION(82384050, biped_note_movement);
H3_GAME_FUNCTION(82384620, biped_check_landing_effect);
H3_GAME_FUNCTION(823846F8, animation_name_get_kind);
H3_GAME_FUNCTION(82384780, unit_update_idle);
H3_GAME_FUNCTION(823870A0, motor_dead_begin_falling);
H3_GAME_FUNCTION(82387330, ragdoll_update_joints);
H3_GAME_FUNCTION(82387480, motor_dead_become_limp);
H3_GAME_FUNCTION(82387A90, motor_dead_update_falling);
H3_GAME_FUNCTION(82387F50, limp_body_turn_over);
H3_GAME_FUNCTION(823884D0, limp_body_push);
H3_GAME_FUNCTION(82388668, motor_dead_begin_rest);
H3_GAME_FUNCTION(82388740, motor_dead_note_center);
H3_GAME_FUNCTION(82388820, limp_body_note_ground);
H3_GAME_FUNCTION(82388960, motor_dead_choose_animation);
H3_GAME_FUNCTION(82388D68, motor_dead_set_airborne);
H3_GAME_FUNCTION(82389468, vehicle_update_rest);
H3_GAME_FUNCTION(82389770, unit_begin_after_physics);
H3_GAME_FUNCTION(82389930, biped_find_upper_side);
H3_GAME_FUNCTION(82389E20, counted_flag_3_set);
H3_GAME_FUNCTION(82389EA0, motor_dead_is_airborne);
H3_GAME_FUNCTION(82389F80, object_timer_running_under_two_seconds);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);  // sends an event to the other consoles
H3_GAME_FUNCTION(824739B8, first_person_start_movement);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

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
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;
    constexpr uint32_t kUsual = 226;                          // the name of an animation "for any" weapon or way of moving
    constexpr uint32_t kTenth = 0x82022DBC;                   // 0.1
    constexpr uint32_t kThird = 0x820340AC;                   // 0.33: the part of an angle that one tick may turn at most
    constexpr uint32_t kMostlySame = 0x82028FCC;              // 0.98
    constexpr uint32_t kTwo = 0x820242D8, kBlend = 0x8202AEE0;  // 2; 0.27 seconds
    constexpr uint32_t kDownTime = 0x82035D3C;                // 0.18 seconds
    // Three switches for tests: dead bodies get no push when they become limp, are marked, or never become limp
    constexpr uint32_t kMarkLimp = 0x828C443A, kNeverLimp = 0x828C443B;
    constexpr uint32_t kInWalk = 988;                         // the name of an animation for falling a bit while it walks
    // What a dead body does
    constexpr uint32_t kFalls = 0, kIsLimp = 1, kIsAtRest = 2;
    // Bits of a dead character's state +8
    constexpr uint32_t kWasPushed = 1, kFellOnce = 2, kStays = 4, kIsNew = 16;

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        return ppc::Fctiwz(Single(TicksPerSecond(ctx) * seconds + Real(kHalf)));
    }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }

    using namespace h3::native::cseries::vectors;

    double Length(uint32_t at)
    {
        const double x = Real(at), y = Real(at + 4), z = Real(at + 8);
        return Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    }
    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }
    // The weapon in a unit's first hand, or -1
    uint32_t WeaponInHand(uint32_t data)
    {
        const int32_t slot = Byte(data + 602);
        return slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
    }
    // Does an object hang on something that keeps it from moving by itself? (Only things with bit 26 let it)
    bool HangsFast(const PPCContext& ctx, uint32_t data)
    {
        for (uint32_t parent = Load32(data + 16); parent != kNone;)
        {
            const uint32_t parentData = Data(ctx, parent);
            if (!Bit(Load32(parentData + 4), 26))
                return true;
            parent = Load32(parentData + 16);
        }
        return false;
    }
    uint32_t BodyData(uint32_t body) { return Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144; }
    // Which part of a body is its main one, or -1
    int32_t MainPart(uint32_t physics)
    {
        const int32_t part = Byte(physics + 12);
        return part >= 0 && part < int32_t(Load32(physics + 36)) ? part : -1;
    }

    // Turns a direction by an angle: around "up" if the character can walk on walls, else flat on the ground. Returns how far it then is
    // from "look", as a number that is positive on its left side
    double Turn(PPCContext& ctx, uint8_t* base, uint32_t what, uint32_t up, bool onWalls, double sine, double cosine, const Vector& look)
    {
        if (onWalls)
        {
            ctx.f1.f64 = sine;
            ctx.f2.f64 = cosine;
            Call(ctx, base, vector3d_rotate_about_axis, what, up);
            const Vector w = ReadVector(what), u = ReadVector(up);
            const double x = Single(look.y * w.z - Single(w.y * look.z)), y = Single(w.x * look.z - Single(look.x * w.z));
            const double z = Single(look.x * w.y - Single(look.y * w.x));
            return Single(u.x * x + Single(u.z * z + Single(u.y * y)));
        }
        const double x = Real(what), y = Real(what + 4), newY = Single(y * cosine + Single(x * sine));
        const double newX = Single(x * cosine - Single(y * sine));
        StoreFloat(what, newX);
        StoreFloat(what + 4, newY);
        return Single(newY * look.x - Single(look.y * newX));
    }
}

// Creates a piece of equipment (a shield, a mine...) at a character's hand and lets it hold that.
//   In:  r3 the unit's handle; r4 the equipment's tag; r5 where to put its handle, or 0
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(8237F460, unit_create_equipment_in_hand, {
    constexpr uint32_t kHand = 225, kLevel = 4;  // the name of a place on both models; a bit
    constexpr uint32_t kHolds = 2, kFailed = 3;
    const uint32_t unit = ctx.r3.u32, tag = ctx.r4.u32, out = ctx.r5.u32, data = Data(ctx, unit), motor = ListIn(data, 362);
    GuestFrame frame(ctx, base, 912);
    const uint32_t owner = frame.Address(0), matrix = frame.Address(16), description = frame.Address(80), marker = frame.Address(480);
    const uint32_t handMatrix = frame.Address(536), inverse = frame.Address(592), place = frame.Address(656);
    // Whose is it?
    Store32(owner + 4, unit);
    Store32(owner, Load32(data + 380) != kNone ? Load32(data + 380) : Load32(data + 384));
    Store32(owner + 8, 0);
    Store8(owner + 8, Load32(data + 376));
    Call(ctx, base, object_description_begin, description, tag, unit, owner);
    Store32(description + 24, Load32(description + 24) | kLevel);
    const uint32_t model = TagData(Load32(TagData(tag) + 64));
    Call(ctx, base, object_markers_get, unit, kHand, marker, 1u, 0u);
    const uint32_t isMirrored = Load32(description + 24) & 1, bone = Load16(marker), render = Load32(model + 12);

    // Does its model have a place of the same name? Then both places must come together
    uint32_t places = 0;
    if (render != kNone)
        for (int32_t i = 0; i < int32_t(Load32(TagData(render) + 60)); ++i)
            if (const uint32_t entry = Load32(TagData(render) + 64) + uint32_t(i) * 16; Load32(entry) == kHand)
            {
                places = entry;
                break;
            }
    if (places != 0 && int32_t(Load32(places + 4)) > 0)
    {
        // {.., +2 on which bone, +4 the place, +16 how it is turned, +32 how large}; bones of 96 bytes {.., +12 the place, +24 how it is
        // turned}
        const uint32_t entry = Load32(places + 8), node = Load8(entry + 2);
        Store16(place, node);
        Call(ctx, base, matrix4x3_from_point_and_quaternion, place + 4, entry + 4, entry + 16);
        const uint32_t nodeData = Load32(TagData(render) + 52) + node * 96;
        Call(ctx, base, matrix4x3_from_point_and_quaternion, matrix, nodeData + 12, nodeData + 24);
        Call(ctx, base, matrix4x3_multiply, matrix, place + 4, place + 56);
        StoreFloat(place + 108, Real(entry + 32));
        if (isMirrored != 0)
            for (uint32_t i = 72; i <= 80; i += 4)
                StoreFloat(place + i, -Real(place + i));
        Call(ctx, base, matrix4x3_inverse, place + 56, inverse);
        Call(ctx, base, matrix4x3_multiply, handMatrix, inverse, matrix);
        Copy(description + 40, matrix + 4, 12);
        Copy(description + 52, matrix + 28, 12);
        Copy(description + 28, matrix + 40, 12);
    }
    else
    {
        // No: put it where the hand is, and let it look where the unit looks
        Copy(description + 40, Data(ctx, unit) + 424, 12);
        Call(ctx, base, vector3d_normalize, Call(ctx, base, vector3d_perpendicular, description + 40, description + 52));
        Copy(description + 28, marker + 96, 12);
    }
    const uint32_t equipment = Call(ctx, base, object_new, description);
    if (equipment == kNone)
    {
        Store8(motor + 6, kFailed);
        return 0;
    }
    Call(ctx, base, object_attach_to_bone, unit, equipment, bone);
    Store32(motor + 12, equipment);
    if (out != 0)
        Store32(out, equipment);
    Store8(motor + 6, kHolds);
    return 1;
})

// Takes out the equipment that a character carries: counts one use, or takes an older one of the same kind back first, then creates it.
//   In:  r3 the unit's handle; r4 1: an older one that lies near may be taken back
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82380C30, unit_take_out_equipment, {
    const uint32_t unit = ctx.r3.u32, mayTakeBack = ctx.r4.u32, data = Data(ctx, unit), motor = ListIn(data, 362);
    GuestFrame frame(ctx, base, 176);
    const uint32_t found = frame.Address(0);
    const auto IsAllowed = [&] {
        // It was allowed when the movement of the arm began
        if (Load8(motor + 7) != 0)
            return true;
        // Something that it carries: if its kind can be used at all, count one use more
        if (const uint32_t carried = Load32(data + 640); carried != kNone)
        {
            const uint32_t carriedData = Data(ctx, carried);
            if (Load16(TagData(Load32(carriedData)) + 436) == 0)
                return false;
            Store8(carriedData + 380, Load8(carriedData + 380) + 1);
            return true;
        }
        if (!True(mayTakeBack))
            return false;
        // Otherwise look around itself, twice as far as its own size
        ctx.f1.f64 = Single(Real(data + 44) * Real(kTwo));
        const int32_t count = int16_t(Call(ctx, base, objects_find_near, 3u, 8u, data + 28, data + 32, 0u, found, 32u));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t other = Load32(found + uint32_t(i) * 4), otherData = Data(ctx, other);
            // Only one of the same kind that it has put there itself. That one goes away, and a new one takes its place
            if (Load32(otherData) != Load32(motor + 16) || Load32(otherData + 368) != unit)
                continue;
            ctx.r3.u64 = other;
            if (other == kNone)
                return false;
            Call(ctx, base, object_delete, other);
            return true;
        }
        return false;
    };
    if (IsAllowed())
        // The new one is in its hand first
        if (const uint32_t tag = Load32(motor + 16); tag != kNone)
            return Call(ctx, base, unit_create_equipment_in_hand, unit, tag, 0u);
    return ctx.r3.u32;
})

// Lets a character use its equipment: with a movement of its arm, or at once if it has no time for that.
//   In:  r3 the unit's handle; r4 what {the action, +4 the equipment's tag, +8 1: end such a movement first, +9 1: at once, +10 1: it may
//        take back an older one, +12 and +24 where and in which direction}
//   Out: r3 = 1 if the movement began
H3_REPLACE_INT(823811E8, action_equipment_begin, {
    constexpr uint32_t kTask = 31, kUses = 57, kBusy = 56, kArms = 47, kReason = 28;  // a task; three actions; for the computer's friends
    constexpr uint32_t kSeatAllows = 5, kSeatForbids = 11;                            // bits of a seat
    constexpr uint32_t kPlayerEvent = 15;
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32, data = Data(ctx, unit), motor = ListIn(data, 362);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t task = frame.Address(16), scratch = frame.Address(0), event = frame.Address(8);
    const auto Does = [&](uint32_t action) { return True(Call(ctx, base, unit_does_action, unit, action)); };

    // May it? Not with a heavy weapon in its hands, not while its hands are busy, and not in every seat
    const auto MayUse = [&] {
        if (Load8(data + 154) != 0)
            return false;
        if (const uint32_t weapon = WeaponInHand(data); weapon != kNone)
        {
            const uint32_t weaponData = Data(ctx, weapon), tag = TagData(Load32(weaponData));
            const bool isHeavy = !Bit(Load32(tag + 432), 1) && Bit(Load32(tag + 428), 6);
            if (isHeavy || uint32_t(Short(weaponData + 384) - 5) <= 5)
                return false;
        }
        // Its hands are busy
        if ((Load8(data + 372) & 1) != 0 && Load8(what + 9) == 0)
            return false;
        if (Does(kBusy))
            return false;
        const uint32_t vehicle = Load32(data + 16);
        const int32_t seat = Short(data + 582);
        // Somebody who sits in something: the seat decides
        if (vehicle == kNone || seat == -1)
            return true;
        const uint32_t bits = Load32(Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + uint32_t(seat) * 228);
        return Bit(bits, kSeatAllows) && !Bit(bits, kSeatForbids);
    };
    if (!MayUse())
        return 0;
    // The same movement goes on already: end it first, if that is wanted
    if (Load8(what + 9) == 0 && Load8(what + 8) != 0 && Does(kUses))
    {
        if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, kUses); slot != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    }
    if (Load8(what + 9) != 0)
    {
        // At once
        // No movement: throw what is in the hand, then the new one
        Call(ctx, base, unit_begin_plain_task, unit, kArms);
        if (Does(kUses))
            Call(ctx, base, unit_throw_equipment, unit, 1u, 0u, 0u);
        Store8(motor + 6, 1);
        Store8(motor + 8, 0);
        Store8(motor + 7, 0);
        Store32(motor + 16, Load32(what + 4));
        Call(ctx, base, unit_take_out_equipment, unit, uint32_t(Load8(what + 10)));
        Call(ctx, base, unit_throw_equipment, unit, 0u, what + 12, what + 24);
        return 0;
    }
    if (Does(kUses))
        return 0;
    // With a movement of the arm
    Store8(task, 0);
    Store8(task + 1, 0);
    Call(ctx, base, unit_begin_plain_task, unit, kArms);
    Store8(task, 1);
    Store32(task + 8, Load32(what));
    Store32(task + 4, kTask);
    if (Call(ctx, base, motor_submit_task, unit, task) == 0)
        return 0;

    // Note at which tick of the movement it takes it out, and when the movement ends
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, Load32(what)),
        animation = Call(ctx, base, object_get_definition_of_record, unit, slot);
    Call(ctx, base, animation_channel_get_duration, animation);
    const double length = ctx.f1.f64;
    Call(ctx, base, animation_channel_get_primary_keyframe_time, animation);
    const double when = ctx.f1.f64;
    Store8(motor + 6, 1);
    Store8(motor + 8, 0);
    Store32(motor + 16, Load32(what + 4));
    Store8(motor + 7, Load8(what + 8));
    Store8(motor + 10, uint32_t(ToTicks(ctx, length)));
    Store8(motor + 9, when < Real(kZero) ? 0u : uint32_t(ToTicks(ctx, when)));
    if (Load32(data + 16) == kNone)
    {
        Call(ctx, base, unit_stop_zoom, unit, 0u);  // look normally again, not through the sight
        Call(ctx, base, first_person_start_movement, unit, WeaponInHand(Data(ctx, unit)), kReason, 0u);
    }
    // In a game with others: tell them
    const uint32_t tag = Load32(motor + 16);
    Store32(event, unit);
    const uint32_t gameKind = uint32_t(Byte(TlsSlot(ctx, kGame) + 20) - 4);
    if (gameKind > 1 || True(Call(ctx, base, game_is_playback)) || tag == kNone || !True(Call(ctx, base, object_get_consoles_to_tell, unit, 1u,
        scratch)))
        return 1;
    const uint32_t others = Load32(scratch);
    Store16(scratch, 1);
    Store32(scratch + 4, tag);
    Call(ctx, base, simulation_event_send, kPlayerEvent, ctx.r4.u32, event, others, 8u, scratch, Load32(kEventKindEquipment));
    return 1;
})

// Lets a character jump up from the ground.
//   In:  r3 the unit's handle; r4 how {.., +1 a byte for the animation, +8 the weapon's name, +12 1: a jump while it moves fast, +13 1:
//        turn to +16 first}
//   Out: r3 = 2 if it jumps, 0 if not
H3_REPLACE_INT(82382248, motor_task_biped_ground_jump_begin, {
    constexpr uint32_t kFloats = 6, kJump = 76, kFastJump = 477, kBits = 29, kJumps = 2;
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, unit);
    // Not from a place where it is pushed, and not while it floats
    if (Load16(ListIn(data, 358) + 32) == 1 || Load8(data + 1218) == kFloats)
        return 0;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(4), kBits);              // the ninth and the tenth value, which have no registers
    Store8(frame.Address(15), Load8(how + 1));
    ctx.f1.f64 = Real(kTenth);
    if (Call(ctx, base, unit_begin_task_with_animation, unit, 1u, Load32(how + 8), kUsual, Load8(how + 12) != 0 ? kFastJump : kJump, 0u, 1u,
        0u) == 0) return 0;
    if (Load8(how + 13) != 0)
        Call(ctx, base, object_set_planar_forward, unit, how + 16);
    // What this number is for isn't known
    if (Load8(how + 12) != 0)
        StoreFloat(Data(ctx, unit) + 1704, Real(kHalf));
    return kJumps;
})

// Turns a character on the ground: at once while it walks; while it stands, it begins a turning step when it looks too far to the side.
//   In:  r3 the unit's handle; r4 what it does {.., +4 is changed to 15 or 16, a step to the left or the right}. In its data: +96 forward,
//        +108 up, +400 where it looks, +508 how fast it wants to go, +1376 how much of the turn is left over
//   Out: r3 = 1, or 0 if it has another way of moving
// (name unconfirmed)
H3_REPLACE_INT(82383248, biped_update_turning, {
    constexpr uint32_t kTurnsLeft = 16, kTurnsRight = 15, kMovesByItself = 136, kStepsAlready = 71;  // names of animations
    constexpr uint32_t kBehind = 0x82000A50, kUsualLimit = 0x82028BEC, kSlow = 0x8203AA78;             // -0.9; 0.99; 0.001
    constexpr uint32_t kFarLimit = 0x82000988, kFarLeft = 0x82058A60, kFarRight = 0x82058A58, kPi = 0x82024F00;  // -0.6; 2.1; -2.1
    const uint32_t unit = ctx.r3.u32, does = ctx.r4.u32, data = Data(ctx, unit), forward = data + 96, up = data + 108;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t lookAt = frame.Address(0), next = frame.Address(16), place = frame.Address(32), before = frame.Address(48);
    const uint32_t after = frame.Address(112);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kAlmostNothing);
    double leftOver = zero;
    const auto Update = [&]() -> uint32_t {
        const uint32_t kind = Load8(data + 1218), state = ListIn(data, 358), animations = ListIn(data, 336), tag = TagData(Load32(data));
        if (kind == 3)
            return 0;
        if (kind == 6 || kind == 5 || Load32(animations + 132) == kMovesByItself)
            return 1;
        const bool steps = Load32(animations + 132) == kStepsAlready;
        // It stands upright
        const double tilt = Real(data + 104);
        Copy(up, kUp, 12);
        if (tilt != zero)
        {
            StoreFloat(data + 104, zero);
            Call(ctx, base, vector2d_normalize, forward);
            if (ctx.f1.f64 == zero)
                Copy(forward, kForward, 12);
        }
        StoreFloat(lookAt + 8, zero);
        Copy(lookAt, data + 400, 8);
        Call(ctx, base, vector2d_normalize, lookAt);
        if (ctx.f1.f64 == zero)
            Copy(lookAt, forward, 12);
        const double lookX = Real(lookAt), lookY = Real(lookAt + 4);
        bool isLeft;
        double same;
        {
            const double x = Real(forward), y = Real(forward + 4);
            isLeft = Single(y * lookX - Single(x * lookY)) > zero;
            same = Single(y * lookY + Single(x * lookX));
        }
        if (same < Real(kBehind))
        {
            // Nearly behind it: go on to the same side as before
            const uint32_t playing = Load32(animations + 144);
            isLeft = playing == kTurnsLeft ? true : playing == kTurnsRight ? false : isLeft;
        }

        const int32_t walks = Byte(state + 10);
        const uint32_t bits = Load32(tag + 784);
        if (walks != 1 && !Bit(bits, 0))
        {
            // It stands. Does it need a step to turn?
            if (walks != 0 || steps || Bit(Load32(data + 372), 11))
                return 1;
            const double limit = (Load32(data + 392) & 8) != 0 ? Real(kUsualLimit) : Single(Real(tag + 876) + tiny);
            if (!(same > limit) && !Bit(Load32(tag + 248), 20))
            {
                if (Load32(data + 380) == kNone && Bit(bits, 12) && Length(data + 496) > Real(kSlow))
                    Call(ctx, base, object_turn_to_direction, unit, Data(ctx, unit) + 400);
                else
                    Store32(does + 4, isLeft ? kTurnsLeft : kTurnsRight);
            }
            // A player's character never looks further back than its hips can turn
            if (Load32(data + 380) == kNone || Bit(Load32(tag + 784), 0) || Bit(Load32(tag + 908), 3))
                return 1;
            Copy(lookAt, data + 400, 8);
            Copy(next, forward, 8);
            Call(ctx, base, vector2d_normalize, lookAt);
            Call(ctx, base, vector2d_normalize, next);
            const double x = Real(lookAt), y = Real(lookAt + 4), hipX = Real(next), hipY = Real(next + 4);
            if (!(Single(y * hipY + Single(x * hipX)) < Real(kFarLimit)))
                return 1;
            const double angle = ppc::LoadDouble(Single(x * hipY - Single(y * hipX)) > zero ? kFarLeft : kFarRight);
            const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
            StoreFloat(forward + 8, zero);
            const double part = Single(sine * x);
            StoreFloat(forward, Single(cosine * x - Single(y * sine)));
            StoreFloat(forward + 4, Single(y * cosine + part));
            return 1;
        }

        // It walks: turn it, but not further than it can in one tick
        const uint32_t player = Load32(data + 380);
        double most = Single(TickSeconds(ctx) * Real(tag + 780)), angle = most;
        Copy(next, forward, 12);
        if (player == kNone)
        {
            if ((Load16(data + 1096) >> 6 & 1) != 0)
            {
                most = Single(Real(data + 1376) + most);
                angle = Single(Real(data + 1372) * most);
            }
            ctx.f1.f64 = isLeft ? -angle : angle;
            Call(ctx, base, biped_limit_turn, unit);
            const double allowed = std::fabs(ctx.f1.f64);
            angle = !(allowed > zero) ? zero : allowed < Real(kPi) ? allowed : Real(kPi);
            const double rest = Single(most - angle);
            leftOver = rest < zero ? zero : rest;
        }
        Call(ctx, base, vector3d_angle_between_any, lookAt, forward);
        if (const double third = Single(std::fabs(ctx.f1.f64) * Real(kThird)); angle > third)
            angle = third;
        const double cosine = Cosine(ctx, base, angle), turn = Sine(ctx, base, angle), sine = isLeft ? -turn : turn;
        const bool onWalls = Bit(Load32(tag + 908), 3);
        const Vector look = {lookX, lookY, Real(lookAt + 8)};
        const double off = Turn(ctx, base, next, up, onWalls, sine, cosine, look);
        if (isLeft ? off < zero : off > zero)
        {
            // That was too far: look exactly there
            if (!onWalls)
                Copy(next, lookAt, 12);
            else
            {
                const Vector u = ReadVector(up);
                WriteVector(lookAt, Cross(u, look));
                Call(ctx, base, vector3d_normalize, lookAt);
                if (ctx.f1.f64 > zero)
                {
                    const Vector s = ReadVector(lookAt);
                    WriteVector(next, {Single(u.z * s.y - Single(u.y * s.z)), Single(u.x * s.z - Single(u.z * s.x)),
                               Single(u.y * s.x - Single(u.x * s.y))});
                }
            }
            Call(ctx, base, vector3d_normalize, next);
        }
        const double nextX = Real(next), nextY = Real(next + 4);
        if (Load32(data + 380) == kNone)
        {
            // The less it goes to where it looks, the slower it is
            const double tenth = Real(kTenth), least = Real(tag + 1240) > tenth ? Real(tag + 1240) : tenth;
            const double along = Single(Single(Real(data + 404) * nextY + Single(Real(data + 400) * nextX)) + tenth);
            const double raised = along > least ? along : least, fast = raised < one ? raised : one, now = Length(data + 508);
            if (fast < now)
            {
                const double slower = Single(fast / now);
                for (uint32_t i = 508; i <= 516; i += 4)
                    StoreFloat(data + i, Single(slower * Real(data + i)));
            }
        }
        Copy(lookAt, forward, 12);
        Call(ctx, base, object_turn_to_direction, unit, next);
        if ((Load16(data + 1096) >> 6 & 1) == 0)
            return 1;

        // One that turns around a point beside it: how fast must it move for that?
        const Vector was = ReadVector(lookAt);
        Copy(data + 1392, kZeroVector, 8);
        if (std::fabs(Single(was.x - nextX)) < tiny && std::fabs(Single(was.y - nextY)) < tiny &&
            std::fabs(Single(was.z - Real(next + 8))) < tiny)
            return 1;
        Call(ctx, base, object_get_world_matrix, unit, after);
        Call(ctx, base, memory_copy, before, after, 52u);
        Copy(before + 4, lookAt, 12);
        WriteVector(before + 16, Cross(ReadVector(before + 28), was));
        Call(ctx, base, vector3d_normalize, before + 16);
        const Vector side = ReadVector(before + 16), front = ReadVector(before + 4);
        WriteVector(before + 28, {Single(side.z * front.y - Single(side.y * front.z)), Single(front.z * side.x - Single(side.z * front.x)),
                          Single(side.y * front.x - Single(front.y * side.x))});
        Call(ctx, base, vector3d_normalize, before + 28);
        Copy(next, data + 1380, 12);
        Call(ctx, base, matrix4x3_transform_point, before, next, lookAt);
        Call(ctx, base, matrix4x3_transform_point, after, next, place);
        const Vector a = ReadVector(lookAt), b = ReadVector(place), moved = {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)};
        Call(ctx, base, object_get_velocities, unit, place, 0u);
        const double perSecond = TicksPerSecond(ctx);
        WriteVector(place, {Single(moved.x * perSecond), Single(moved.y * perSecond), Single(moved.z * perSecond)});
        Call(ctx, base, matrix4x3_inverse_transform_vector, after, place, next);
        StoreFloat(data + 1392, Real(next));
        StoreFloat(data + 1396, Real(next + 4));
        return 1;
    };
    const uint32_t result = Update();
    StoreFloat(data + 1376, leftOver);
    return result;
})

// Moves a character that walks or stands on the ground for one tick, and chooses its animation.
//   In:  r3 the unit's handle
//   Out: r3 = 1 if something happened, so that it can't be put to sleep
H3_REPLACE_INT(82384920, motor_ground_move, {
    constexpr uint32_t kMostTicks = 127, kLands = 21, kThreeQuarters = 0x82022B14, kLandBlend = 0x82058684;  // the last: 0.13 seconds
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 784);
    // What it does {.., +4 a movement, .., +8 a byte, +9 what the controls say}; the animation that it wants (two records of 44 bytes, ..,
    // +88 bits); the one that it has
    const uint32_t flagsAt = frame.Address(0), names = frame.Address(16), wanted = frame.Address(32), does = frame.Address(144);
    const uint32_t playing = frame.Address(192), current = frame.Address(208), velocity = frame.Address(304);
    const uint32_t chosen = frame.Address(128), scratch = frame.Address(132);
    // It only moves if the physics has a body for it, and if nothing holds it
    Call(ctx, base, record36_initialize, does);
    const uint32_t data = Data(ctx, unit), animations = ListIn(data, 336), state = ListIn(data, 358);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t result = 0;
    if (Load32(data + 160) != kNone && !HangsFast(ctx, data))
    {
        Store8(state + 10, Call(ctx, base, animation_name_get_kind, animations, Load32(animations + 144)));
        // For how many ticks does it have ground below it, and for how many did something hold it?
        const auto Count = [&](uint32_t at, uint32_t bit) {
            if ((Load16(data + 1216) & bit) == 0)
            {
                Store8(at, 0);
                return;
            }
            if (Byte(at) < int32_t(kMostTicks))
                Store8(at, Load8(at) + 1);
            result = 1;
        };
        Count(state + 29, 2);
        Count(state + 37, 1);
        Store16(velocity + 80, 0xFFFF);
        Store16(velocity + 82, 0xFFFF);
        // Turn it, and let it aim
        Call(ctx, base, biped_update_walk_side, unit, 0u, state + 14, state + 16, state + 28);
        result |= Call(ctx, base, biped_update_turning, unit, does) & 0xFF;
        result |= Call(ctx, base, biped_reset_aiming, unit) & 0xFF;
        // Move it by one tick, as far as nothing is in the way
        const uint32_t isPushed = Load16(state + 32) == 1 ? 1 : 0;
        ctx.f1.f64 = zero;
        if (True(Call(ctx, base, biped_plan_and_move, unit, velocity, playing, isPushed, 0u, 0u, 0u, 0u)))
        {
            Call(ctx, base, biped_note_movement, unit, does, velocity, playing);
            Call(ctx, base, biped_move, unit, velocity, playing, does + 9);
            result = 1;
        }
        // It has just come down: show that
        if (Load8(data + 1218) == 1 && (Load16(data + 1216) & 1) != 0 && Load16(state + 32) == 0xFFFF)
            Call(ctx, base, biped_check_landing_effect, unit);
        Call(ctx, base, unit_update_idle, unit);
    }

    // Which animation does it want now, and which one does it play?
    const auto ClearFlags = [&] {
        for (uint32_t i = 0; i <= 8; i += 4)
            Store32(flagsAt + i, 0);
    };
    Call(ctx, base, record44_reset, wanted);
    Call(ctx, base, record44_reset, wanted + 44);
    Store16(wanted + 88, 0);
    ClearFlags();
    Call(ctx, base, object_write_down_animation, unit, does, flagsAt, names);
    Call(ctx, base, record44_reset, current);
    Call(ctx, base, record44_reset, current + 44);
    Store16(current + 88, 0);
    Call(ctx, base, animation_state_pair_export, animations, playing);
    ClearFlags();
    bool isUrgent = false;
    if (!True(Call(ctx, base, animation_state_pair_equal, playing, names, flagsAt)))
    {
        // Another one. Begin it at the same place of a step, or with an animation between both
        const uint32_t flags = Load32(flagsAt);
        const auto Join = [&] {
            if (Short(current + 10) < 0)
                return;
            const double where = Real(current + 20);
            if (where < Real(kThreeQuarters))
            {
                if (Load32(animations + 148) == kNone || Load32(animations + 152) != Load32(names + 4) ||
                    Load32(animations + 156) != Load32(names + 8) || Load32(animations + 160) == kNone)
                    return;
                const uint32_t between = Call(ctx, base, animation_choose_transition, chosen, animations, Load32(animations + 148),
                                              Load32(animations + 160), Load32(names), Load32(names + 12), scratch);
                Store32(wanted + 8, Load32(between));
                if (Short(wanted + 10) < 0)
                    StoreFloat(wanted + 20, zero);
                else
                {
                    StoreFloat(wanted + 20, where);
                    Store16(wanted + 12, kLands);
                }
                for (uint32_t i = 0; i < 2; ++i)
                {
                    Store16(wanted + 28 + i * 4, 0xFFFF);
                    Store16(wanted + 30 + i * 4, 0xFFFF);
                    StoreFloat(wanted + 36 + i * 4, zero);
                }
                return;
            }
            for (uint32_t i = 0; i < 16; i += 4)
                if (Load32(animations + 148 + i) != Load32(names + i))
                    return;
            if (Short(wanted + 10) >= 0)
                StoreFloat(wanted + 20, ClampToUnit(Single(one - where)));
        };
        if ((flags & 1) != 0 || Bit(flags, 3))
            Join();
        if (Bit(flags, 3) && Load16(ListIn(data, 358) + 32) != 0xFFFF)
            StoreFloat(wanted + 92, Real(kLandBlend));
    }
    else
    {
        // The same one. If it came to its end and doesn't repeat, begin it again
        const uint32_t channel = ListIn(Data(ctx, unit), 354);
        if (channel == 0 || True(Call(ctx, base, animation_channel_is_first, channel)))
            if ((Load8(Call(ctx, base, object_get_animation_channel, unit, 0u) + 50) & 2) != 0 && (Load16(current + 56) >> 1 & 1) == 0)
            {
                const uint32_t bits = Load32(wanted + 60);
                StoreFloat(wanted + 64, zero);
                isUrgent = true;
                Store32(wanted + 60, bits & ~1u);
                StoreFloat(wanted + 92, Real(kBlend));
            }
    }
    // Begin the animation
    const uint32_t now = isUrgent || Load8(does + 8) != 0 ? 1 : 0;
    if (Call(ctx, base, unit_begin_task, unit, 0u, kNone, names, 1u, now) != 0)
        result |= 1;
    Call(ctx, base, object_aim_animations_update, unit);
    return result;
})

// Turns a character that floats or hangs to where it looks, and keeps its "up" square to that.
//   In:  r3 the unit's handle
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(823857A8, biped_turn_to_look, {
    const uint32_t data = Data(ctx, ctx.r3.u32), unit = ctx.r3.u32, tag = TagData(Load32(data)), forward = data + 96, up = data + 108;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t next = frame.Address(0), side = frame.Address(16), turned = frame.Address(32), matrix = frame.Address(64);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kAlmostNothing);
    // Where does it look? Without up and down
    Vector look = {Real(data + 400), Real(data + 404), zero};
    const double length = Single(std::sqrt(Single(look.x * look.x + Single(look.y * look.y))));
    if (std::fabs(length) < tiny || length == zero)
        look = ReadVector(forward);
    else
    {
        const double scale = Single(one / length);
        look = {Single(scale * look.x), Single(scale * look.y), zero};
    }
    // Turn by one tick's worth to the side where that is
    const bool isLeft = Single(Real(forward + 4) * look.x - Single(Real(forward) * look.y)) > zero;
    Copy(next, forward, 12);
    const double angle = Single(TickSeconds(ctx) * Real(tag + 780));
    const double cosine = Cosine(ctx, base, angle), turn = Sine(ctx, base, angle);
    const bool onWalls = Bit(Load32(tag + 908), 3);
    // How far is it from there now?
    const double off = Turn(ctx, base, next, up, onWalls, isLeft ? -turn : turn, cosine, look);
    if (isLeft ? off < zero : off > zero)
    {
        // That was too far: look exactly there
        if (onWalls)
        {
            const Vector u = ReadVector(up);
            WriteVector(side, Cross(u, look));
            Call(ctx, base, vector3d_normalize, side);
            if (ctx.f1.f64 > zero)
            {
                const Vector s = ReadVector(side), v = ReadVector(up);
                WriteVector(next, {Single(v.z * s.y - Single(v.y * s.z)), Single(v.x * s.z - Single(v.z * s.x)),
                           Single(v.y * s.x - Single(v.x * s.y))});
            }
        }
        else
        {
            WriteVector(next, {look.x, look.y, zero});
            Copy(up, kUp, 12);
        }
        Call(ctx, base, vector3d_normalize, next);
    }
    // A player's character that turned a lot: turn its bones along, and those that it had before
    if (Load32(data + 380) != kNone && Load16(Data(ctx, unit) + 312) != 0xFFFF)
        if (Single(Real(forward + 4) * Real(next + 4) + Single(Real(forward) * Real(next))) < Real(kMostlySame))
        {
            Call(ctx, base, matrix4x3_from_vector_to_vector, matrix, next, forward);
            Call(ctx, base, matrix4x3_to_orientation, matrix, turned);
            const uint32_t bones = ListIn(data, 312), before = ListIn(data, 308);
            if (int32_t(uint32_t(Short(data + 306)) >> 5) > 0)
            {
                Call(ctx, base, placement_multiply, turned, bones, bones);
                Call(ctx, base, placement_multiply, turned, before, before);
            }
        }
    Copy(forward, next, 12);
    const Vector f = ReadVector(forward), u = ReadVector(up);
    const double along = Single(f.x * u.x + Single(f.z * u.z + Single(f.y * u.y)));
    // Up must be at a right angle to forward
    if (!(std::fabs(along) < tiny))
    {
        WriteVector(up, {Single(u.x - Single(along * f.x)), Single(u.y - Single(f.y * along)), Single(u.z - Single(f.z * along))});
        Call(ctx, base, vector3d_normalize, up);
    }
    return 1;
})

// Chooses which animation a character plays for its way of moving. One that floats leans back when it falls, the later it lands the more.
//   In:  r3 the unit's handle; r4 where to put it {the way of moving, +4 the movement, +8 a byte, +12, +16, +20 and +24 how far, +32}; r6
//        bits (4: it must come down). In its state: +12 how much it leans, +16 to where, +20 in how many seconds, +24 how many ticks it
//        fell
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82385BC0, biped_choose_floating_animation, {
    constexpr uint32_t kStands = 138, kCrouches = 141, kUsualMove = 31, kKeeps = 188, kTurnsA = 76, kTurnsB = 77, kFloats = 6, kFar = 64;
    constexpr uint32_t kNever = 0x82022BA4, kAlsoCollides = 0x828C4439;  // 100
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, flagsAt = ctx.r6.u32, data = Data(ctx, unit), animations = ListIn(data, 336);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), tiny = Real(kAlmostNothing);
    // The way of moving that it wants, if its weapon has animations for that
    const bool crouches = Bit(Load32(data + 372), 22);
    Store32(out, crouches ? kCrouches : Load32(data + 396));
    if (crouches || Load32(out) != kStands)
    {
        const uint32_t weapon = Load32(animations + 136), other = Load32(animations + 140);
        const auto Has = [&] { return True(Call(ctx, base, object_has_mode_animation, unit, Load32(out), weapon, other)); };
        bool isFound = false;
        if (crouches)
        {
            isFound = Has();
            if (!isFound)
                Store32(out, Load32(data + 396));
        }
        if (!isFound && Load32(out) != kStands && !Has())
            Store32(out, kStands);
    }
    // This one goes on until its end
    if (Load32(animations + 132) == kKeeps)
    {
        Store32(out, kStands);
        Store32(out + 4, kUsualMove);
        Store8(out + 8, 1);
    }
    const uint32_t playing = Load32(animations + 144);
    Store32(out + 4, playing == kTurnsA || playing == kTurnsB ? kTurnsB : kUsualMove);

    // It must come down: begin to walk as usual again
    if ((Load32(flagsAt) & 4) != 0 && Load8(data + 1218) == kFloats)
    {
        const uint32_t motor = ListIn(data, 362);
        if (Load32(motor + 60) == kNone || Byte(motor + 66) > Byte(motor + 67))
        {
            const uint32_t now = Data(ctx, unit);
            if (Load8(now + 1218) == kFloats && Bit(Load32(now + 1224), 4))
                Call(ctx, base, biped_push_out_of_ground, unit);
            Call(ctx, base, unit_begin_usual_movement, unit);
        }
    }
    // It leans only while it does nothing else, and only if there is an animation for that
    if (Load32(out + 4) != kUsualMove)
        return ctx.r3.u32;
    const uint32_t found = frame.Address(0), speed = frame.Address(8);
    Call(ctx, base, object_animation_find_current, found, animations, kUsual, kUsual, kInWalk);
    if (Short(found + 2) < 0)
        return ctx.r3.u32;

    // How long does it go up, or how soon will it land?
    const uint32_t state = ListIn(data, 358);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    const double gravity = Real(TlsSlot(ctx, tls::kPhysicsConstants)), rises = Real(speed + 8);
    const auto Stay = [&] {
        Store32(state + 24, 0);
        StoreFloat(state + 16, half);
    };
    // Nothing pulls it down
    if (std::fabs(gravity) < tiny)
    {
        StoreFloat(state + 20, one);
        Stay();
    }
    // Until it is at the highest point
    else if (rises > tiny)
    {
        const double seconds = Single(rises / gravity);
        StoreFloat(state + 16, half);
        StoreFloat(state + 20, seconds < zero ? zero : seconds);
    }
    else if (!(rises < tiny))
    {
        StoreFloat(state + 20, zero);
        Stay();
    }
    else
    {
        if ((Load32(state + 24) & 3) == 0)  // look every fourth tick
        {
            ctx.f1.f64 = one;
            StoreFloat(state + 16, one);
            StoreFloat(found, zero);
            const uint32_t lands = Call(ctx, base, object_time_to_hit, unit, ctx.r4.u32, 4u, Whole{Load64(kLineTestCamera)},
                                        uint32_t(Load8(kAlsoCollides)), 0u, found);
            StoreFloat(state + 20, True(lands) ? Real(found) : Real(kNever));
        }
        Store32(state + 24, Load32(state + 24) + 1);
    }
    // Lean a bit more to that
    const double seconds = Real(state + 20), lean = Real(state + 12), away = Single(Real(state + 16) - lean);
    double part = one;
    if (!(std::fabs(seconds) < tiny))
    {
        const double tick = TickSeconds(ctx), left = Single(seconds - tick);
        part = ClampToUnit(Single(tick / seconds));
        StoreFloat(state + 20, left > zero ? left : zero);
    }
    // The answer
    StoreFloat(state + 12, Single(part * away + lean));
    StoreFloat(out + 20, zero);
    StoreFloat(out + 24, zero);
    Store32(out + 12, kNone);
    Store32(out + 4, kInWalk);
    Store32(out + 16, kNone);
    Store32(out + 32, kFar);
    return ctx.r3.u32;
})

// Throws a dead character into the air (an explosion near it): as a limp body if there may be one more, else stiff.
//   In:  r3 the unit's handle
//   Out: r3 = 1, or 0 if it hangs on something
H3_REPLACE_INT(82386800, motor_task_biped_dead_force_airborne_begin, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    GuestFrame frame(ctx, base, 64);
    // Out of the vehicle in which it sits, if that is possible
    if (Load32(data + 16) != kNone && Bit(Load32(data + 172), 4))
        Call(ctx, base, object_leave_carrier, unit);
    if (Load32(data + 16) != kNone)
        return 0;
    // Limp bodies cost much time, so there may only be some of them
    const uint32_t does = Load8(state + 24);
    const bool becomesLimp = does > kIsLimp && True(Call(ctx, base, game_has_room_for_more, 1u))
        && True(Call(ctx, base, motor_dead_become_limp, unit, 0u));
    if (does != kIsLimp && !becomesLimp)
        Call(ctx, base, motor_dead_begin_falling, unit, 1u);
    Call(ctx, base, motor_dead_set_airborne, unit);
    // Since when it is in the air
    Store32(state + 16, Now(ctx));
    return 1;
})

// Lets a dead character fall as one stiff piece.
//   In:  r3 the unit's handle; r4 1: if it was a limp body or at rest, let it keep the place and the speed of that. State {.., +8
//        bits, .., +24 what it does, +28 since when}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823870A0, motor_dead_begin_falling, {
    constexpr uint32_t kIsHeld = 4, kDead = 79, kBits = 528, kFast = 0x82028EF4;  // the last: 1.4
    const uint32_t unit = ctx.r3.u32, keeps = ctx.r4.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t speed = frame.Address(16), center = frame.Address(32), place = frame.Address(48), matrix = frame.Address(64);
    const double zero = Real(kZero);
    const uint32_t did = Load8(state + 24);
    if (did == kIsLimp)
        Call(ctx, base, motor_dead_note_center, unit);
    // It lay on something that moves: take its speed along
    if (Bit(Load32(data + 172), kIsHeld))
    {
        Call(ctx, base, object_get_center_of_mass, unit, center);
        const uint32_t moves = Call(ctx, base, object_early_mover_transform_point, unit, center, place, speed, 0u, 1u);
        Call(ctx, base, objects_detach, unit);
        if (True(moves))
            Call(ctx, base, object_set_velocities_and_wake, unit, place, speed);
    }
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, unit);
    if (Bit(Load32(Data(ctx, unit) + 4), 29))
    {
        // Its skin was drawn from its body: use an animation again
        Call(ctx, base, object_set_display_part, unit, 0u);
        ctx.f1.f64 = Real(kBlend);
        Call(ctx, base, object_update_node_functions, unit);
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        ctx.f1.f64 = zero;
        Call(ctx, base, unit_request_animation, unit, kUsual, kUsual, kUsual, kDead, 0u, kBits, 31u);
    }
    Store8(state + 24, kFalls);
    Store32(state + 28, Now(ctx));
    Store32(state + 8, Load32(state + 8) & ~(kWasPushed | kFellOnce | kStays));
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    Call(ctx, base, object_restart_body, unit, 0u);
    if (did == kIsLimp)
        Call(ctx, base, counted_flag_3_set, state, 0u);
    else if (did == kFalls)
        return ctx.r3.u32;
    if (!True(keeps))
        return ctx.r3.u32;
    // Put it where the limp body was, and let it look where it flies
    Call(ctx, base, object_get_world_matrix, unit, matrix);
    Call(ctx, base, matrix4x3_transform_point, matrix, data + 1256, place);
    Store8(frame.Address(7), 1);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = Real(kTwo);
    Call(ctx, base, object_place_near, unit, kNone, place, 0u, 0u, 0u, 0u, 0u);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    const Vector v = ReadVector(speed);
    if (!(Single(v.z * v.z + Single(v.y * v.y + Single(v.x * v.x))) > Real(kFast)))
        return ctx.r3.u32;
    Copy(center, speed, 8);
    StoreFloat(center + 8, zero);
    Call(ctx, base, vector3d_normalize, center);
    if (ctx.f1.f64 == zero)
        return ctx.r3.u32;
    return Call(ctx, base, object_move_and_tell, unit, 0u, center, kUp, 0u, 0u);
})

// Makes a dead character limp: all its parts fall by themselves from now on.
//   In:  r3 the unit's handle; r4 1: lift it a bit first, so that no part is in the ground
//   Out: r3 = 1 if it has a body for that
// (name unconfirmed)
H3_REPLACE_INT(82387480, motor_dead_become_limp, {
    constexpr uint32_t kIsMarked = 0x200, kHasOutfit = 7, kLift = 0x82029C6C, kMoves = 0x82000A6C,
        kDies = 3;  // 0.125; 0.00000001; a way of moving
    const uint32_t unit = ctx.r3.u32, isLifted = ctx.r4.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t partSpeed = frame.Address(0), speed = frame.Address(16), center = frame.Address(32);
    Copy(partSpeed, kZeroVector, 12);
    const bool hasOutfit = Bit(Load32(data + 172), kHasOutfit);
    // {the kinds of its size: .., +48 how much ground it needs below it}
    const double reach = Real(Load32(TagData(Load32(data)) + 944) + Load8(data + 1242) * 112 + 48);
    // Note when it became limp, and where its middle is
    Store32(state + 8, Load32(state + 8) | kIsNew);
    Store32(state + 20, Now(ctx));
    Call(ctx, base, object_get_center_of_mass, unit, center);
    const uint32_t did = Load8(state + 24);
    Store8(state + 24, kIsLimp);
    Store32(state + 28, Now(ctx));
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    if (Load8(kMarkLimp) != 0)
        Store32(data + 172, Load32(data + 172) | kIsMarked);
    // Something that hangs on it has bodies of its own; they come back at the end
    if (hasOutfit)
        Call(ctx, base, object_remove_bodies_from_world, unit);
    // How fast is it?
    if (const uint32_t body = Load32(data + 160); body != kNone)
        if (const uint32_t physics = BodyData(body); int16_t(MainPart(physics)) != -1)
            Copy(partSpeed, Load32(physics + 32) + uint32_t(MainPart(physics)) * 72 + 40, 12);
    // The object itself, and the place of each bone
    if (True(isLifted))
    {
        const double lift = Real(kLift);
        StoreFloat(data + 92, Single(Real(data + 92) + lift));
        const uint32_t now = Data(ctx, unit), bones = ListIn(now, 316), count = uint32_t(Short(now + 314)) / 52;
        for (int32_t i = 0; i < int32_t(count); ++i)
            StoreFloat(bones + 48 + uint32_t(i) * 52, Single(Real(bones + 48 + uint32_t(i) * 52) + lift));
    }
    // Now the physics makes the new body, out of many parts
    Call(ctx, base, object_restart_body, unit, 0u);
    // Give it its own speed or that of its main part, the faster one
    const Vector p = ReadVector(partSpeed);
    Copy(speed, data + 120, 12);
    const Vector o = ReadVector(speed);
    const double ofPart = Single(p.x * p.x + Single(p.y * p.y + Single(p.z * p.z)));
    const double own = Single(o.x * o.x + Single(o.z * o.z + Single(o.y * o.y)));
    const uint32_t faster = own > ofPart ? speed : partSpeed;
    Call(ctx, base, object_set_velocities, unit, faster, 0u, 0u);
    Call(ctx, base, object_set_body_velocities, unit, faster, 0u, 1u);
    // It moves, so the physics must not let it rest
    if ((own > ofPart ? own : ofPart) > Real(kMoves))
    {
        Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
        Call(ctx, base, object_wake, unit);
        Call(ctx, base, object_family_wake, unit);
    }
    // Did it get one? Then move it so that its middle stays where it was
    uint32_t isLimp = 0;
    if (const uint32_t body = Load32(data + 160); body != kNone)
        if (const uint32_t physics = BodyData(body); Bit(Load32(physics + 4), 8) && int16_t(MainPart(physics)) != -1)
        {
            if (did == kFalls)
                Copy(speed, center, 12);
            else
                Call(ctx, base, body_get_center, physics, int16_t(MainPart(physics)), speed);
            Call(ctx, base, body_update_all_parts, physics);
            ctx.f1.f64 = reach;
            Call(ctx, base, object_hit_touched_surface, unit, 0u, speed);
            isLimp = 1;
        }
    if (hasOutfit)
        Call(ctx, base, object_wake_physics, unit);
    // There is no body for that: it falls stiffly
    if (isLimp == 0)
    {
        Store8(state + 24, kFalls);
        Store32(state + 28, Now(ctx));
        return 0;
    }
    // Its joints get stiffer or looser with the time, from now on
    if (Load8(data + 1218) == kDies)
    {
        Store32(data + 1268, True(isLifted) ? Now(ctx) : kNone);
        Call(ctx, base, ragdoll_update_joints, unit);
    }
    // Limp bodies are counted
    Call(ctx, base, object_set_display_part, unit, 1u);
    Call(ctx, base, counted_flag_3_set, state, 1u);
    Call(ctx, base, unit_begin_after_physics, unit, Call(ctx, base, biped_find_upper_side, unit));
    return isLimp;
})

// Decides for a dead character whether it goes on falling, becomes limp, or has come to rest.
//   In:  r3 the unit's handle {.., +522 how it died, +1096 bits (11: make it limp now), +1236 and +1241 its fall, +1272 the last hit: when,
//        what, where}
//   Out: r3 = 1 if it still changes
// (name unconfirmed)
H3_REPLACE_INT(82387A90, motor_dead_update_falling, {
    constexpr uint32_t kIsHeld = 4, kHasOutfit = 7, kIsMarked = 9, kLimpAtOnce = 0x800;
    constexpr uint32_t kSoon = 0x82022518, kVerySoon = 0x82028F14, kFellShort = 0x8202B10C;  // 0.3; 0.07; 0.15 seconds
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t hitPlace = frame.Address(0), does = Load8(state + 24), bodyBits = Load32(data + 172);
    const bool diedNow = Load8(data + 522) != 0 && !Bit(Load32(state + 8), 1);
    if (does > kIsLimp)
    {
        // At rest. If something holds it no longer, it falls again
        if (!Bit(bodyBits, kIsMarked) && !Bit(bodyBits, kIsHeld))
            Call(ctx, base, motor_dead_begin_falling, unit, 1u);
        return 0;
    }
    if (does == kIsLimp)
    {
        if (Load8(kMarkLimp) == 0 && Bit(bodyBits, kHasOutfit) && Bit(bodyBits, kIsMarked))
        {
            Call(ctx, base, motor_dead_begin_rest, unit);
            return 1;
        }
        if (Bit(Load32(state + 8), 4) && !True(Call(ctx, base, object_timer_running_under_two_seconds, unit)))
        {
            Call(ctx, base, object_restart_body, unit, 0u);
            Store32(state + 8, Load32(state + 8) & ~kIsNew);
        }
        return 1;
    }

    // It falls
    // Only the moment of dying, the ground or somebody's wish can change it
    const bool hasLanded = Load8(data + 1241) != 0 && Load8(data + 1237) != 0;
    if (!diedNow && !hasLanded && (Load16(data + 1096) & kLimpAtOnce) == 0)
        return 0;
    const auto Finish = [&](uint32_t result) {
        Store16(data + 1096, Load16(data + 1096) & ~kLimpAtOnce);
        return result;
    };
    const uint32_t tag = TagData(Load32(data));
    // Its shape has no parts that could move by themselves, or it was pushed already
    if (Load32(TagData(Load32(tag + 64)) + 60) == kNone || Bit(Load32(state + 8), 2))
        return Finish(0);
    const auto Note = [&](uint32_t bit) { Store32(state + 8, Load32(state + 8) | bit); };
    if (Load8(kNeverLimp) != 0)
    {
        Note(kWasPushed);
        return Finish(1);
    }
    // Its tag says that it never gets limp
    if (Bit(Load32(tag + 784), 11))
        return Finish(1);
    if (!True(Call(ctx, base, game_has_room_for_more, diedNow ? 0u : 1u)))
    {
        Note(kFellOnce);  // too many limp bodies already
        return Finish(1);
    }
    // Its animation of dying may first go on until a certain picture
    const uint32_t first = Call(ctx, base, object_get_keyframe_state, unit, 1u),
        second = Call(ctx, base, object_get_keyframe_state, unit, 0u);
    const bool isAtPicture = first == 2 || second == 2, hasNoPicture = first == 0 && second == 0;
    const double tick = TickSeconds(ctx), since = Single(ToReal(Now(ctx) - Load32(state + 28)) * tick);
    if (!diedNow && (Load16(data + 1096) & kLimpAtOnce) == 0 && (isAtPicture || (hasNoPicture && since < Real(kSoon))))
        if (!True(Call(ctx, base, motor_dead_is_airborne, unit)) || !(since > Real(kVerySoon)))
            return Finish(1);
    // (+180 is a number of ticks, too; since when it counts isn't known)
    if (Single(Single(double(Short(data + 180))) * tick) > Real(kFellShort))
        return Finish(1);
    if (!True(Call(ctx, base, motor_dead_become_limp, unit, Load32(state + 8) >> 1 & 1)))
    {
        Store8(state + 24, kFalls);
        Store32(state + 28, Now(ctx));
        Note(kWasPushed);
        return Finish(1);
    }

    // Push the limp body as the last hit did, if that was a moment ago
    const uint32_t body = Load32(data + 160);
    if (body != kNone && Bit(Load32(BodyData(body) + 4), 8))
        if (const uint32_t when = Load32(data + 1272); when != kNone && int32_t(Now(ctx) - when) <= ToTicks(ctx, Real(kTenth)))
        {
            Copy(hitPlace, data + 1280, 12);
            const uint32_t part = Call(ctx, base, object_find_body_of_node, unit, Load32(data + 1276));
            if (diedNow && part != kNone)
            {
                const int32_t how = Byte(data + 522);
                if (how == 1)
                    Call(ctx, base, limp_body_turn_over, unit, part, hitPlace);
                else if (how == 2 || how == 4)
                    Call(ctx, base, limp_body_push, unit, part, hitPlace);
            }
        }
    Store32(state + 8, Load32(state + 8) & ~kWasPushed);
    return Finish(1);
})

// Lets a dead character lie still from now on.
//   In:  r3 the unit's handle
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82388668, motor_dead_begin_rest, {
    const uint32_t unit = ctx.r3.u32, state = ListIn(Data(ctx, unit), 358);
    GuestFrame frame(ctx, base, 48);
    const bool wasLimp = Load8(state + 24) == kIsLimp;
    // Where is its middle? Others look for it there
    Call(ctx, base, motor_dead_note_center, unit);
    if (wasLimp)
    {
        // Keep its bones as they are
        Call(ctx, base, object_place_with_children, unit);
        Call(ctx, base, object_note_pose, unit, 0u);
    }
    Call(ctx, base, object_set_display_part, unit, 1u);
    // At rest, since now
    Store8(state + 24, kIsAtRest);
    Store8(state + 14, 0xFF);
    Store32(state + 16, kNone);
    Store32(state + 28, Now(ctx));
    // It has no speed any more, and the physics needs only a simple body for it
    Call(ctx, base, object_set_velocities_and_wake, unit, kZeroVector, kZeroVector);
    Call(ctx, base, object_restart_body, unit, 0u);
    if (wasLimp)
        Call(ctx, base, counted_flag_3_set, state, 0u);
    return ctx.r3.u32;
})

// Notes where the middle of a limp body is, as the object itself sees it.
//   In:  r3 the unit's handle {.., +1256 where to put that}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82388740, motor_dead_note_center, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), body = Load32(data + 160);
    if (body == kNone)
        return unit;
    GuestFrame frame(ctx, base, 112);
    // The middle in the level, and from there back into the object
    const uint32_t physics = BodyData(body), inside = frame.Address(0), center = frame.Address(16), matrix = frame.Address(32);
    Call(ctx, base, body_get_center, physics, int16_t(MainPart(physics)), center);
    Call(ctx, base, object_get_world_matrix, unit, matrix);
    Call(ctx, base, matrix4x3_inverse_transform_point, matrix, center, inside);
    Copy(data + 1256, inside, 12);
    return ctx.r3.u32;
})

// Notes that a dead character is in the air now.
//   In:  r3 the unit's handle. State {.., +12 for how many ticks it was in the air, +13 for how many it wasn't, .., +20 since when it is
//        new}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82388D68, motor_dead_set_airborne, {
    constexpr uint32_t kIsInAir = 2;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // As if it were in the air for long enough already
    Store16(data + 1216, Load16(data + 1216) | kIsInAir);
    Store8(state + 13, 0);
    Store8(state + 12, uint32_t(ToTicks(ctx, Real(kDownTime))));
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    // The time that it has lain counts from the beginning
    Store8(data + 1237, 0);
    Store8(data + 1236, 0);
    if (Load8(state + 24) != kIsLimp)
        return ctx.r3.u32;
    // A limp body starts anew
    Store32(state + 8, Load32(state + 8) | kIsNew);
    Store32(state + 20, Now(ctx));
    return Call(ctx, base, object_restart_body, unit, 0u);
})

// Moves a dead character for one tick, and chooses its animation.
//   In:  r3 the unit's handle
//   Out: r3 = 1 if something happened, so that it can't be put to sleep
H3_REPLACE_INT(82388E48, motor_dead_move, {
    constexpr uint32_t kIsHeld = 4, kIsInAir = 2, kMostTicks = 127, kIsMultiplayer = 2, kDies = 80;
    constexpr uint32_t kLimpLands = 0x82022518,
        kLands = 0x82028F08;  // after 0.3 and 0.07 seconds on the ground it isn't in the air any more
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 608);
    const uint32_t flagsAt = frame.Address(0), does = frame.Address(16), names = frame.Address(64), wanted = frame.Address(80);
    const uint32_t velocity = frame.Address(176);
    // {.., +8 (byte), +9 what the controls say, ..}
    Call(ctx, base, record36_initialize, does);
    const uint32_t data = Data(ctx, unit), state = ListIn(data, 358);
    uint32_t result = 0;
    if (!Bit(Load32(data + 172), kIsHeld) && Load8(state + 24) == kIsLimp)
        Call(ctx, base, object_follow_early_mover, unit);
    const auto Move = [&] {
        if (Load32(data + 160) == kNone || (HangsFast(ctx, data) && Load8(state + 24) != kFalls))
            return;
        Call(ctx, base, vehicle_update_rest, unit);
        if (Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer)
            Call(ctx, base, limp_body_note_ground, unit);
        // Count for how many ticks it was in the air, or on the ground
        const auto Count = [&](uint32_t at, double seconds) {
            if (Byte(at) < int32_t(kMostTicks))
                Store8(at, Load8(at) + 1);
            const int32_t ticks = Byte(at);
            return ticks >= ToTicks(ctx, seconds);
        };
        if ((Load16(data + 1216) & kIsInAir) != 0)
        {
            if (Count(state + 12, Real(kDownTime)))
                Store8(state + 13, 0);
            result = 1;
        }
        else if (Count(state + 13, Real(Load8(state + 24) == kIsLimp ? kLimpLands : kLands)))
            Store8(state + 12, 0);
        if (Load32(data + 160) == kNone)
            return;
        // Move it as far as nothing is in the way
        const uint32_t fallsNoLonger = Load8(state + 24) != kFalls ? 1 : 0;
        Store16(velocity + 80, 0xFFFF);
        Store16(velocity + 82, 0xFFFF);
        ctx.f1.f64 = Real(kZero);
        const uint32_t isInAir = Call(ctx, base, motor_dead_is_airborne, unit);
        const uint32_t moves = Call(ctx, base, biped_plan_and_move, unit, velocity, names, 0u, isInAir, 0u, fallsNoLonger, 0u);
        Call(ctx, base, motor_dead_choose_animation, unit, does, velocity);
        if (True(moves) && !HangsFast(ctx, data))
        {
            Call(ctx, base, biped_move, unit, velocity, names, does + 9);
            result = 1;
        }
        // Limp now, or at rest?
        result |= Call(ctx, base, motor_dead_update_falling, unit) & 0xFF;
    };
    Move();

    // Its animation. If it can only die once, don't begin that again
    Call(ctx, base, record44_reset, wanted);
    Call(ctx, base, record44_reset, wanted + 44);
    Store16(wanted + 88, 0);
    for (uint32_t i = 0; i <= 8; i += 4)
        Store32(flagsAt + i, 0);
    Call(ctx, base, object_write_down_animation, unit, does, flagsAt, names);
    const uint32_t name = Load32(names + 12);
    if (name == kDies)
        Store16(wanted + 56, Load16(wanted + 56) & ~2u);
    const uint32_t animations = ListIn(data, 336);
    const bool plays = Load8(animations + 17) != 0 && Load32(animations) != kNone && Load16(animations + 10) < 0x8000;
    if (plays && name == kDies && !Bit(Load32(flagsAt), 3))
        return result;
    if (Call(ctx, base, unit_begin_task, unit, 0u, kNone, names, 1u, uint32_t(Load8(does + 8))) != 0)
        result |= 1;
    return result;
})
