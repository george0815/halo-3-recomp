// Units: bipeds, vehicles, seats and their markers (docs/ROADMAP.md 6.4).
//
// Bipeds (characters on foot) and vehicles: seat markers, turret and seat aiming, weapon markers, crouch offsets and
// per-tick velocities.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <climits>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace actions = h3::native::actions;

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(821214B0, animation_search_modes);
H3_GAME_FUNCTION(821ECAC8, matrix_get_angles);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(823291B0, unit_may_hold_weapon);
H3_GAME_FUNCTION(82353DB8, animation_advance);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(8237E6A8, unit_put_away_weapon);
H3_GAME_FUNCTION(8238CD68, matrix4x3_from_axis_matrix);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;

    // Starts one of the two animations when it exists (its handle is at state + `offset`) and moves it to the two
    // angles at state + `angles`, negated.
    uint32_t AimAtMarker(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t offset, uint32_t angles, uint32_t handle,
        uint32_t block, uint32_t seat, uint32_t extra, uint32_t tag, uint32_t r3)
    {
        // The upper bit of the second half means: there is no such animation
        if (Load16(state + offset + 2) >= 32768)
            return r3;
        // Start it
        r3 = Call(ctx, base, object_play_animation, block, seat, Load32(state + offset), 0u);
        if (!True(r3))
            return r3;
        // Then move it to the place that belongs to the two angles. Set the registers by hand, because floats go in
        // as well
        ctx.f1.f64 = -Real(state + angles);
        ctx.f2.f64 = -Real(state + angles + 4);
        ctx.f3.f64 = Real(kOne);
        ctx.r3.u64 = handle;
        ctx.r4.u64 = tag;
        ctx.r5.u64 = seat;
        ctx.r9.u64 = extra;
        Call(ctx, base, animation_advance);
        return ctx.r3.u32;
    }

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }

    // An object's entry in the object table (16 bytes): +0 its salt, +3 its type, +12 where its data is
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // An object's data from its handle (the same as ObjectOf).
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
}

// During a long jump, a character turns around its middle and not around its feet: corrects its matrix for that, one way ..
// Only for bipeds with a body in the physics (+160) and +1218 of 1 (in the air).
//   In:  r3 biped handle; r4 its matrix, changed in place
//   Out: the rotation adjusted (sub_8238CD68); the position moved up the biped's own up vector by the height that its tag gives
//        (+920),
//        then down by the same height in the world: zero when it stands upright
// (name unconfirmed)
H3_REPLACE_INT(8238E660, motor_leap_turn_matrix, {
    uint32_t handle = ctx.r3.u32, transform = ctx.r4.u32;
    uint32_t object = ObjectOf(ctx, handle);
    // Without a physics body, or not in state 1
    if (Load32(object + 160) == kNone || Load8(object + 1218) != 1)
        return handle;
    GuestFrame frame(ctx, base, 32);
    // The height is in the biped's tag
    double height = Real(objects::RawTagAddress(Load32(object)) + 920);
    // Adjust the rotation
    uint32_t result = Call(ctx, base, matrix4x3_from_axis_matrix, 0x8203AAC8u + 28, transform, transform);
    ppc::FlushModeOff flushModeOff(ctx);
    // Move the position (+40 of the matrix) up along the biped's own up vector (+108)...
    double down = -height;
    StoreFloat(transform + 40, Single(height * Real(object + 108) + Real(transform + 40)));
    StoreFloat(transform + 44, Single(Real(object + 112) * height + Real(transform + 44)));
    // ... and down again along the world's. (0 times the height, for x and y, is what the original does)
    double none = Single(down * Real(kZero));
    StoreFloat(transform + 48, Single(Real(object + 116) * height + Real(transform + 48)));
    StoreFloat(transform + 40, Single(Real(transform + 40) + none));
    StoreFloat(transform + 44, Single(Real(transform + 44) + none));
    StoreFloat(transform + 48, Single(Real(transform + 48) + down));
    return result;
})

// Looks up animation 81, 82 or 83 for the way an object currently stands and holds its weapon.
//   In:  r3 out {two s16}; r4 animation channel; r5 kind: 0, 1 or 2
//   Out: the animation found, or NONE in both halves; r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(8228ED80, animation_channel_find_by_kind, {
    uint32_t out = ctx.r3.u32, unit = ctx.r4.u32, kind = ctx.r5.u32;
    Store16(out, 0xFFFF);
    uint32_t tag = objects::RawTagAddress(Load32(unit + 124));
    Store16(out + 2, 0xFFFF);
    // Which name goes with it?
    uint32_t marker = kind == 1 ? 82u : kind == 0 ? 81u : kind == 2 ? 83u : 0u;
    if (marker == 0)
        return out;
    GuestFrame frame(ctx, base, 48);
    uint32_t found = frame.Address(16);
    Store32(frame.Address(4), 0);
    // Look it up for the way the unit is now (+132 to +140); the answer is two 16-bit numbers
    uint32_t answer = Call(ctx, base, animation_search_modes, found, tag, Load32(unit + 132), Load32(unit + 136), Load32(unit + 140),
        marker);
    uint32_t first = Load16(answer), second = Load16(answer + 2);
    Store16(out, first);
    Store16(out + 2, second);
    return out;
})

// Works out how fast something moved and turned during the last tick, from two saved transforms.
//   In:  r3 object handle; r4 linear velocity out, or 0; r5 angular velocity out, or 0
//   Out: the difference between the transform at +1528 and the one at +1580, per second; r3 = 0 when no time passed
// (name unconfirmed)
H3_REPLACE_INT(8210EBD8, biped_get_tick_velocities, {
    uint32_t linear = ctx.r4.u32, angular = ctx.r5.u32;
    // How long a tick is, in seconds
    double tick = Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    uint32_t object = ObjectOf(ctx, ctx.r3.u32);
    if (!(tick > Real(0x8202490C)))  // written this way round so that "not a number" also ends it, as on the console
        return 0;
    double one = Real(kOne);
    GuestFrame frame(ctx, base, 80);
    if (angular != 0)
    {
        // Turn both rotations into angles. The difference, divided by the time, is how fast it turned
        uint32_t now = frame.Address(0), before = frame.Address(16);
        Call(ctx, base, matrix_get_angles, object + 1528, now);
        Call(ctx, base, matrix_get_angles, object + 1580, before);
        ppc::FlushModeOff flushModeOff(ctx);
        double inverse = Single(one / tick);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(angular + i, Single(Single(Real(now + i) - Real(before + i)) * inverse));
    }
    if (linear != 0)
    {
        ppc::FlushModeOff flushModeOff(ctx);
        double inverse = Single(one / tick);
        // The same for the positions.
        StoreFloat(linear, Single(inverse * Single(Real(object + 1568) - Real(object + 1620))));
        StoreFloat(linear + 4, Single(inverse * Single(Real(object + 1572) - Real(object + 1624))));
        StoreFloat(linear + 8, Single(Single(Real(object + 1576) - Real(object + 1628)) * inverse));
    }
    return 1;
})

// Finds the first unit that is playing one of four animations (56, 57, 43 or 60).
// Units with object flag 7 or 18 set are skipped.
//   In:  r3 out handle
//   Out: r3 = 1 with the unit's handle, else 0
// (name unconfirmed)
H3_REPLACE_INT(82327610, units_find_playing_animation, {
    uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Set up a cursor over objects on the stack. 4099 has the bits of all unit types: give only those
    uint32_t walk = frame.Address(0);
    Store32(walk, 0);
    Store32(walk + 24, 0x86868686);
    Store32(walk + 12, 0);
    Store32(walk + 16, 0);
    Store32(walk + 4, 4099);
    Store32(walk + 20, kNone);
    Store32(walk + 8, 1);
    while (True(Call(ctx, base, object_iterator_next, walk)))
    {
        uint32_t flags = Load32(Load32(walk) + 4);
        // Skip those with either flag
        if ((flags & (1u << 18)) != 0 || (flags & (1u << 7)) != 0)
            continue;
        uint32_t handle = Load32(walk + 20);
        // Is it playing one of the four?
        for (uint32_t marker : { 56u, 57u, 43u, 60u })
            if (True(Call(ctx, base, unit_does_action, handle, marker)))
            {
                Store32(out, handle);
                return 1;
            }
    }
    return 0;
})

// Finds where one of an object's targets is (the spots its model says can be locked on to).
//   In:  r3 request {+4 object, +8 which target or NONE, +32 flags: 2 = ignore}; r4 to r9 where to put the
//        object, the target's index, its definition, one or two markers (52 bytes) and whether there are two
//   Out: r3 = 1 when found. Without a target index only the first two are filled in
// (name unconfirmed)
H3_REPLACE_INT(8227AC38, object_target_get_markers, {
    uint32_t seat = ctx.r3.u32, outUnit = ctx.r4.u32, outSeat = ctx.r5.u32, outEntry = ctx.r6.u32;
    uint32_t first = ctx.r7.u32, second = ctx.r8.u32, two = ctx.r9.u32;
    // The object, if it still exists and isn't to be ignored
    uint32_t unit = Load32(seat + 4);
    if (unit == kNone)
        return 0;
    GuestFrame frame(ctx, base, 304);
    if (Call(ctx, base, object_try_and_get_2, unit, kNone) == 0 || (Load32(seat + 32) & 2) != 0)
        return 0;
    uint32_t index = Load32(seat + 8);
    Store32(outUnit, unit);
    Store32(outSeat, index);
    // The whole object is the target
    if (index == kNone)
        return 1;
    uint32_t unitTag = objects::RawTagAddress(Load32(ObjectOf(ctx, unit)));
    // The list of targets is in its model's tag (32 bytes each)
    uint32_t vehicle = Load32(unitTag + 64);
    if (vehicle == kNone)
        return 0;
    uint32_t vehicleTag = objects::RawTagAddress(vehicle);
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(vehicleTag + 148)))
        return 0;
    uint32_t entry = Load32(vehicleTag + 152) + index * 32;
    Store32(outEntry, entry);
    uint32_t markers = frame.Address(0);
    // A target starts with the name of its markers. There can be one or two of them
    int32_t found = int16_t(Call(ctx, base, object_markers_get, unit, Load32(entry), markers, 2u, 0u));
    if (found == 0)
        return 0;
    // Copy the marker's matrix. (Each marker is 112 bytes, with the matrix at +56)
    Call(ctx, base, memory_copy, first, markers + 56, 52u);
    // Only one
    if (found != 2)
    {
        Store8(two, 0);
        return 1;
    }
    Call(ctx, base, memory_copy, second, markers + 168, 52u);
    Store8(two, 1);
    return 1;
})

// Sets two animations ("l_lift_aim" and "r_lift_aim") from two angles.
//   In:  r3 state {+28 / +32 and +44 / +48 angles, +84 and +88 the animations}; r4 object handle; r6 out
//        matrices; r7 channel; r8 1 to look the animations up again
//   Out: each animation that exists is started on the channel and moved to its (negated) angles
// (name unconfirmed)
H3_REPLACE_INT(82376DA0, object_update_two_axis_animations, {
    uint32_t state = ctx.r3.u32, handle = ctx.r4.u32, extra = ctx.r6.u32, seat = ctx.r7.u32, refresh = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t object = ObjectOf(ctx, handle);
    // From the object to its tag, its model, and the model's animations
    uint32_t animations = object + uint32_t(int32_t(int16_t(Load16(object + 336))));
    uint32_t objectTag = objects::RawTagAddress(Load32(object));
    uint32_t model = objects::RawTagAddress(Load32(objectTag + 64));
    uint32_t graph = objects::RawTagAddress(Load32(model + 12));
    uint32_t last = state;
    // Look up both animations (226 means "any" for the other parts of the name), and remember them
    if ((refresh & 0xFF) != 0)
    {
        uint32_t found = frame.Address(0);
        uint32_t marker = Call(ctx, base, animation_find, found, animations, names::kCurrent, names::kCurrent, names::kLLiftAim);
        Store16(state + 84, Load16(marker));
        Store16(state + 86, Load16(marker + 2));
        marker = Call(ctx, base, animation_find, found, animations, names::kCurrent, names::kCurrent, names::kRLiftAim);
        Store16(state + 88, Load16(marker));
        Store16(state + 90, Load16(marker + 2));
        last = marker;
    }
    // Then set each from its two angles
    last = AimAtMarker(ctx, base, state, 84, 28, handle, animations, seat, extra, graph, last);
    return AimAtMarker(ctx, base, state, 88, 44, handle, animations, seat, extra, graph, last);
})

// Sets a vehicle's two animations "ground_speed" and "steering". The first follows the speed (+40) as a part of the top
// speed in the tag (+884, then +56), the second the value at +48. (See object_update_two_axis_animations, which works
// the same way.)
//   In:  r3 state {+20 and +24 the animations}; r4 vehicle handle; r6 out matrices; r7 channel; r8 1 to look the
//        animations up again
// (name unconfirmed)
H3_REPLACE_INT(823784D0, vehicle_update_speed_animations, {
    uint32_t state = ctx.r3.u32, handle = ctx.r4.u32, extra = ctx.r6.u32, seat = ctx.r7.u32, refresh = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    uint32_t object = ObjectOf(ctx, handle);
    // From the vehicle to its tag, its model, and the model's animations
    uint32_t block = object + uint32_t(int32_t(int16_t(Load16(object + 336))));
    uint32_t first = objects::RawTagAddress(Load32(object));
    uint32_t turret = Load32(first + 884);
    uint32_t second = objects::RawTagAddress(Load32(first + 64));
    uint32_t tag = objects::RawTagAddress(Load32(second + 12));
    uint32_t r3 = state;
    // Look up both animations (226 means "any" for the other parts of the name), and remember them
    if ((refresh & 0xFF) != 0)
    {
        uint32_t found = frame.Address(0);
        uint32_t marker = Call(ctx, base, animation_find, found, block, names::kCurrent, names::kCurrent, names::kGroundSpeed);
        Store16(state + 20, Load16(marker));
        Store16(state + 22, Load16(marker + 2));
        marker = Call(ctx, base, animation_find, found, block, names::kCurrent, names::kCurrent, names::kSteering);
        Store16(state + 24, Load16(marker));
        Store16(state + 26, Load16(marker + 2));
        r3 = marker;
    }
    double zero = Real(kZero), one = Real(kOne);
    // Move an animation to the place that belongs to a number. Set the registers by hand, because floats go in as
    // well
    auto Aim = [&](double angle) {
        ctx.f1.f64 = angle;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = one;
        ctx.r3.u64 = handle;
        ctx.r4.u64 = tag;
        ctx.r5.u64 = seat;
        ctx.r9.u64 = extra;
        Call(ctx, base, animation_advance);
        return ctx.r3.u32;
    };
    // The first one: speed as a part of the top speed
    if (Load16(state + 22) < 32768)
    {
        r3 = Call(ctx, base, object_play_animation, block, seat, Load32(state + 20), 0u);
        if (True(r3))
        {
            double speed = Real(turret + 56), angle = zero;
            if (speed > zero)
            {
                ppc::FlushModeOff flushModeOff(ctx);
                angle = Single(Real(state + 40) / speed);
            }
            r3 = Aim(angle);
        }
    }
    // The second one: the value at +48
    if (Load16(state + 26) < 32768)
    {
        r3 = Call(ctx, base, object_play_animation, block, seat, Load32(state + 24), 0u);
        if (True(r3))
            r3 = Aim(Real(state + 48));
    }
    return r3;
})

// Each tick in a seat: the character doesn't move by itself, but its animation goes on ("idle", unless the seat wants another
// one).
//   In:  r3 object handle
//   Out: r3 = 1 when an animation plays
// (name unconfirmed)
H3_REPLACE_INT(8238A308, motor_seated_move, {
    uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    // `at(96)` is the place that is at +96 in the original's stack
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    Call(ctx, base, record36_initialize, at(96));
    uint32_t headers = Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t data = Data(ctx, object);
    // What it should do: "idle" (12), in its current way of holding itself (226)
    if (Load32(data + 160) != kNone)
    {
        uint32_t parent = headers + ((Load32(data + 16) << 4) & 0x000FFFF0);
        Store32(at(96), 226);
        Store32(at(100), 12);
        // If it sits in a unit (such as a vehicle), the seat (228 bytes each in the vehicle's tag) may ask for
        // something special
        if (objects::ShiftBit(Load8(parent + 3)) & 4099)
        {
            uint32_t parentData = Load32(parent + 12);
            uint32_t seat = Load32(objects::RawTagAddress(Load32(parentData)) + 676) + uint32_t(Short(data + 582) * 228);
            if (((Load32(seat) >> 11) & 1) != 0 && Load16(seat + 66) != 65535)
                Store32(at(124), Load32(at(124)) | 4);
        }
    }
    // Empty records for the answers
    Call(ctx, base, record44_reset, at(160));
    Call(ctx, base, record44_reset, at(204));
    Store16(at(248), 0);
    Store32(at(80), 0);
    Store32(at(84), 0);
    Store32(at(88), 0);
    // Choose the animation for that, and begin it
    Call(ctx, base, object_write_down_animation, object, at(96), at(80), at(144));
    uint32_t result = Call(ctx, base, unit_begin_task, object, 0u, kNone, at(144), 1u, uint32_t(Load8(at(104))));
    return result != 0 ? 1u : 0u;
})

// Lets a character take another weapon into its right or left hand.
//   In:  r3 unit handle; r4 the wish {+0 action: 54 the first weapon, 55 the second, +4 it is already decided, +5, +6}
//   Out: r3 = 1 when it began; refused when the weapon stays the same or the unit may not change it now
// (name unconfirmed)
H3_REPLACE_INT(8237EBC8, action_weapon_switch_begin, {
    uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t data = Data(ctx, unit), kind = Load32(action);
    // Which hand is it about? The first weapon uses both hands (channels 4 and 8) when there is none for the second (+607)
    uint32_t isFirst = kind == actions::kPrimaryWeaponSwitch ? 1 : 0, hand = isFirst == 0 ? 1 : 0;
    uint32_t channels = isFirst ? (Load8(data + 607) == 255 ? 12u : 4u) : 8u;
    // Not decided yet, so check: does it change anything, and does what the unit does now give way to it?
    if (Load8(action + 4) == 0)
    {
        if (Load8(data + hand + 606) == Load8(data + hand + 602))
            return 0;
        if (!True(Call(ctx, base, motor_action_may_begin, unit, kind, channels)))
            return 0;
        if (Load8(data + 372) & 1)
            return 0;
    }
    // Which weapon is it? It carries up to four of them: the list is at +608 (152 * 4)
    uint32_t wanted = data + hand;
    int32_t index = int8_t(Load8(wanted + 606));
    uint32_t weapon = index != -1 ? Load32(data + uint32_t(index + 152) * 4) : kNone;
    // There is one: can the unit use it?
    if (Load8(wanted + 606) != 255)
    {
        if (weapon == kNone)
            return 0;
        if (!True(Call(ctx, base, unit_may_hold_weapon, unit, kNone, weapon)))
            return 0;
    }
    // Start it, and then the animation
    if (True(Call(ctx, base, unit_put_away_weapon, unit, Load32(action), uint32_t(Load8(action + 4)), uint32_t(Load8(action + 5)),
                  uint32_t(Load8(action + 6)), isFirst)))
    {
        uint32_t style = Load8(action + 6);
        Call(ctx, base, unit_draw_wanted_weapon, unit, 226u, style, style, isFirst);
    }
    return 1;
})

// Turns one node of a model (an eye, a turret...) toward a point, as far as it can turn.
//   In:  r3 the point; r4 the node's matrix, changed in place; r5 marker {+4 forward, +28 up}: the way it faces
//   Out: the matrix. The two limits (0x831DB054 sideways, 0x831DB050 up and down) are set on the first call
// (name unconfirmed)
H3_REPLACE_INT(82362490, node_aim_at_point, {
    uint32_t target = ctx.r3.u32, state = ctx.r4.u32, marker = ctx.r5.u32;
    GuestFrame frame(ctx, base, 192);
    auto at = [&](uint32_t offset) { return frame.Address(offset - 80); };
    constexpr uint32_t kGuard = 0x831DB058, kYaw = 0x831DB054, kPitch = 0x831DB050;
    // Fill in the two limits the first time. The game remembers in two bits which ones are done
    uint32_t guard = Load32(kGuard);
    if ((guard & 1) == 0)
    {
        guard |= 1;
        Store32(kYaw, Load32(0x82000974));  // 0.5235988
        Store32(kGuard, guard);
    }
    if ((guard & 2) == 0)
    {
        guard |= 2;
        Store32(kGuard, guard);
        Store32(kPitch, Load32(0x82058800));  // 0.2617994
    }
    // Remember the node's scale, which must not change
    uint32_t kept = Load32(state);
    // Build a matrix that looks the way the marker faces, at the node's position
    Call(ctx, base, matrix4x3_from_forward_and_up, at(112), marker + 4, marker + 28);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(at(152) + i, Load32(state + 40 + i));
    // Where is the point, seen from there? As a direction, and as two angles
    Call(ctx, base, matrix4x3_inverse_transform_point, at(112), target, at(88));
    Call(ctx, base, vector3d_normalize, at(88));
    Call(ctx, base, vector3d_to_angles, at(80), at(88));
    // Keep an angle between -limit and limit. (In the same steps as the original, which matters for "not a number")
    auto clamp = [](double value, double limit) {
        double low = ppc::Neg(limit);
        double high = value > low ? value : low;
        if (!(high < limit))
            return limit;
        return value > low ? value : low;
    };
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Turn no further than the limits, and don't tilt
        ctx.f1.f64 = clamp(Real(at(80)), Real(kYaw));
        ctx.f2.f64 = clamp(Real(at(84)), Real(kPitch));
        ctx.f3.f64 = Real(0x8202251C);  // 0.0
    }
    // Make a rotation of that, and turn the node by it
    Call(ctx, base, matrix4x3_from_angles, at(176));
    uint32_t result = Call(ctx, base, matrix4x3_multiply, at(112), at(176), state);
    Store32(state, kept);
    return result;
})

// The rules of Oddball: gives the mark for a player who carries the ball.
//   In:  r4 player; r5 where to put a 1
//   Out: r3 = 15 for the one with the ball, else NONE
// (name unconfirmed)
H3_REPLACE_INT(822E8428, game_engine_oddball_get_player_mark, {
    // Always note a 1
    GuestFrame frame(ctx, base, 16);
    Store8(ctx.r5.u32, 1);
    return Call(ctx, base, player_find_weapon_of_type, ctx.r4.u32, 2u) == kNone ? kNone : 15u;
})
