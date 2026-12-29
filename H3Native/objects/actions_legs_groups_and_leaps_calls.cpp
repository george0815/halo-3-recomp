// Units that begin and end animations together with what they carry, equipment that is used, creatures' legs, groups of objects that are
// split in two, bipeds on the ground and leaping, and how flyers turn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DBB28, matrix4x3_from_orientation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DCD80, animation_state_pair_export);
H3_GAME_FUNCTION(820DD308, animation_state_pair_equal);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820E09E8, animation_frame_part);
H3_GAME_FUNCTION(820E1DA0, animation_state_offset_get);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820E5580, equipment_get_remaining_charges);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820ED108, linked_flag_set);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F1138, real_drive_to_target);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F2FC0, real_matrix3x3_transpose);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82107D58, palette_copy_padded);
H3_GAME_FUNCTION(8210B0B8, matrix4x3_from_forward_up);
H3_GAME_FUNCTION(8210B600, object_hit_describe);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(8210FB00, eased_movement_get_part);
H3_GAME_FUNCTION(82112CC8, real_rectangle3d_enclose_point);
H3_GAME_FUNCTION(82120B80, animation_state_apply_request);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(821FCCA0, object_play_sound_for_users);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82255820, body_find_free_place);
H3_GAME_FUNCTION(82263870, model_find_node);
H3_GAME_FUNCTION(8228EC88, unit_has_acceleration_animations);
H3_GAME_FUNCTION(82290098, biped_reset_ground_animation);
H3_GAME_FUNCTION(822FB4B0, animation_channel_process_events_with_layers);
H3_GAME_FUNCTION(822FBC10, animation_channel_lacks_playback_flag_1);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FCC58, animation_get_speed_at);
H3_GAME_FUNCTION(822FD128, mixing_board_initialize);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(8232DAE0, object_begin_disappearing);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82355460, object_animation_exists);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355B38, unit_restart_upper_animations);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(82357BB0, unit_begin_action_with_riders);
H3_GAME_FUNCTION(82357E48, unit_start_animation);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(8235E918, object_spread_average_update);
H3_GAME_FUNCTION(8235EA48, creature_update_legs);
H3_GAME_FUNCTION(8235EDB8, object_predict_marker);
H3_GAME_FUNCTION(8235F1C0, object_bend_limb_to_place);
H3_GAME_FUNCTION(8235FDE8, biped_leap_make_target_grid);
H3_GAME_FUNCTION(823600D0, biped_leap_try_turn);
H3_GAME_FUNCTION(82362D08, object_recycling_group_move);
H3_GAME_FUNCTION(823772D0, speed_change_to_reach);
H3_GAME_FUNCTION(825271E8, unit_is_not_being_taken_over);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    constexpr uint32_t kCurrent = names::kCurrent, kDual = names::kDual;      // the names "current" (whatever it is now) and "dual"
    constexpr uint32_t kIsUnit = 4099;                   // the types biped, vehicle and one more, one bit each
    constexpr uint32_t kIsMultiplayer = 2;               // the kind of game, at +16 of the game's state
    constexpr uint32_t kNoMotion = 0x8203AA90;           // (0, 0, 0)
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4, kDown = 0x8203AB18;  // (1, 0, 0), (0, 0, 1) and (0, 0, -1)
    constexpr uint32_t kMinusOne = 0x82032938, kTenth = 0x82022DBC;
    constexpr uint32_t kMatrixBytes = 52;                // {how large, +4 forward, +16 left, +28 up, +40 where}
    constexpr uint32_t kUsualBlend = 29;                 // how one animation goes over into the next
    constexpr uint32_t kRestBytes = 32;                  // of a bone at rest {a quaternion, +16 where, +28 how large}

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsOneOf(int32_t type, uint32_t types) { return (ShiftBit(uint32_t(type)) & types) != 0; }
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    // An object's animations, and a unit's own part of its data: both begin where a half in the data says
    uint32_t Animations(uint32_t data) { return data + uint32_t(Short(data + 336)); }
    uint32_t MotorState(uint32_t data) { return data + uint32_t(Short(data + 1018)); }
    // What the kind of an object's animations can do, or 0
    uint32_t AnimationKind(uint32_t animations)
    {
        const uint32_t kind = Load32(animations + 116);
        return kind <= 2 ? kMixingBoards + kind * 300 : 0;
    }
    double KeepInUnit(double value)
    {
        if (value > Real(kZero) && value >= Real(kOne))
            return Real(kOne);
        return value > Real(kZero) ? value : Real(kZero);
    }
    // The animation that a channel plays, or 0
    uint32_t PlayedAnimation(PPCContext& ctx, uint8_t* base, uint32_t channel)
    {
        if (Load16(channel + 10) >= 0x8000)
            return 0;
        return Call(ctx, base, animation_graph_get_animation, TagData(Load32(channel)), Load32(channel + 8));
    }
}

// Lets a unit begin an animation, and with it the task that it belongs to.
//   In:  r3 the unit; r4 and r5 the task and its kind; r6 the animation's name; r7 which part of it; f1 where it begins; r9 to pass on;
//        r10 bits; on the stack how it goes over, and a byte: 1 in any case
//   Out: r3 = the task's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(82357718, unit_begin_task_with_animation, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32, kind = ctx.r5.u32, name = ctx.r6.u32, part = ctx.r7.u32;
    const uint32_t channels = ctx.r9.u32, bits = ctx.r10.u32;
    const uint32_t blend = Load32(ctx.r1.u32 + 84), force = Load8(ctx.r1.u32 + 95);
    ppc::FlushModeOff flushModeOff(ctx);
    const double begin = ctx.f1.f64;
    GuestFrame frame(ctx, base, 224);
    // {.., +16 and +60 two descriptions of an animation, +104 bits}
    const uint32_t request = frame.Address(16);
    // An empty request: no other animation is asked for
    Call(ctx, base, record44_reset, request + 16);
    Call(ctx, base, record44_reset, request + 60);
    Store16(request + 104, 0);
    Store8(frame.Address(7), force);
    Store32(frame.Address(12), request);
    ctx.f1.f64 = begin;
    // Without the animation there is no task either
    if (!True(Call(ctx, base, unit_start_animation, unit, name, kCurrent, kCurrent, part, 0u, bits, blend)))
        return 0;
    return Call(ctx, base, unit_begin_task, unit, task, kind, request, channels, force);
})

// Begins an action of a unit: with the animation of the arms if there is one for it, or else with one of the whole body.
//   In:  r3 the unit; r4 a function or number for the action; r5 the action; r6 the animation's name; r7 the way to stand, or "current";
//        r8 for which hand: 1 to 3; r9 bits; f1 where it begins; on the stack a byte: 1 in any case
//   Out: r3 = the action's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(823577D8, unit_begin_action, {
    constexpr uint32_t kWholeBody = 0, kArms = 1;                // which motions end
    constexpr uint32_t kBlendArms = 1053, kBlendMain = 2077;     // how the arms go over into it, with a weapon in each hand
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, action = ctx.r5.u32, name = ctx.r6.u32, bits = ctx.r9.u32;
    const uint32_t hand = ctx.r8.u32;
    uint32_t stand = ctx.r7.u32;
    const bool force = Load8(ctx.r1.u32 + 87) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const double begin = ctx.f1.f64;
    GuestFrame frame(ctx, base, 192);
    const uint32_t slot = hand == 3 ? 3 : 2, slotBit = 1u << slot;
    const uint32_t data = Data(ctx, unit), animations = Animations(data);
    const uint32_t channel = Call(ctx, base, object_get_animation_channel, unit, slot);

    // Which weapons: with one in each hand there are other animations
    uint32_t weapons = kCurrent, weapon = kCurrent;
    if (IsOneOf(int32_t(Load8(ObjectEntry(ctx, unit) + 3)), kIsUnit))
    {
        const uint32_t motor = MotorState(data);
        if (hand == 1 || hand == 3)
        {
            weapon = Load32(motor + 60);
            weapons = kDual;
        }
        else if (hand == 2 && Load32(animations + 136) == kDual)
            weapons = Load32(motor + 56);
    }
    const uint32_t isFree = Call(ctx, base, animation_channel_lacks_playback_flag_1, channel);
    // Does it have to stand in another way?
    const bool changes = stand != kNone && stand != kCurrent && stand != Load32(animations + 132);
    if (!changes)
        stand = kCurrent;

    const auto May = [&](uint32_t slots) {
        return force || True(Call(ctx, base, motor_action_may_begin, unit, action, uint32_t(int32_t(int16_t(slots)))));
    };
    const auto PlayWithBody = [&](uint32_t animation, double at) {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = at;
        return Call(ctx, base, unit_request_animation, unit, stand, kCurrent, kCurrent, animation, 0u, 0u, kUsualBlend);
    };
    if (May(slotBit | (changes ? 1 : 0) | bits) && True(Call(ctx, base, object_animation_exists, unit, stand, weapons, weapon, name)))
    {
        if (stand != kCurrent)
        {
            // First the other way to stand
            PlayWithBody(kCurrent, Real(kZero));
            Call(ctx, base, motor_stop_slots, unit, kArms, 0u);
        }
        uint32_t blend = kUsualBlend;
        const auto HasTwo = [&] {
            const uint32_t now = Data(ctx, unit);
            return Load8(now + 602) != 0xFF && Load8(now + 603) != 0xFF;
        };
        if (weapons == kDual || (weapons == kCurrent && HasTwo()))
            blend = hand == 1 || hand == 3 ? kBlendMain : kBlendArms;
        if (True(Call(ctx, base, animation_manager_start_named, animations, channel, weapons, weapon, name, blend)))
        {
            if (begin > Real(kZero) && True(isFree))
            {
                // Not from its beginning, if this animation allows that
                bool may = true;
                if (AnimationIsPlaying(channel))
                    may = (Load16(PlayedAnimation(ctx, base, channel) + 10) & 1) == 0;
                if (may)
                {
                    ctx.f1.f64 = begin;
                    Call(ctx, base, object_update_node_functions, unit);
                }
            }
            const uint32_t slots = uint32_t(int32_t(int16_t(bits))) | slotBit;
            const uint32_t begun = Call(ctx, base, motor_slot_begin, unit, slot, slotBit, slots, how, action);
            if (begun != 0)
                return begun;
        }
    }
    // Otherwise with the whole body
    const uint32_t all = uint32_t(int32_t(int16_t(bits | 1)));
    if (!May(all) || !True(PlayWithBody(name, begin)))
        return 0;
    return Call(ctx, base, motor_slot_begin, unit, kWholeBody, 1u, all, how, action);
})

// Begins an action of a unit, and of all units that hang on it (those who sit in it, for example).
//   In:  r3 the unit; r4 and r5 the action; r6 the animation's name; r7 1 in any case
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(82357BB0, unit_begin_action_with_riders, {
    constexpr uint32_t kTakesPart = 26, kHaveAnimations = 6147;  // a bit of the object; the types, one bit each
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, action = ctx.r5.u32, name = ctx.r6.u32, force = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit);
    if (Load32(Animations(data) + 144) == name)
        return 0;  // it does so already
    Store8(frame.Address(7), force);
    ctx.f1.f64 = Real(kZero);
    if (Call(ctx, base, unit_begin_action, unit, how, action, name, kCurrent, 0u, 0u) == 0)
        return 0;
    // The first one that hangs on it, then the next ones
    for (uint32_t rider = Load32(data + 12); rider != kNone;)
    {
        const uint32_t entry = ObjectEntry(ctx, rider), riderData = Load32(entry + 12);
        if (Bit(Load32(riderData + 4), kTakesPart) && IsOneOf(int32_t(Load8(entry + 3)), kHaveAnimations))
            Call(ctx, base, unit_begin_action_with_riders, rider, how, action, name, force);
        rider = Load32(riderData + 8);
    }
    return 1;
})

// Gives an object another animation, if the one that it has is really different.
//   In:  r3 the object; r4 the request {the way to stand, .., +12 the animation's name, .., +76 bits, .., 112 bytes}; r5 1 in any case
//   Out: r3 = 1 if it has it now
// (name unconfirmed)
H3_REPLACE_INT(82357FC0, object_apply_animation_request, {
    constexpr uint32_t kSameButLink = 32, kRequestBytes = 112;
    constexpr uint32_t kAccelerates = 2;                       // a bit of the motor
    const uint32_t object = ctx.r3.u32, wanted = ctx.r4.u32, force = ctx.r5.u32 & 0xFF, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 368);
    const uint32_t difference = frame.Address(0), request = frame.Address(16), present = frame.Address(128);
    const uint32_t animations = Animations(data), standBefore = Load32(animations + 132), nameBefore = Load32(animations + 144);

    // What does it have now, and in what is that different?
    Call(ctx, base, record44_reset, present + 16);
    Call(ctx, base, record44_reset, present + 60);
    Store16(present + 104, 0);
    Call(ctx, base, animation_state_pair_export, animations, present);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(difference + i, 0);
    const uint32_t isSame = Call(ctx, base, animation_state_pair_equal, wanted, present, difference);
    if (force == 0 && True(isSame))
        return 1;
    if ((Load32(difference) & 15) == 0 && Load32(difference + 8) == kSameButLink)
    {
        // Only in whether the arms follow the legs
        Call(ctx, base, linked_flag_set, animations, Load32(wanted + 76) & 1);
        return 1;
    }

    // The state of the motor may change the request, or refuse it
    const uint32_t state = Load32(data + uint32_t(Short(data + 358)));
    const uint32_t functions = state != kNone ? Load32(kMotorStates + state * 4) : 0;
    Call(ctx, base, record44_reset, request + 16);
    Call(ctx, base, record44_reset, request + 60);
    Call(ctx, base, memory_copy, request, wanted, kRequestBytes);
    if (functions != 0 && Load32(functions + 56) != 0 && !True(CallIndirect(ctx, base, Load32(functions + 56), object, request)))
        return 0;
    const uint32_t applied = Call(ctx, base, animation_state_apply_request, animations, request);
    if (!True(applied))
        return applied;

    const auto IsNew = [&](uint32_t name, uint32_t before) { return force != 0 || (name != before && name != kCurrent); };
    const bool newStand = IsNew(Load32(request), standBefore), newName = IsNew(Load32(request + 12), nameBefore);
    const auto IsUnit = [&] { return IsOneOf(int32_t(Load8(ObjectEntry(ctx, object) + 3)), kIsUnit); };
    if (newStand)
    {
        Call(ctx, base, unit_restart_upper_animations, object);
        if (IsUnit())
        {
            // Does this way to stand have animations for speeding up?
            const uint32_t motor = MotorState(data);
            if (True(Call(ctx, base, unit_has_acceleration_animations, animations)))
                Store16(motor, Load16(motor) | kAccelerates);
            else
                Store16(motor, Load16(motor) & ~kAccelerates);
        }
    }
    if ((newStand || newName) && IsUnit())
        if (const uint32_t kind = AnimationKind(animations); kind != 0 && Load32(kind + 16) != 0)
            CallIndirect(ctx, base, Load32(kind + 16), Load32(animations + 120));
    return applied;
})

// Begins an effect or a sound at an object, for the player who did something with it.
//   In:  r3 the object; r4 the tag, or -1
// (name unconfirmed)
H3_REPLACE_INT(823592B0, object_begin_effect_or_sound, {
    constexpr uint32_t kEffect = 0x65666665, kSound = 0x736E6421;          // "effe" and "snd!"
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = frame.Address(24);
    if (tag == kNone)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    const int32_t kind = Short(Load32(kTagAddresses) + uint32_t(int32_t(int16_t(tag))) * 8);
    // What is the tag? Its kind is a name of four letters
    const uint32_t letters = Load32(Load32(Load32(kTagTable) + 4) + uint32_t(kind) * 16);
    Copy(place, data + 192, 12);
    if (letters == kEffect)
    {
        ctx.f1.f64 = Real(data + 372);
        ctx.f2.f64 = Real(data + 360);
        Store32(frame.Address(4), 1);
        Call(ctx, base, effect_start_at_object, tag, place, 0u, object);
    }
    else if (letters == kSound)
    {
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, sound_play_impulse, object, tag, kNone, kNoMotion, kForward);
    }
    return ctx.r3.u32;
})

// Begins the effect that a tag has at the place where a player aims.
//   In:  r3 the player; r4 the tag
// (name unconfirmed)
H3_REPLACE_INT(8235A378, player_begin_aim_effect, {
    constexpr uint32_t kPlayerBytes = 880;
    const uint32_t player = TlsElement(ctx, kPlayers, ctx.r3.u32, kPlayerBytes), tag = TagData(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);  // {where, +12 how it is turned, +28 its motion, +40 the room}
    const uint32_t unit = Load32(player + 40);
    ctx.r3.u64 = unit;
    // Without a character there is no place, and not every tag has such an effect
    if (unit == kNone || Load32(tag + 588) == kNone)
        return ctx.r3.u32;
    // {where, turned away from "up", no motion, the room of the character}
    Call(ctx, base, object_get_aim_target_position, unit, place);
    Call(ctx, base, node_rotation_from_direction, place, kUp);
    Copy(place + 28, kNoMotion, 12);
    const uint32_t unitNow = Load32(player + 40);
    Call(ctx, base, object_get_root_location, unitNow, place + 40);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, object_play_sound_for_users, unitNow, Load32(tag + 588), place);
    return ctx.r3.u32;
})

// A unit uses a piece of equipment: does what each part of the tag says (it can have more than one kind).
//   In:  r3 the equipment; r4 the unit, or -1
//   Out: r3 = 1 if something happened
// (name unconfirmed)
H3_REPLACE_INT(8235A5E8, equipment_use, {
    enum { kStrength = 0, kThrows = 2, kInvisible = 6 };          // kinds of equipment that do something of their own here
    constexpr uint32_t kThrowsEquipment = 57, kRequestBytes = 52;  // a request to a unit
    constexpr uint32_t kShortest = 0x8202A1A4;                    // 4
    constexpr uint32_t kWasUsed = 16, kPlayerBytes = 880;
    const uint32_t equipment = ctx.r3.u32, unit = ctx.r4.u32, data = Data(ctx, equipment);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t request = frame.Address(32), tag = TagData(Load32(data)), handle = Load32(data);
    uint32_t happened = 0;
    bool shows = true;
    // Not while it still works from the last time
    Call(ctx, base, object_get_timer_fraction_remaining, equipment);
    if (ctx.f1.f64 != Real(kZero))
        return happened;
    const auto Kind = [&](uint32_t tagHandle, uint32_t which) { return Call(ctx, base, equipment_definition_get_type, tagHandle, which); };

    const uint32_t charges = Call(ctx, base, equipment_get_remaining_charges, equipment);
    uint32_t count = 0;
    for (uint32_t kind = charges != 0 ? Kind(handle, 0) : kNone; kind != kNone; kind = Kind(Load32(data), count))
    {
        ++count;
        switch (kind)
        {
        case kStrength:
            if (unit != kNone)
            {
                StoreFloat(Data(ctx, unit) + 252, Real(Load32(TagData(Load32(data)) + 456) + 8));
                happened = 1;
            }
            break;
        case kThrows:
            if (unit != kNone && Load32(Load32(TagData(Load32(data)) + 480) + 12) != kNone)
            {
                // The unit has a motion for that {57, +4 what, .., +12 and +24 no motion}
                for (uint32_t i = 0; i < kRequestBytes; i += 4)
                    Store32(request + i, 0);
                Store32(request, kThrowsEquipment);
                Store32(request + 4, Load32(data));
                Copy(request + 12, kNoMotion, 12);
                Copy(request + 24, kNoMotion, 12);
                happened = Call(ctx, base, object_submit_action, unit, request);
                shows = !True(happened);
            }
            break;
        case kInvisible:
        {
            const uint32_t numbers = Load32(TagData(Load32(data)) + 528);  // {how strong, +4 how many seconds}
            const uint32_t player = unit != kNone ? Load32(Data(ctx, unit) + 380) : kNone;
            if (player == kNone)
                break;
            const double seconds = Real(numbers + 4) > Real(kZero) ? Real(numbers + 4) : Real(kShortest), strong = Real(numbers);
            const uint32_t state = TlsElement(ctx, kPlayers, player, kPlayerBytes), playersUnit = Load32(state + 40);
            if (playersUnit != kNone && strong > Real(kZero))
            {
                StoreFloat(state + 692, strong);
                Store32(state + 688, Now(ctx));
                ctx.f1.f64 = seconds;
                Call(ctx, base, object_begin_disappearing, playersUnit, 0u, 0u);
            }
            happened = 1;
            break;
        }
        case 1:
            break;
        case 3:
        case 4:
        case 7:
        case 8:
            happened = 1;
            break;
        default:
            return std::nullopt;  // the game has no more kinds
        }
        if (!True(happened))
            continue;
        // Note when, and show and hear it
        Store32(data + 376, Now(ctx));
        Call(ctx, base, object_changed, equipment, kWasUsed);
        if (!shows)
            continue;
        if (const uint32_t sound = Load32(tag + 604); sound != kNone)
        {
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, sound_play_without_place, sound);
        }
        if (const uint32_t effect = Load32(tag + 620); effect != kNone && unit != kNone)
        {
            ctx.f1.f64 = Real(kOne);
            ctx.f2.f64 = Real(kOne);
            Store32(frame.Address(4), 1);
            Call(ctx, base, effect_start_at_object, effect, 0u, 0u, unit);
        }
        if (Load16(tag + 436) != 0)
            Store8(data + 380, uint32_t(Load8(data + 380)) + 1);  // one charge less
    }
    Call(ctx, base, object_set_active, equipment);
    return happened;
})

// Does a unit sit in a seat of this name of a vehicle?
//   In:  r3 the vehicle; r4 the seat's name, or 0 or -1 for any; r5 the unit
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8235B190, vehicle_test_seat, {
    constexpr uint32_t kMostSeats = 64;
    const uint32_t vehicle = ctx.r3.u32, name = ctx.r4.u32, unit = ctx.r5.u32;
    GuestFrame frame(ctx, base, 832);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    if (vehicle == kNone || unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    // Only units have seats
    if (Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kIsUnit) == 0)
        return 0;
    // The seats of the vehicle and of what hangs on it {whose, +4 which, +8 the seat's description}
    Store16(countAt, 0);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, countAt, kMostSeats, 0u);
    const int32_t count = Short(countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t seat = seats + uint32_t(i) * 12;
        if (name != 0 && name != kNone && name != Load32(Load32(seat + 8) + 4))
            continue;
        // In the unit's data: +16 what it sits in, +582 the seat
        if (Load32(data + 16) == Load32(seat) && Load16(seat + 4) == Load16(data + 582))
            return 1;
    }
    return 0;
})

// How fast does a unit's animation move it?
//   In:  r3 the unit; r4 where to put the speed, as a direction in the level
//   Out: r3 = 1 if an animation moves it
// (name unconfirmed)
H3_REPLACE_INT(8235BCD0, unit_get_animation_speed, {
    constexpr uint32_t kSecondsPerPicture = 0x8202AED4;  // 1/30
    constexpr uint32_t kMovesByAnimation = 1, kChannelBytes = 52;
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t playedAt = frame.Address(0), matrix = frame.Address(16);
    Store32(playedAt, 0);
    if (unit == kNone || !True(Call(ctx, base, unit_does_action, unit, kMovesByAnimation)))
        return 0;
    const uint32_t data = Data(ctx, unit), model = TagData(Load32(TagData(Load32(data)) + 64)), graph = Load32(model + 12);
    const uint32_t graphData = graph != kNone ? TagData(graph) : 0;
    // The second channel, if it plays something
    const uint32_t animations = Animations(data), second = animations + kChannelBytes;
    const uint32_t channel = AnimationIsPlaying(second) ? second : animations;
    if (channel == 0)
        return 0;
    Store32(playedAt, Load32(channel + 8));
    if (Short(playedAt + 2) < 0)
        return 0;
    ctx.f1.f64 = Single(Real(channel + 24) * Real(kSecondsPerPicture));
    ctx.f2.f64 = Real(channel + 20);
    Call(ctx, base, animation_get_speed_at, Load32(animations + 124), Load32(channel + 8), 0u, 0u, graphData, out);
    const uint32_t turned = Call(ctx, base, object_get_world_matrix, unit, matrix);
    Call(ctx, base, matrix4x3_transform_vector, turned, out, out);
    return 1;
})

// Moves an item that was dropped so that it isn't inside of something: tries four ways to turn it, and five directions to move it.
//   In:  r3 the item
// (name unconfirmed)
H3_REPLACE_INT(8235C768, item_find_free_place, {
    constexpr uint32_t kMustFind = 3;                                    // a bit at +352
    constexpr uint32_t kSmallest = 0x8202B10C, kABitMore = 0x820224F4;   // 0.15 and 1.1
    constexpr uint32_t kSideways = 0x8202974C, kAndDown = 0x82000930;    // the root of a half, and the same below zero
    constexpr uint32_t kTurnedBy = 2, kTests = 3;
    const uint32_t item = ctx.r3.u32, data = Data(ctx, item);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 592);
    const uint32_t direction = frame.Address(0), distanceAt = frame.Address(12), turned = frame.Address(16), move = frame.Address(72);
    const uint32_t own = frame.Address(96), from = frame.Address(160), best = frame.Address(224), found = frame.Address(288);
    if (!Bit(Load8(data + 352), kMustFind) || Load32(data + 16) != kNone || Load32(data + 160) == kNone)
        return ctx.r3.u32;
    const uint32_t body = Element(Load32(kPhysicsBodies), Load32(data + 160), 144);
    if (Load32(body + 36) != 0)
    {
        const uint32_t tag = TagData(Load32(data)), forward = own + 4, left = own + 16;
        Call(ctx, base, object_get_world_matrix, item, own);
        int32_t farthest = INT32_MIN;
        bool isFound = false;
        // a x b, each part with two rounded steps
        const auto Cross = [&](uint32_t to, uint32_t a, uint32_t b) {
            const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
            StoreFloat(to, Single(ay * bz - Single(az * by)));
            StoreFloat(to + 4, Single(az * bx - Single(ax * bz)));
            StoreFloat(to + 8, Single(ax * by - Single(ay * bx)));
        };
        for (uint32_t way = 0; way < 4 && !isFound; ++way)
        {
            Call(ctx, base, memory_copy, turned, own, kMatrixBytes);
            if (way == 1)
                Copy(turned + 4, kForward, 36);  // straight
            else if (way == 2)
            {
                // Tipped over to the side: what was left is up now
                Cross(turned + 16, left, turned + 4);
                Copy(turned + 28, left, 12);
            }
            else if (way == 3)
            {
                // Tipped backward: what was forward is up now
                Cross(turned + 4, turned + 16, forward);
                Copy(turned + 28, forward, 12);
            }
            const double x = Real(turned + 40);
            for (int32_t i = 0; i < 5; ++i)
            {
                // Straight down first, then down and to one of four sides
                Copy(direction, kDown, 12);
                if (i > 0)
                {
                    const double side = ((i - 1) & 1) != 0 ? Real(kMinusOne) : Real(kOne);
                    Copy(direction, kNoMotion, 12);
                    StoreFloat(direction + 8, Real(kAndDown));
                    StoreFloat(direction + uint32_t((i - 1) >> 1) * 4, Single(side * Real(kSideways)));
                }
                // Begin on the other side of its place, a bit farther than it is large
                const double large = Real(tag + 4) > Real(kSmallest) ? Real(tag + 4) : Real(kSmallest);
                const double far = Single(large * Real(kABitMore));
                const double moveX = Single(Real(direction) * far), moveY = Single(Real(direction + 4) * far);
                const double moveZ = Single(far * Real(direction + 8));
                StoreFloat(move, moveX);
                StoreFloat(move + 4, moveY);
                StoreFloat(move + 8, moveZ);
                Call(ctx, base, memory_copy, from, turned, kMatrixBytes);
                StoreFloat(from + 40, Single(x - moveX));
                StoreFloat(from + 44, Single(Real(from + 44) - moveY));
                StoreFloat(from + 48, Single(Real(from + 48) - moveZ));
                if (True(Call(ctx, base, body_find_free_place, body, 0u, kTurnedBy, from, move, kTests, distanceAt, found)) &&
                    int32_t(Load32(distanceAt)) > farthest)
                {
                    farthest = int32_t(Load32(distanceAt));
                    Call(ctx, base, memory_copy, best, found, kMatrixBytes);
                    isFound = true;
                    break;
                }
            }
        }
        if (isFound)
            Call(ctx, base, object_move_and_tell, item, best + 40, best + 4, best + 28, 0u, 0u);
    }
    Store8(data + 352, Load8(data + 352) & ~(1u << kMustFind));
    return ctx.r3.u32;
})

// Makes an item as large as it should be for the one who has it: some are drawn larger in the hands, or in games against others.
//   In:  r3 the item; r4 who has it, or -1
// (name unconfirmed)
H3_REPLACE_INT(8235D0A8, item_set_size_for_holder, {
    constexpr uint32_t kSizes = 380;       // in the tag: lying in the campaign and in other games, then two for each size of unit
    constexpr uint32_t kSecondHand = 3;    // a way to be held
    const uint32_t item = ctx.r3.u32, holder = ctx.r4.u32, data = Data(ctx, item), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t bits = Load32(data + 172);
    const uint32_t ignored = Bit(bits, 1) || Bit(bits, 2) ? Load32(data + 164) : kNone;
    int32_t which = -1;
    if (holder == kNone || holder == ignored)
        which = Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer ? 1 : 0;
    else if (const uint32_t held = Load8(data + 353); held != 0)
    {
        const uint32_t unitTag = TagData(Load32(Data(ctx, Load32(data + 364))));
        if (const int32_t size = Short(unitTag + 602); size >= 0 && size <= 3)
            which = 2 + size * 2 + (held == kSecondHand ? 1 : 0);
    }
    double scale = Real(kOne);
    if (which != -1)
        if (const double own = Real(tag + kSizes + uint32_t(which) * 4); own > Real(kZero))
            scale = own;
    ctx.f1.f64 = scale;
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, object_set_scale, item, 0u, 0u, 0u);
    return ctx.r3.u32;
})

// Lets something that sticks to a unit do its damage to it, with the sound of that.
//   In:  r3 the thing
// (name unconfirmed)
H3_REPLACE_INT(8235D6A8, attached_thing_do_damage, {
    const uint32_t thing = ctx.r3.u32, data = Data(ctx, thing), tag = TagData(Load32(data)), unit = Load32(data + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t isSpecial = frame.Address(0), up = frame.Address(8), damage = frame.Address(32);
    Store8(isSpecial, 0);
    // A unit that is stronger for a time gets another damage, if there is one
    uint32_t kind = Load32(tag + 464);
    if (Real(Data(ctx, unit) + 252) > Real(kZero) && Load32(tag + 480) != kNone)
        kind = Load32(tag + 480);
    Call(ctx, base, unit_is_not_being_taken_over, unit, isSpecial);
    if (kind == kNone || Load8(isSpecial) != 0)
        return ctx.r3.u32;
    Store16(damage + 128, 0xFFFF);
    Call(ctx, base, object_placement_data_initialize, damage, kind);
    Call(ctx, base, unit_get_damage_owner, thing, damage + 8);  // who did it
    Copy(damage + 48, data + 32, 12);
    Copy(damage + 36, data + 32, 12);
    Call(ctx, base, object_cause_damage, damage, Load32(data + 16), kNone, kNone, kNone, 0u);
    const uint32_t kindData = TagData(kind);
    if (Load32(kindData + 212) == kNone)
        return ctx.r3.u32;
    Call(ctx, base, object_get_orientation, thing, 0u, up);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, sound_play_impulse, thing, Load32(kindData + 212), kNone, data + 32, up);
    return ctx.r3.u32;
})

// Where will a marker of an object be at a later picture of the animation that it plays now? The object goes on by what the animation moves
// it until then.
//   In:  r3 the object; r4 the marker's name; r5 which picture; r6 where to put how the marker is turned and where it is
//   Out: r3 = 1 if there is an answer
// (name unconfirmed)
H3_REPLACE_INT(8235EDB8, object_predict_marker, {
    constexpr uint32_t kPalette = 0x82806580;  // memory for all bones of one model
    constexpr uint32_t kBoneBytes = 96;        // of a bone in the animations' tag {.., +4 on which one it hangs}
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, out = ctx.r6.u32;
    int32_t picture = ctx.r5.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t yaw = frame.Address(16), place = frame.Address(24), forward = frame.Address(40), up = frame.Address(56);
    const uint32_t step = frame.Address(72), own = frame.Address(96), moved = frame.Address(152), bone = frame.Address(176);
    const uint32_t result = frame.Address(240), marker = frame.Address(304);
    if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) == 0)
        return 0;
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, memory_copy, out, marker + 56, kMatrixBytes);
    const uint32_t channel = Animations(data);
    if (!AnimationIsPlaying(channel))
        return 0;
    int32_t now = ppc::Fctiwz(Real(channel + 24));
    if (picture < now)
        return 1;  // that is over: as it is now
    const uint32_t animation = PlayedAnimation(ctx, base, channel);
    const int32_t pictures = Short(animation + 16);
    if (picture < 0)
        picture = 0;
    if (picture >= pictures)
        picture = pictures;
    ctx.f1.f64 = Single(double(picture));
    Call(ctx, base, animation_frame_part, animation);
    const double part = ctx.f1.f64;
    const uint32_t graph = Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 12);
    if (graph == kNone)
        return 0;

    // All bones as they are at that picture, each relative to the one on which it hangs
    const uint32_t graphData = TagData(graph);
    Call(ctx, base, palette_copy_padded, graphData, Load32(graphData + 48), kPalette);
    Store32(frame.Address(4), object);
    ctx.f1.f64 = part;
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, animation_channel_process_events_with_layers, channel, graphData, 0u, 0u, 0u, Load32(graphData + 48), kPalette);

    // How the object itself moves until then, picture by picture; after the last one it begins again
    Call(ctx, base, object_get_world_matrix, object, own);
    int32_t left = picture - now;
    if (left < 0)
        left = pictures - now + picture;
    for (; left > 0; --left)
    {
        ++now;
        if (now >= pictures)
            now = 0;
        Call(ctx, base, animation_state_offset_get, channel, uint32_t(now), moved, yaw);
        Call(ctx, base, matrix4x3_transform_vector, own, moved, step);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(step + i) + Real(own + 40 + i)));
        Copy(forward, own + 4, 12);
        Copy(up, own + 28, 12);
        if (const double angle = Real(yaw); !(std::fabs(angle) < Real(kAlmostNothing)))
        {
            // It turns around its own up
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            ctx.f1.f64 = Single(ctx.f1.f64);
            ctx.f2.f64 = cosine;
            Call(ctx, base, vector3d_rotate_about_axis, forward, own + 28);
        }
        Call(ctx, base, matrix4x3_from_forward_and_up, own, forward, up);
        Copy(own + 40, place, 12);
    }

    // The marker, then its bone, then the bones on which that one hangs, and the object at the end
    const auto Bone = [&](int32_t which) { return kPalette + uint32_t(which) * kRestBytes; };
    const auto Parent = [&](int32_t which) { return int32_t(Short(Load32(graphData + 52) + uint32_t(which) * kBoneBytes + 4)); };
    Call(ctx, base, matrix4x3_from_orientation, bone, Bone(Short(marker)));
    Call(ctx, base, matrix4x3_multiply, bone, marker + 4, result);
    for (int32_t parent = Parent(Short(marker)); parent != -1; parent = Parent(parent))
    {
        const uint32_t rest = Bone(parent);
        Call(ctx, base, matrix3x3_from_quaternion, bone + 4, rest);
        StoreFloat(bone, Real(rest + 28));
        Copy(bone + 40, rest + 16, 12);
        Call(ctx, base, matrix4x3_multiply, bone, result, result);
    }
    Call(ctx, base, matrix4x3_multiply, own, result, result);
    Call(ctx, base, memory_copy, out, result, kMatrixBytes);
    return 1;
})

// Bends the legs of a creature such as the scarab so that its feet stand where they should.
//   In:  r3 the creature; r4 to pass on; r5 its bones as matrices, 52 bytes each
// (name unconfirmed)
H3_REPLACE_INT(8235F5D0, creature_bend_legs, {
    constexpr uint32_t kIsOff = 11;                                       // a state of the motor
    constexpr uint32_t kLegs = 1108, kLegBytes = 60;                      // in the creature {.., where the foot is, .., +48 how strong}
    constexpr uint32_t kFarthest = 0x82022BA4, kNearest = 0x82058940;     // 100 and -100
    constexpr uint32_t kAtLeast = 0x82033BC0, kAtMost = 0x8203385C;       // 0.25 and 0.2
    const uint32_t creature = ctx.r3.u32, bones = ctx.r5.u32, data = Data(ctx, creature);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    const uint32_t way = frame.Address(0), knee = frame.Address(16), marker = frame.Address(32), hip = frame.Address(144);
    // How far the leg may be stretched, from the tag; everything if that makes no sense
    const double bent = Real(TagData(Load32(data)) + 816);
    const double stretch = bent > Real(kZero) && bent < Real(kOne) ? bent : Real(kOne);
    if (Load32(data + uint32_t(Short(data + 358))) == kIsOff)
        return ctx.r3.u32;
    const uint32_t animations = Animations(data), graph = TagData(Load32(animations + 124));
    double strength = Real(kOne);
    // While it goes over from one movement to the next, the legs change only slowly
    if (Real(data + 13784) > Real(kZero) && Real(animations + 108) != Real(kZero))
    {
        Call(ctx, base, eased_movement_get_part, animations + 104);
        strength = ctx.f1.f64;
    }
    Call(ctx, base, creature_update_legs, creature);
    ctx.f1.f64 = strength;
    Call(ctx, base, object_spread_average_update, creature);

    const auto Bend = [&](uint32_t to, double much, uint32_t name) {
        ctx.f1.f64 = much;
        ctx.f2.f64 = Real(kNearest);
        ctx.f3.f64 = Real(kFarthest);
        Call(ctx, base, object_bend_limb_to_place, creature, to, 0u, name, 0u, 0u, 0u, bones);
    };
    const auto Apart = [](uint32_t a, uint32_t b) {
        const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return std::tuple(x, y, z);
    };
    // Leg by leg
    for (int32_t i = 0; i < int32_t(Load32(data + 13788)); ++i)
    {
        const uint32_t foot = data + kLegs - 8 + uint32_t(i) * kLegBytes, leg = Load32(graph + 72) + uint32_t(i) * 28;
        // Only a foot that has a place and stands there (bit 0)
        if (Load8(foot + 55) == 0 || (Load8(foot + 54) & 1) == 0 || Load32(leg) == kNone)
            continue;
        if (int16_t(Call(ctx, base, object_markers_get, creature, Load32(leg), marker, 1u, 0u)) == 0)
            continue;
        const int32_t node = Short(marker), above = Short(Load32(graph + 24) + uint32_t(node) * kRestBytes + 8);
        if (above == -1)
            continue;

        // How long both bones of the leg are: the foot can be as far away as their sum, and not nearer than their difference
        const uint32_t bone = bones + uint32_t(node) * kMatrixBytes + 40, boneAbove = bones + uint32_t(above) * kMatrixBytes + 40;
        const auto [upX, upY, upZ] = Apart(bone, boneAbove);
        const auto [downX, downY, downZ] = Apart(marker + 96, bone);
        const double upper = Single(std::sqrt(Single(upY * upY + Single(upX * upX + Single(upZ * upZ)))));
        const double lower = Single(std::sqrt(Single(downX * downX + Single(downZ * downZ + Single(downY * downY)))));
        const double nearest = std::fabs(Single(lower - upper)), sum = Single(lower + upper);
        const double between = std::fabs(Single(sum - nearest));
        // Not stretched or bent to the very end, because that looks wrong
        const double least = Single(between * Real(kAtLeast) + nearest), most = Single(-(between * Real(kAtMost) - sum));
        const auto Much = [&] { return Single(Real(foot + 48) * strength); };

        if (Load32(leg + 12) != kNone && int16_t(Call(ctx, base, object_markers_get, creature, Load32(leg + 12), hip, 1u, 0u)) != 0)
        {
            // From the foot toward the hip, but never below: there is the knee
            const double x = Real(foot), y = Real(foot + 4), z = Real(foot + 8);
            StoreFloat(way, Single(Real(hip + 96) - x));
            StoreFloat(way + 4, Single(Real(hip + 100) - y));
            const double height = Single(Real(hip + 104) - z);
            StoreFloat(way + 8, height > least ? height : least);
            Call(ctx, base, vector3d_normalize, way);
            double length = Single(ctx.f1.f64 * stretch);
            if (!((length > least ? length : least) < most))
                length = most;
            else if (!(length > least))
                length = least;
            StoreFloat(knee, Single(Real(way) * length + x));
            StoreFloat(knee + 4, Single(Real(way + 4) * length + y));
            StoreFloat(knee + 8, Single(length * Real(way + 8) + z));
            Bend(knee, Much(), Load32(leg + 12));
        }
        Bend(foot, Much(), Load32(leg));
    }
    return ctx.r3.u32;
})

// Plans a leap onto something, such as a jump over a wall: finds the turn with which the animation's end fits best on the ground, and how
// fast the biped must go up and forward for that.
//   In:  r3 the biped
// (name unconfirmed)
H3_REPLACE_INT(823602E8, biped_plan_fitted_leap, {
    constexpr uint32_t kLeaps = 808, kLeapBytes = 92;                // in the tag
    constexpr uint32_t kSmallestStep = 0x820334A8;                   // 0.01
    constexpr uint32_t kNoTurn = 0x8203AAA8;                         // a quaternion that turns nothing
    constexpr uint32_t kIsPlanned = 2;                               // a bit at +13756
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 720);
    const uint32_t level = frame.Address(0), tried = frame.Address(32), first = frame.Address(96), begin = frame.Address(160);
    const uint32_t relative = frame.Address(224), end = frame.Address(288), turn = frame.Address(352), marker = frame.Address(416);
    // {.., +32 how strong gravity is, +36 a marker, +40 size of the place, +48 in how many steps, +56 to +68 limits, +72 its animation}
    const uint32_t leap = Load32(TagData(Load32(data)) + kLeaps) + uint32_t(Short(data + 13808)) * kLeapBytes;
    const uint32_t animations = Animations(data);
    if (leap == 0 || Load32(animations + 144) != Load32(leap + 72))
        return ctx.r3.u32;
    const uint32_t rotation = data + 13740, bits = data + 13756, upSpeed = data + 13764, fall = data + 13772, part = data + 13776;
    const uint32_t boneAt = data + 13804, target = data + 13812;
    StoreFloat(part, Real(kOne));
    Store32(bits, Load32(bits) & ~kIsPlanned);
    Store32(boneAt, kNone);
    Copy(rotation, kNoTurn, 16);
    Call(ctx, base, object_get_world_matrix, biped, target);
    if (int32_t(Load32(leap + 48)) <= 0 || int32_t(Load32(leap + 52)) <= 0)
        return ctx.r3.u32;
    if (int16_t(Call(ctx, base, object_markers_get, biped, Load32(leap + 36), marker, 1u, 0u)) == 0)
        return ctx.r3.u32;
    StoreFloat(part, Real(kZero));

    // Where the marker is at the begin and at the end of the animation
    const uint32_t pictures = Load16(PlayedAnimation(ctx, base, animations) + 16);
    if (!True(Call(ctx, base, object_predict_marker, biped, Load32(leap + 36), 0u, first)))
        return ctx.r3.u32;
    if (!True(Call(ctx, base, object_predict_marker, biped, Load32(leap + 36), uint32_t(int16_t(pictures) - 1), tried)))
        return ctx.r3.u32;
    const uint32_t stepsA = Load32(leap + 48), stepsB = Load32(leap + 52);
    const double sizeA = Real(leap + 40), sizeB = Real(leap + 44);
    const double stepA = Single(sizeA / ToReal(stepsA)), stepB = Single(sizeB / ToReal(stepsB));
    Copy(level, data + 96, 8);
    StoreFloat(level + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, level);
    Call(ctx, base, matrix4x3_from_forward_up, end, first + 40, level, kUp);
    Call(ctx, base, matrix4x3_from_forward_up, begin, tried + 40, level, kUp);
    // What does the ground look like there?
    ctx.f1.f64 = -sizeA;
    ctx.f2.f64 = -sizeB;
    ctx.f3.f64 = stepA;
    ctx.f4.f64 = stepB;
    Call(ctx, base, biped_leap_make_target_grid, biped, stepsA * 2, stepsB * 2, end);

    // Try all turns in the limits, and keep the best
    const uint32_t ground = data + 1372;
    const auto Try = [&](double a, double b, uint32_t out) {
        ctx.f1.f64 = a;
        ctx.f2.f64 = b;
        Call(ctx, base, biped_leap_try_turn, ground, 0u, 0u, begin, out);
        return ctx.f1.f64;
    };
    const double fromA = Real(leap + 56), fromB = Real(leap + 64);
    double toA = Real(leap + 60), toB = Real(leap + 68);
    if (fromA > toA)
        toA = fromA;
    if (fromB > toB)
        toB = fromB;
    double best = Try(Real(kZero), Real(kZero), first);
    const auto Step = [&](double from, double to) {
        const double tenth = Single(Single(to - from) * Real(kTenth));
        return tenth > Real(kSmallestStep) ? tenth : Real(kSmallestStep);
    };
    const double addA = Step(fromA, toA), addB = Step(fromB, toB);
    for (double b = fromB; b <= toB; b = Single(b + addB))
        for (double a = fromA; a <= toA; a = Single(a + addA))
            if (const double fits = Try(a, b, tried); fits > best)
            {
                best = fits;
                Call(ctx, base, memory_copy, first, tried, kMatrixBytes);
            }

    // How the biped must turn for that, relative to the bone with the marker
    const int32_t bone = Short(marker);
    const uint32_t dataNow = Data(ctx, biped);
    const uint32_t node = dataNow + uint32_t(Short(dataNow + 316) + bone * int32_t(kMatrixBytes));
    Call(ctx, base, matrix4x3_inverse, begin, tried);
    Call(ctx, base, matrix4x3_multiply, tried, node, relative);
    Call(ctx, base, matrix4x3_multiply, first, relative, tried);
    Call(ctx, base, matrix4x3_inverse, node, relative);
    Call(ctx, base, matrix4x3_multiply, relative, tried, turn);
    Call(ctx, base, matrix3x3_to_quaternion, turn + 4, rotation);
    Store32(boneAt, uint32_t(bone));
    Store32(bits, Load32(bits) | kIsPlanned);
    Call(ctx, base, memory_copy, target, first, kMatrixBytes);

    // How much higher it gets, and how far on that way it is now
    const double bottom = Real(end + 48), height = Single(Real(begin + 48) - bottom), least = Real(kAlmostNothing);
    StoreFloat(upSpeed, Real(kZero));
    StoreFloat(part, Real(kZero));
    StoreFloat(fall, least);
    if (std::fabs(height) < least)
        return ctx.r3.u32;
    const double scale = Single(Real(kOne) / height);
    StoreFloat(part, KeepInUnit(Single(Single(Real(first + 48) - bottom) * scale)));
    StoreFloat(data + 13768, Real(kZero));
    StoreFloat(upSpeed, KeepInUnit(Single(scale * Single(Real(marker + 104) - bottom))));
    const double speed = Single(Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * Real(leap + 32)) / std::fabs(height));
    StoreFloat(fall, speed > least ? speed : least);
    return ctx.r3.u32;
})

// Gives a biped's motor and animations their first state again.
//   In:  r3 the biped
// (name unconfirmed)
H3_REPLACE_INT(82361850, biped_reset_motor, {
    constexpr uint32_t kAllSlots = 15;  // the names "eye_left" and "eye_right"
    constexpr uint32_t kAccelerates = 2;                                 // a bit of the motor
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped), motor = MotorState(data);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, motor_stop_slots, biped, kAllSlots, 0u);
    const uint32_t now = Data(ctx, biped), animations = Animations(now), motorNow = MotorState(now);
    if (const uint32_t kind = AnimationKind(animations); kind != 0)
        Call(ctx, base, mixing_board_initialize, animations, animations + 176, kind);
    Store32(motorNow + 60, kNone);
    Store32(motorNow + 56, kNone);
    Store16(motorNow, Load16(motorNow) & ~kAccelerates);
    Store16(motor, 0);
    Store32(motor + 44, kNone);
    for (uint32_t i = 4; i < 40; i += 4)
        Store32(motor + i, 0);
    // Which bones are its eyes
    const uint32_t tag = TagData(Load32(data));
    Store16(motor + 52, Call(ctx, base, model_find_node, Load32(tag + 64), names::kEyeLeft));
    Store16(motor + 54, Call(ctx, base, model_find_node, Load32(tag + 64), names::kEyeRight));
    if (const uint32_t state = Animations(data); state != 0)
    {
        Store32(state + 136, kNone);
        Store32(state + 140, kNone);
        Call(ctx, base, biped_reset_ground_animation, state);
        if (const uint32_t kind = AnimationKind(state); kind != 0 && Load32(kind + 12) != 0)
            CallIndirect(ctx, base, Load32(kind + 12), Load32(state + 120));
    }
    Store32(motor + 56, kNone);
    Store32(motor + 60, kNone);
    return ctx.r3.u32;
})

// Splits a group of objects that lie near each other into two in the middle of its longest side, as long as it is too long, and makes the
// box around the last one as small as possible.
//   In:  r3 the list {.., +4 how many groups, +8 32 bytes each {.., +4 the group's handle, +8 its box: from and to, for x, y and z}};
//        r4 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82362DE0, object_groups_split, {
    constexpr uint32_t kGroupBytes = 20;  // slot; a group {.., +2 how many, +4 the first one, +8 the middle}
    constexpr uint32_t kLongest = 0x8202B100, kLowest = 0x82022024;  // 12, and the number that is lowest of all
    constexpr int32_t kMostGroups = 112;
    const uint32_t list = ctx.r3.u32, countAt = list + 4, entry = list + 8 + ctx.r4.u32 * 32, box = entry + 8;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const auto Group = [&](uint32_t handle) { return TlsElement(ctx, tls::kRecyclingGroups, handle, kGroupBytes); };
    const auto SetMiddle = [&](uint32_t group) {
        // The middle of the box: half of from + to
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(group + 8 + i * 4, Single(Single(Real(box + i * 8 + 4) + Real(box + i * 8)) * Real(kHalf)));
    };
    bool isSplit = true;
    while (isSplit)
    {
        isSplit = false;
        const uint32_t handle = Load32(entry + 4), group = Group(handle), first = Load32(group + 4);
        if (Short(group + 2) <= 0)
            continue;
        // How long is each side of the box?
        double size[3];
        for (uint32_t i = 0; i < 3; ++i)
            size[i] = Single(Real(box + i * 8 + 4) - Real(box + i * 8));
        SetMiddle(group);
        const uint32_t axis = !(size[0] < size[1]) && !(size[0] < size[2])   ? 0
                              : !(size[1] < size[0]) && !(size[1] < size[2]) ? 1
                                                                             : 2;
        // Good enough: one object, short sides, or no room for more groups
        if (Short(group + 2) <= 1 || !(size[axis] > Real(kLongest)) || int32_t(Load32(countAt)) >= kMostGroups)
            continue;
        const uint32_t added = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kRecyclingGroups));
        if (added == kNone)
            continue;

        // A new group behind the others: it gets the upper half of the box, the old one keeps the lower half
        const uint32_t count = Load32(countAt), newEntry = list + 8 + count * 32, newBox = newEntry + 8, newGroup = Group(added);
        Store32(countAt, count + 1);
        Store32(newEntry + 4, added);
        Store32(newGroup + 4, kNone);
        Store16(newGroup + 2, 0);
        Copy(newBox, box, 24);
        const uint32_t middle = group + 8 + axis * 4;
        StoreFloat(box + axis * 8 + 4, Real(middle));
        StoreFloat(newBox + axis * 8, Real(middle));
        uint32_t before = kNone;
        // Go through the chain of the objects; those in the upper half move over
        for (uint32_t object = first; object != kNone;)
        {
            const uint32_t data = Data(ctx, object), next = Load32(data + 296);
            if (Real(data + 32 + axis * 4) > Real(middle))
                Call(ctx, base, object_recycling_group_move, object, before, handle, added);
            else
                before = object;
            object = next;
        }

        // Did all of them stay, or all go? Then one of the two is empty and ends
        if (Load16(newGroup + 2) == 0)
        {
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kRecyclingGroups), added);
            Store32(countAt, Load32(countAt) - 1);
        }
        if (Load16(group + 2) == 0)
        {
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kRecyclingGroups), handle);
            Store32(entry + 4, added);
            Copy(box, newBox, 24);
            Store32(countAt, Load32(countAt) - 1);
        }
        isSplit = true;
    }

    // The box around what is left in it
    const uint32_t group = Group(Load32(entry + 4));
    if (Load16(group + 2) == 0)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < 24; i += 8)
    {
        StoreFloat(box + i, Real(kLargest));
        StoreFloat(box + i + 4, Real(kLowest));
    }
    for (uint32_t object = Load32(group + 4); object != kNone;)
    {
        const uint32_t data = Data(ctx, object);
        Call(ctx, base, real_rectangle3d_enclose_point, box, data + 32);
        object = Load32(data + 296);
    }
    SetMiddle(group);
    return ctx.r3.u32;
})

// Collects what the physics need to move a biped in this tick.
//   In:  r3 the biped; r4 where to put it; r6 to r9 to pass on
// (name unconfirmed)
H3_REPLACE_INT(8236E6F8, biped_describe_movement, {
    constexpr uint32_t kLooksWhereItIs = 11, kHasMoved = 9;                  // bits of the tag, and at +172
    enum { kOnSurface = 1, kFalls = 2, kFlies = 3, kLimpA = 4, kLimpB = 5, kOther = 6 };  // the ways to move, at +1218
    const uint32_t biped = ctx.r3.u32, out = ctx.r4.u32, a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32, d = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t direction = frame.Address(80), matrix = frame.Address(96);
    const uint32_t data = Data(ctx, biped), tag = TagData(Load32(data)), motor = MotorState(data), character = data + 1216;
    Call(ctx, base, object_get_world_matrix, biped, matrix);
    // Some look where their body points, all others where they aim
    Copy(direction, Bit(Load32(tag + 248), kLooksWhereItIs) ? matrix + 4 : data + 424, 12);
    const uint32_t motorBits = Load16(motor), isSpecial = Bit(motorBits, 2) && Bit(motorBits, 4) ? 1 : 0;

    // More values than there are registers for: the rest goes on the stack
    Store8(frame.Address(39), d);
    Store8(frame.Address(23), d);
    Store32(frame.Address(68), data + 496);
    Store32(frame.Address(52), matrix + 28);
    Store8(frame.Address(7), b);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(60), direction);
    Store32(frame.Address(44), matrix + 40);
    Store8(frame.Address(31), Load32(data + 364) != kNone ? 1 : 0);
    Call(ctx, base, object_hit_describe, out, character, tag + 908, biped, Load32(data + 160), Load32(data + 172) >> kHasMoved & 1, a,
        isSpecial);

    // What else is needed depends on the way of moving
    switch (Load8(data + 1218))
    {
    case kOnSurface:
        Store8(out + 16, 1);
        Store32(out + 92, Load32(character + 36));
        Store8(out + 100, 0);
        Store32(out + 96, Load32(character + 40));
        break;
    case kFlies:
        Store8(out + 104, c);
        Store8(out + 16, 1);
        break;
    case kFalls:
    case kOther:
        Store8(out + 16, 1);
        break;
    case kLimpA:
    case kLimpB:
    {
        // As fast as the main part of its limp body
        const uint32_t body = Element(Load32(kPhysicsBodies), Load32(data + 160), 144);
        int32_t part = Byte(body + 12);
        if (part < 0 || part >= int32_t(Load32(body + 36)))
            part = -1;
        const uint32_t shape = Load32(Load32(body + 32) + uint32_t(part) * 72 + 64);
        Store8(out + 16, 1);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(out + 108 + i, Real(shape + 224 + i));
        break;
    }
    default:
        return std::nullopt;
    }
    return ctx.r3.u32;
})

// Lets a number that says how fast something goes come nearer to its full strength in this tick, less when it already goes fast.
//   In:  f1 the number; f2 how much of it is held back; r5 1: brakes; r6 the limits {.., +4 from, +8 to, +12 how quickly, +16 how fast};
//        r7 the direction of the controls; r8 the speed; r9 the way it should go, or 0; f3, f4 and f5 more parts
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(82372208, thrust_update, {
    constexpr uint32_t kLeast = 0x8203AA78;  // 0.001
    const uint32_t brakes = ctx.r5.u32, limits = ctx.r6.u32, controls = ctx.r7.u32, speed = ctx.r8.u32, wayTo = ctx.r9.u32;
    const uint32_t value = ctx.r1.u32 + 20;  // the first argument's own place on the stack
    ppc::FlushModeOff flushModeOff(ctx);
    const double held = ctx.f2.f64, bySpeed = ctx.f3.f64, normal = ctx.f4.f64, braking = ctx.f5.f64;
    GuestFrame frame(ctx, base, 32);
    const uint32_t rates = frame.Address(0);
    StoreFloat(value, ctx.f1.f64);
    if (!(Single(Real(limits + 8) - Real(limits + 4)) > Real(kLeast)))
        return float(Real(value));
    const double one = Real(kOne);
    // How far the stick is pushed, at most 1
    const double x = Real(controls), y = Real(controls + 4), z = Real(controls + 8);
    const double length = std::fabs(Single(std::sqrt(Single(Single(y * y + Single(z * z)) + Single(x * x)))));
    const double pushed = length < one ? length : one;
    // How fast it goes the right way, as a part of the highest speed
    double fast;
    if (wayTo != 0)
        fast = Single(Real(speed) * Real(wayTo) +
                      Single(Real(speed + 8) * Real(wayTo + 8) + Single(Real(speed + 4) * Real(wayTo + 4))));
    else
        fast = Single(std::sqrt(Single(Real(speed) * Real(speed) +
                                       Single(Real(speed + 4) * Real(speed + 4) + Single(Real(speed + 8) * Real(speed + 8))))));
    double part = one;
    if (const double highest = Real(limits + 16); highest > Real(kLeast))
        part = KeepInUnit(Single(fast / highest));

    const double share = True(brakes) ? braking : normal;
    StoreFloat(rates + 4, one);
    StoreFloat(rates, one);
    StoreFloat(rates + 12, Real(limits + 12));
    StoreFloat(rates + 8, Real(limits + 12));
    const double target = Single(Single(one - share) * pushed + Single(Single(one - held) * share));
    ctx.f1.f64 = Single(target * Single(part * bySpeed + Single(one - bySpeed)));
    ctx.f2.f64 = one;
    ctx.f3.f64 = Real(TlsSlot(ctx, kGameTime) + 8);
    Call(ctx, base, real_drive_to_target, value, rates);
    return float(Real(value));
})

// How quickly should a flyer turn in this tick, to look where it wants to?
//   In:  r3 the flyer; r4 its controls {.., +12 where it wants to look, .., +108 how quickly it may}
//   Out: f1 = the speed
// (name unconfirmed)
H3_REPLACE_FLOAT(82376A28, flyer_get_turn_speed, {
    const uint32_t flyer = ctx.r3.u32, controls = ctx.r4.u32, data = Data(ctx, flyer);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t angle = frame.Address(32), axis = frame.Address(40), wanted = frame.Address(64), own = frame.Address(112);
    const uint32_t turning = frame.Address(152), rotation = frame.Address(176), between = frame.Address(192);
    const uint32_t flight = Load32(TagData(Load32(data)) + 872);
    const double zero = Real(kZero);
    Call(ctx, base, object_get_relative_velocities, flyer, axis, turning, 0u, 0u);
    // A matrix {forward, left, up} that looks where a direction points, but level
    const auto LookLevel = [&](uint32_t matrix, uint32_t direction) {
        Copy(matrix, direction, 8);
        StoreFloat(matrix + 8, zero);
        Call(ctx, base, vector3d_normalize_with_fallback, matrix, kForward);
        const double x = Real(matrix), y = Real(matrix + 4), z = Single(Real(matrix + 8) * zero);
        StoreFloat(matrix + 20, Single(y * zero - Single(x * zero)));
        StoreFloat(matrix + 12, Single(z - y));
        StoreFloat(matrix + 16, Single(x - z));
        Copy(matrix + 24, kUp, 12);
    };
    // Where it looks now, and where it wants to look
    LookLevel(own, data + 400);
    LookLevel(wanted, controls + 12);
    // The turn from the one to the other, as an axis and an angle
    Call(ctx, base, real_matrix3x3_transpose, wanted, wanted);
    Call(ctx, base, matrix3x3_multiply, own, wanted, between);
    Call(ctx, base, matrix3x3_to_quaternion, between, rotation);
    Call(ctx, base, quaternion_get_axis_angle, rotation, angle, axis);
    double x = Real(axis), y = Real(axis + 4), z = Real(axis + 8), much = Real(angle);
    if (z < zero)
    {
        // Always around the upper end of the axis
        const double minus = Real(kMinusOne);
        x = Single(x * minus);
        y = Single(y * minus);
        z = Single(z * minus);
        much = Single(much * minus);
    }
    // How fast it turns around this axis already
    const double now = Single(Real(turning + 8) * z + Single(Real(turning + 4) * y + Single(x * Real(turning))));
    // How quickly it may turn, how far it is, how strongly it may change, and how fast it turns now
    ctx.f1.f64 = Real(controls + 108);
    ctx.f2.f64 = much;
    ctx.f3.f64 = Real(flight + 56);
    ctx.f4.f64 = now;
    ctx.f5.f64 = Real(kLargest);
    ctx.f6.f64 = zero;
    ctx.f7.f64 = zero;
    Store32(frame.Address(20), angle);
    Store8(frame.Address(15), 0);
    Call(ctx, base, speed_change_to_reach);
    return float(Real(flight + 60) * ctx.f1.f64);
})
