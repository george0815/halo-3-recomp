// Functions for tasks of the movement of characters and vehicles (third part), and for the library that packs data (zlib, "deflate").
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8232E838, unit_finish_vehicle_exit);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(82354A18, object_set_forward);
H3_GAME_FUNCTION(82355538, unit_animation_available);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82356178, unit_get_combat_or_armored_mode);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82356738, unit_begin_body_movement);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(8235E850, giant_begin_feet);  // motor_giant_enter_helper
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(8236D598, motor_get_usual_state);
H3_GAME_FUNCTION(8237E5B0, unit_weapon_in_hand_is_overheated);
H3_GAME_FUNCTION(8238B118, motor_task_biped_perch_detach_ended);
H3_GAME_FUNCTION(82395420, unit_begin_simple_animation);
H3_GAME_FUNCTION(82395D50, biped_accelerate);
H3_GAME_FUNCTION(82396320, motor_task_posture_exit_ended);
H3_GAME_FUNCTION(82397730, deflate_begin);
H3_GAME_FUNCTION(82397948, deflate_reset);
H3_GAME_FUNCTION(82397AD8, deflate_flush_pending);
H3_GAME_FUNCTION(82397B98, deflate);
H3_GAME_FUNCTION(82397FA0, deflate_end);
H3_GAME_FUNCTION(823982B0, deflate_fill_window);
H3_GAME_FUNCTION(82399050, inflate_end);
H3_GAME_FUNCTION(82399120, inflate_begin);
H3_GAME_FUNCTION(82399238, inflate);
H3_GAME_FUNCTION(8239AC98, deflate_flush_block);
H3_GAME_FUNCTION(8239B4C8, data_get_adler32);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
    namespace motor_states = h3::native::motor_states;
    using namespace h3::native::cseries::whole_numbers;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    // facts about the kinds of weapons for characters moved by the computer (20 bytes for each)
    constexpr uint32_t kStaysWhenHit = 0x820239F0;  // in the table of the 60 postures, 20 bytes each (byte): 1 = stays like that when hit
    constexpr uint32_t kCosine45 = 0x8202974C;  // 0.7071: the cosine of 45 degrees
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kFourFrames = 0x82058684;  // 0.1333: the seconds of four frames
    constexpr uint32_t kGameAllocate = 0x82286540;  // the game's own function that gives memory
    constexpr uint32_t kGameFree = 0x82286590;  // the game's own function that takes memory back
    constexpr uint32_t kUsualAllocate = 0x8239B4B0;  // the library's own function that gives memory
    constexpr uint32_t kUsualFree = 0x8239B4C0;  // the library's own function that takes memory back
    constexpr uint32_t kNoMemoryText = 0x8273BB18;  // the text for "not enough memory"
    constexpr uint32_t kFlinchTask = 0x8273BC10;  // the functions of the task for flinching

    // The movements at a cover: around its left corner, around its right one, and above it
    struct CoverMoves { uint32_t left, right, above; };

    // A character behind a wall leans out or goes back into cover, with the animation for the side where it is. Gives 1 if there is nothing to
    // do, 0 if it isn't possible now, and otherwise 2, or 1 if there is no such animation
    uint32_t ChangeCover(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t unit, uint32_t wish, bool intoCover, uint32_t task,
        const CoverMoves& moves)
    {
        constexpr uint32_t kIsInCover = 9, kSide = 10;  // in the state "bunker"
        const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + 358);
        if (Load8(state + kIsInCover) == (intoCover ? 1 : 0))
            return 1;
        // The posture that is played now must be an "idle" one
        const uint32_t posture = frame.Address(16), animation = frame.Address(20);
        if (!True(Call(ctx, base, object_get_attachment_pair, unit, animation, posture)) || Load32(posture) != names::kIdle)
            return 0;
        // Is one animation still going over into another? Then it isn't possible now
        const uint32_t mixing = data + SignedShort(data + 336);
        if (Load8(mixing + 69) != 0 && Load32(mixing + 52) != kNone && Load16(mixing + 62) < 0x8000)
            return 0;
        uint32_t move = Load32(animation);
        switch (Load8(state + kSide))
        {
            case 1: move = moves.left; break;
            case 2: move = moves.right; break;
            case 3: move = moves.above; break;
        }
        // With a tenth of a second to go over into it
        const uint32_t atOnce = Load8(wish + 1), action = Load32(wish + 8);
        Store32(frame.Address(4), 31);
        Store8(frame.Address(15), atOnce);
        ctx.f1.f64 = Real(kTenth);
        const uint32_t hasBegun = Call(ctx, base, unit_begin_task_with_animation, unit, task, action, move, names::kIdle, 0u, 15u, 0u);
        Store8(state + kIsInCover, intoCover ? 1u : 0u);
        return hasBegun != 0 ? 2 : 1;
    }
}

// A creature begins to let go of a wall and goes to a place on the ground.
//   In:  r3 unit: the creature
//        r4 the task: +16 the direction, +28 the place
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238B1A0, motor_task_biped_perch_detach_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t priority = Load32(task + 8);
    Store8(frame.Address(15), Load8(task + 1));
    // Here it is noted if only a usual animation could begin. 15 stands for all four channels of the body
    Store32(frame.Address(20), frame.Address(32));
    Store16(frame.Address(6), 15);
    // The task "perch detach" (16) with the animation "climb" (188), "detach" (190); 1 also puts the creature at the new place
    const uint32_t hasBegun = Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kBipedPerchDetach, priority, 190u, 188u, 1u, task + 28,
        task + 16);
    if (hasBegun != 0)
        return 2;
    // Without an animation of its own it is over at once
    if (Load8(frame.Address(32)) != 0)
    {
        Call(ctx, base, motor_task_biped_perch_detach_ended, unit);
        return 1;
    }
    return 0;
})

// A creature lets go of a wall and begins to fly, with an animation, or at once.
//   In:  r3 unit: the creature
//        r4 the task: +12 at once
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238B398, motor_task_biped_perch_takeoff_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // At once: only the state of the movement changes, to flying (4)
    if (Load8(task + 12) != 0)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t wasChanged = Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 4u);
        if (!True(wasChanged))
            return 0;
        return 1;
    }
    Call(ctx, base, object_get_origin, unit, frame.Address(56));
    Call(ctx, base, object_get_orientation, unit, frame.Address(40), 0u);
    const uint32_t isSmooth = Load8(task + 1);
    const uint32_t priority = Load32(task + 8);
    // Here it is noted if only a usual animation could begin. 15 stands for all four channels of the body
    Store32(frame.Address(20), frame.Address(32));
    Store16(frame.Address(6), 15);
    Store8(frame.Address(15), isSmooth);
    // The task "perch takeoff" (12) with the animation "exit" (85); "current" (226) is the way it stands now
    const uint32_t hasBegun = Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kBipedGroundTakeoffSubmit, priority, 85u, 226u, 1u,
        frame.Address(56), frame.Address(40));
    if (hasBegun != 0)
        return ((uint32_t(Load8(frame.Address(32))) == 0 ? 1u : 0u)) + 1;
    return 0;
})

// A character behind a wall begins to go back into cover; the animation depends on the side: left, right or above.
//   In:  r3 unit: the character
//        r4 the task: +1 and +8 how
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238BB18, motor_task_biped_bunker_close_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr CoverMoves kMoves = {names::kCornerCoverLeft, names::kCornerCoverRight, names::kBunkerCover};
    return ChangeCover(ctx, base, frame, unit, task, true, uint32_t(motor_tasks::kBipedBunkerClose), kMoves);
})

// A character behind a wall begins to lean out; the animation depends on the side: left, right or above.
//   In:  r3 unit: the character
//        r4 the task: +1 and +8 how
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(8238BC88, motor_task_biped_bunker_open_begin_2, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr CoverMoves kMoves = {names::kCornerOpenLeft, names::kCornerOpenRight, names::kBunkerOpen};
    return ChangeCover(ctx, base, frame, unit, task, false, uint32_t(motor_tasks::kBipedBunkerOpen), kMoves);
})

// A character begins to stand behind a wall, in cover, with no side chosen.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(8238BDF8, motor_bunker_enter, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t movementOffset = SignedShort(data + 358);
    const uint32_t movement = movementOffset + data;
    // {.., +9 1 = in cover, +10 the side: 1 left, 2 right, 3 above the wall}
    Store16(movement + 4, 0);
    Store8(movement + 8, 0);
    Store8(movement + 9, 1);
    Store8(movement + 10, 3);
    return 1;
})

// Does nothing.
H3_REPLACE_INT(8238E8D8, unused_function_8238e8d8, {
    return ctx.r3.u32;
})

// The movement of a character is made by something else from now on, such as a script. Its body for the physics is made anew for this.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(8238EA98, motor_external_enter, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    const uint32_t movementOffset = SignedShort(data + 358);
    const uint32_t movement = movementOffset + data;
    Store8(movement + 8, 0);
    // +1218 is how the body is supported; 4 is a limp body, which the physics moves already
    if (Load8(data + 1218) != 4)
    {
        Store16(movement + 4, uint32_t(Load16(movement + 4)) | 4);
        Call(ctx, base, object_restart_body, unit, 0u);
    }
    return 1;
})

// A vehicle begins to rush forward for some time.
//   In:  r3 the vehicle
//        r4 the task: +12 how many seconds
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(8238ED88, motor_task_vehicle_surge_begin, {
    const uint32_t vehicle = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t priority = Load32(task + 8);
    const uint32_t mayBegin = Call(ctx, base, motor_action_may_begin, vehicle, priority, 15u);
    if (!True(mayBegin))
        return 0;
    // "Surge" is a task without an animation, so it needs no channel of the body
    const uint32_t slotData = Call(ctx, base, motor_slot_begin, vehicle, 0u, 0u, 15u, Load32(task + 4), priority);
    if (slotData == 0)
        return 0;
    const uint32_t data = Data(ctx, vehicle);
    // In the state of a vehicle, +10 says that it rushes forward now
    Store8(SignedShort(data + 358) + data + 10, 1);
    const double seconds = Real(task + 12);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    // Round it to the nearest whole number
    Store16(slotData + 20, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
    return 2;
})

// Goes on with rushing forward until the time is over.
//   In:  r3 the vehicle
//        r4 slotData: the task's data: +20 the time that is left
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(8238EE70, motor_task_vehicle_surge_update, {
    const uint32_t vehicle = ctx.r3.u32, slotData = ctx.r4.u32;
    constexpr uint32_t kBoosts = 8192;
    // {.., +392 what the driver presses, one bit for each button, ..}. This one stays pressed as long as it goes on
    const uint32_t buttonsAt = Data(ctx, vehicle) + 392, ticksLeftAt = slotData + 20;
    Store32(buttonsAt, Load32(buttonsAt) | kBoosts);
    Store16(ticksLeftAt, Load16(ticksLeftAt) - 1);
    return Short(ticksLeftAt) >= 0 ? 1 : 0;
})

// A vehicle has stopped rushing forward.
//   In:  r3 the vehicle
//   Out: r3 = always 1
H3_REPLACE_INT(8238EEC0, motor_task_vehicle_surge_ended, {
    const uint32_t vehicle = ctx.r3.u32;
    const uint32_t data = Data(ctx, vehicle);
    Store8(SignedShort(data + 358) + data + 10, 0);
    return 1;
})

// A character begins to jump to another place without a way between.
//   In:  r3 unit: the character
//        r4 the task: +12 the goal, +24 how many seconds
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(8238EEF8, motor_task_unit_phase_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t priority = Load32(task + 8);
    const uint32_t mayBegin = Call(ctx, base, motor_action_may_begin, unit, priority, 15u);
    if (True(mayBegin))
    {
        // "Phase" is a task without an animation, so it needs no channel of the body
        const uint32_t slotData = Call(ctx, base, motor_slot_begin, unit, 0u, 0u, 15u, Load32(task + 4), priority);
        if (slotData != 0)
        {
            const uint32_t data = Data(ctx, unit);
            // 12 is the state for it: {.., +8 it begins, +10 (2 bytes) how many ticks are left, +12 the goal}
            const uint32_t wasChanged = Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 12u);
            if (True(wasChanged))
            {
                const double seconds = Real(task + 24);
                const uint32_t movementOffset = SignedShort(data + 358);
                const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
                const double half = Real(kHalf);
                const uint32_t movement = movementOffset + data;
                // Round it to the nearest whole number
                Store16(movement + 10, ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
                Store32(movement + 12, Load32(task + 12));
                Store32(movement + 16, Load32(task + 16));
                const uint32_t goalZ = Load32(task + 20);
                Store8(movement + 8, 1);
                Store32(movement + 20, goalZ);
            }
            return 2;
        }
    }
    return 0;
})

// Goes on with the jump as long as the movement is in this state (12).
//   In:  r3 unit: the character
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(8238F020, motor_task_unit_phase_update, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    return (((Load32(SignedShort(data + 358) + data)) - 12) == 0 ? 1u : 0u);
})

// Somebody turns a vehicle over that lies on its back or on its side. To which side it rolls depends on how it lies and where the person
// stands.
//   In:  r3 the vehicle
//        r4 the task: +12 who does it
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8238F458, motor_task_vehicle_flip_begin, {
    namespace vectors = h3::native::cseries::vectors;
    const uint32_t vehicle = ctx.r3.u32, task = ctx.r4.u32;
    constexpr uint32_t kVehicle = 1;  // a type of object
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t data = Data(ctx, vehicle);
    // Only for one that can't get up by itself
    if (Load8(data + 154) != kVehicle || !True(Call(ctx, base, object_is_upended, vehicle)))
        return 0;
    // The person notes which vehicle they turned over, and when
    const uint32_t helper = Load32(task + 12);
    if (helper != kNone)
    {
        const uint32_t person = Data(ctx, helper);
        Store32(person + 672, vehicle);
        Store32(person + 676, Load32(TlsSlot(ctx, kGameTime) + 12));
    }

    // Over which side does it go?
    enum Side : uint32_t { kFirstSide = 1, kSecondSide = 2, kFromTail = 3, kFromNose = 4 };
    const auto ChooseSide = [&]() -> uint32_t {
        // It stands on its nose or its tail: that is so when the nose points more than 45 degrees up or down
        const vectors::Vector nose = vectors::ReadVector(data + 96);
        if (std::fabs(nose.z) > Real(kCosine45))
            return nose.z < 0 ? kFromNose : kFromTail;
        // Nobody turns it over (a script, for example)
        if (helper == kNone)
            return kFirstSide;
        // Else it rolls away from the person. On which side of the nose do they stand?
        const uint32_t vehicleMatrix = Call(ctx, base, object_get_world_matrix, vehicle, frame.Address(16));
        const uint32_t helperMatrix = Call(ctx, base, object_get_world_matrix, helper, frame.Address(80));
        const vectors::Vector to = vectors::ReadVector(vehicleMatrix + 40), from = vectors::ReadVector(helperMatrix + 40);
        const vectors::Vector way = { Single(to.x - from.x), Single(to.y - from.y), Single(to.z - from.z) };
        const vectors::Vector aside = vectors::Cross({ 0, 0, 1 }, way);
        return Single(nose.x * aside.x + Single(nose.y * aside.y + Single(nose.z * aside.z))) > 0 ? kSecondSide : kFirstSide;
    };
    // {.., +1096 (2 bytes) bits, +1100 (byte) the side, +1101 (byte) for how many ticks so far}
    constexpr uint32_t kIsTurnedOver = 1 << 5;
    Store8(data + 1100, ChooseSide());
    Store16(data + 1096, Load16(data + 1096) | kIsTurnedOver);
    Store8(data + 1101, 0);
    // If it falls on somebody, that counts for the one who turned it over
    const uint32_t owner = frame.Address(0);
    Call(ctx, base, unit_get_damage_owner, helper, owner);
    Call(ctx, base, object_set_vector_192, vehicle, owner, 0u);
    return 1;
})

// A vehicle begins to play an animation.
//   In:  r3 the vehicle
//        r4 the task: +12 and +16 the animation, +20 the time for going over to it
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(8238F5F8, motor_task_vehicle_animation_begin, {
    const uint32_t vehicle = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t animation = Load32(task + 12);
    const double seconds = Real(task + 20);
    const uint32_t mode = Load32(task + 16);
    const uint32_t priority = Load32(task + 8);
    Store8(frame.Address(7), Load8(task + 1));
    const uint32_t data = Data(ctx, vehicle);
    const uint32_t movementOffset = SignedShort(data + 358);
    ctx.f1.f64 = seconds;
    // The task "vehicle animation" (35)
    const uint32_t hasBegun = Call(ctx, base, unit_begin_action, vehicle, motor_tasks::kBipedAnimation, priority, mode, animation, 0u, 0u);
    if (hasBegun != 0)
    {
        // +8 are the bits of the vehicle's state: it seems that this one says that an animation moves it
        Store16(movementOffset + data + 8, 4);
        return 2;
    }
    return 0;
})

// The animation of a vehicle is over.
//   In:  r3 the vehicle
//   Out: r3 = always 1
H3_REPLACE_INT(8238F698, motor_task_vehicle_animation_ended, {
    const uint32_t vehicle = ctx.r3.u32;
    const uint32_t data = Data(ctx, vehicle);
    Store16(SignedShort(data + 358) + data + 8, 3);
    return 1;
})

// Stops an animation that a script has started: the movement goes back to its usual state.
//   In:  r3 unit: the character
//   Out: r3 = 1 if it is done, 0 if there is no usual state
H3_REPLACE_INT(82391410, motor_task_unit_custom_animation_stop_animation_begin, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t usualState = Call(ctx, base, motor_get_usual_state, unit);
    // Nothing to go back to
    if (usualState == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    const uint32_t movementOffset = SignedShort(data + 358);
    const uint32_t movement = movementOffset + data;
    if (Load32(movement) != usualState)
        Call(ctx, base, unit_state_change, movement, unit, usualState);
    return 1;
})

// A strong hit during an animation of a script: the animation is stopped, and the character is asked to answer to the hit.
//   In:  r3 unit: the character
//        r4 the task: +12 how strong
//   Out: r3 = always 0
H3_REPLACE_INT(82391488, motor_task_unit_custom_animation_death_ping_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // +3 is the kind of object, 0 = a character. A hit weaker than 3 doesn't stop the animation
    if (Load8(ObjectEntry(ctx, unit) + 3) == 0 && int8_t(uint32_t(Load8(task + 12))) >= 3)
    {
        const uint32_t mayBegin = Call(ctx, base, motor_action_may_begin, unit, Load32(task + 8), 15u);
        if (True(mayBegin))
        {
            const uint32_t data = Data(ctx, unit);
            const uint32_t movementOffset = SignedShort(data + 358);
            const uint32_t usualState = Call(ctx, base, motor_get_usual_state, unit);
            // 15: all four channels of the body are free again. Then the usual state gets the same task
            Call(ctx, base, motor_stop_slots, unit, 15u, 0u);
            Call(ctx, base, unit_state_change, movementOffset + data, unit, usualState);
            Call(ctx, base, motor_submit_task, unit, task);
        }
    }
    return 0;
})

// A character begins to jump through space: its animation is held, and the body for the physics is changed.
//   In:  r3 unit: the character
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82391F80, motor_state_12_enter, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    const uint32_t partOffset = SignedShort(data + 336);
    const uint32_t part = partOffset + data;
    // This bit holds the animation. Without a body in the physics nothing can stop the character on its way
    Store16(part + 128, uint32_t(Load16(part + 128)) | 1);
    Call(ctx, base, object_remove_bodies_from_world, unit);
    return 1;
})

// A character has jumped through space: its animation goes on, and the physics move it again.
//   In:  r3 unit: the character
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82391FD8, motor_state_12_leave, {
    const uint32_t unit = ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    const uint32_t partOffset = SignedShort(data + 336);
    const uint32_t part = partOffset + data;
    Store16(part + 128, uint32_t(Load16(part + 128)) & ~1u);
    return Call(ctx, base, object_wake_physics, unit);
})

// Counts the time of a jump through space down. At its end the usual state comes back.
//   In:  r3 unit: the character
//   Out: r3 = the next state, or kNone to stay
// (name unconfirmed)
H3_REPLACE_INT(823921C8, motor_state_12_choose_next, {
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    // {.., +358 where the state's own data is, ..}, and in that: {.., +10 (2 bytes) how many ticks are left, ..}
    const uint32_t ticksLeftAt = data + SignedShort(data + 358) + 10;
    Store16(ticksLeftAt, Load16(ticksLeftAt) - 1);
    return Short(ticksLeftAt) <= 0 ? Call(ctx, base, motor_get_usual_state, unit) : kNone;
})

// A small Flood creature begins to go into a body: it is put exactly at the place of the body and plays an animation.
//   In:  r3 unit: the creature
//        r4 the task: +12 the body, +16 for how long
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82392218, motor_task_creature_ground_infect_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t isSmooth = Load8(task + 1);
    const uint32_t priority = Load32(task + 8);
    // Bits for how the animation goes over from the one before
    Store32(frame.Address(4), 29);
    const uint32_t kind = Load32(task + 4);
    const double tenth = Real(kTenth);
    Store8(frame.Address(15), isSmooth);
    ctx.f1.f64 = tenth;
    // The animation "infection_wrestle" (597), with a tenth of a second to go over into it
    const uint32_t slotData = Call(ctx, base, unit_begin_task_with_animation, unit, kind, priority, 226u, 597u, 0u, 15u, 0u);
    if (slotData == 0)
        return 0;
    const double zero = Real(kZero);
    const uint32_t data = Data(ctx, unit);
    const uint32_t partOffset = SignedShort(data + 336);
    const uint32_t part = partOffset + data;
    // The animation begins at its first picture, exactly like the one of the body, so that both fit together
    StoreFloat(part + 104, zero);
    Store16(part + 114, 0);
    StoreFloat(part + 108, zero);
    // The creature is moved by hand from now on, so its own body for the physics isn't needed
    Call(ctx, base, object_wake, unit);
    Call(ctx, base, object_remove_bodies_from_world, unit);
    const uint32_t body = Load32(task + 12);
    // Put it where the body is, turned the same way, and without any speed
    if (body != kNone)
    {
        Call(ctx, base, object_get_origin, body, frame.Address(48));
        Call(ctx, base, object_get_orientation, body, frame.Address(32), frame.Address(16));
        Call(ctx, base, object_move_and_tell, unit, frame.Address(48), frame.Address(32), frame.Address(16), 0u, 0u);
        Call(ctx, base, object_set_velocities_and_wake, unit, kZeroVector, kZeroVector);
    }
    // What the task must know later: the body, and for how long
    Store32(slotData + 16, Load32(task + 12));
    Store16(slotData + 20, Load16(task + 16));
    return 2;
})

// Goes on with taking a body. When the time is over, the body turns into a Flood creature, and the small creature disappears.
//   In:  r3 unit: the small creature
//        r4 slotData: the task's data: +16 the body, +20 the time that is left
//   Out: r3 = 1 while it goes on
H3_REPLACE_INT(82392340, motor_task_creature_ground_infect_update, {
    const uint32_t unit = ctx.r3.u32, slotData = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t body = Load32(slotData + 16), bodyData = Call(ctx, base, object_try_and_get_and_verify_type, body, 1u);
    // The body has begun to change: all goes well, but it takes some time
    if (bodyData != 0 && True(Call(ctx, base, unit_does_action, body, actions::kGetInfected)))
    {
        const uint32_t timeLeft = Load16(slotData + 20) - 1;
        Store16(slotData + 20, timeLeft);
        if (Single(double(int16_t(timeLeft))) > Real(kZero))
            return 1;
        // Now the body must change its form. If it can't, take it away
        const uint32_t definition = TagData(Load32(bodyData)), form = Load32(definition + 1112);
        if (form == kNone)
            Call(ctx, base, object_delete, body);
        else
        {
            // The action: {change its form, +4 into what, +8 the effect, +12 and +13 0, +14 nobody, +15 1, .., 52 bytes}
            const uint32_t action = frame.Address(16);
            SetToZero(action, 52);
            Store32(action, actions::kHostileMorph);
            Store32(action + 4, form);
            Store32(action + 8, Load32(definition + 1128));
            Store8(action + 14, kNone);
            Store8(action + 15, 1);
            if (!True(Call(ctx, base, object_submit_action, body, action)))
                Call(ctx, base, object_delete, Load32(slotData + 16));
            else if (Load32(bodyData + 364) != kNone)
                Call(ctx, base, unit_speak, Load32(slotData + 16), h3::native::cries::kDeathReanimated, kNone, 13u, 0u, 0u);
        }
    }
    // The little creature is used up
    Call(ctx, base, object_delete, unit);
    return 0;
})

// Taking a body is stopped, for example because the small creature was shot. The body becomes free and stumbles.
//   In:  r3 unit: the small creature
//        r4 slotData: the task's data: +16 the body
//   Out: r3 = always 1
H3_REPLACE_INT(823924B8, motor_task_creature_ground_infect_interrupted, {
    const uint32_t unit = ctx.r3.u32, slotData = ctx.r4.u32;
    constexpr uint32_t kEverySlot = 15, kRequestBytes = 16, kActionBytes = 52;
    constexpr uint32_t kUsualStrength = 2, kPartOfBody = 1;  // how hard the body is hit, and which part of it (which one isn't known)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // It hangs on nothing: the physics moves it again
    if (Load32(Data(ctx, unit) + 16) == kNone)
        Call(ctx, base, object_wake_physics, unit);
    const auto Body = [&] { return Load32(slotData + 16); };
    const uint32_t body = Body(), bodyData = Call(ctx, base, object_try_and_get_and_verify_type, body, 1u);
    // Only if the body is being taken over now, and there is a form that it would turn into (+1112 of its tag)
    if (bodyData == 0 || !True(Call(ctx, base, unit_does_action, body, actions::kGetInfected)) || Load32(TagData(Load32(bodyData)) + 1112) == kNone)
        return 1;
    Call(ctx, base, motor_stop_slots, body, uint32_t(kEverySlot), 0u);
    // It takes out its weapon again {(byte) 1, +1 (byte) at once, +4 the task, +8 no action, +12 and +13 (bytes) two marks}
    const uint32_t request = frame.Address(64);
    Store8(request, 1);
    Store8(request + 1, 0);
    Store32(request + 4, motor_tasks::kWeaponDraw);
    Store32(request + 8, kNone);
    Store8(request + 12, 1);
    Store8(request + 13, 1);
    Call(ctx, base, motor_submit_task, Body(), request);
    // And it stumbles, as if it were hit from the front {the action, +4 (byte) how hard, +5 (byte) which part of the body, +8 which way it is
    // pushed: against the way in which it looks, +20 (byte) that way is known, .., all else is 0}
    const uint32_t hit = frame.Address(0);
    SetToZero(hit, kActionBytes);
    Store32(hit, actions::kPing);
    Store8(hit + 4, kUsualStrength);
    Store8(hit + 5, kPartOfBody);
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(hit + 8 + at, Single(Real(bodyData + 96 + at) * Real(kMinusOne)));
    Store8(hit + 20, 1);
    Call(ctx, base, object_submit_action, Body(), hit);
    return 1;
})

// Says whether a small creature is in the air.
//   In:  r3 unit: the creature
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82392F68, motor_creature_ground_is_airborne, {
    const uint32_t unit = ctx.r3.u32;
    return (uint32_t(Load16(Data(ctx, unit) + 364)) >> 5) & 1;
})

// A giant begins to move by itself: its feet are looked up.
//   In:  r3 the giant
//   Out: r3 = always 1
H3_REPLACE_INT(823932F0, motor_giant_enter, {
    const uint32_t giant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, giant);
    const uint32_t value = SignedShort(data + 358);
    Call(ctx, base, giant_begin_feet, giant);
    Store8(value + data + 8, 0);
    return 1;
})

// Begins an animation for a task, if the character has exactly this one.
//   In:  r3 unit: the character
//        r4 kind: the kind of task
//        r5 the task: +12 and +16 the animation, +20 the time, +24 whether there is a direction, +28 the direction
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82395420, unit_begin_simple_animation, {
    const uint32_t unit = ctx.r3.u32, kind = ctx.r4.u32, task = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Here it is noted if there is only a substitute for the animation, which isn't good enough
    const uint32_t isSubstitute = frame.Address(16);
    Store8(isSubstitute, 0);
    if (!True(Call(ctx, base, unit_animation_available, unit, Load32(task + 12), Load32(task + 16), isSubstitute)) || Load8(isSubstitute) != 0)
        return 0;
    // The ninth argument lies on the stack
    Store8(frame.Address(7), Load8(task + 1));
    ctx.f1.f64 = Real(task + 20);
    if (Call(ctx, base, unit_begin_action, unit, kind, Load32(task + 8), Load32(task + 16), Load32(task + 12), 0u, 0u) == 0)
        return 0;
    // Turn the character, unless it hangs on something (+16) that turns it
    if (Load8(task + 24) != 0 && Load32(Data(ctx, unit) + 16) == kNone)
        Call(ctx, base, object_set_forward, unit, task + 28);
    return 2;
})

// A character is stunned for some time. With some kinds, the time also gets longer by chance, and they fall down.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(82395740, motor_task_biped_stun_begin, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kStunSeconds = 820, kFallsDown = 10, kFlies = 3, kIsStunned = 2;
    constexpr int32_t kMostTicks = 255;  // the time is kept in one byte (+1170)
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data));
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    const int32_t wished = int32_t(ToWhole(Single(Real(definition + kStunSeconds) * ticksPerSecond + Real(kHalf))));
    Store8(data + 1170, uint32_t(wished < kMostTicks ? wished : kMostTicks));
    Call(ctx, base, unit_speak, unit, h3::native::cries::kStun, kNone, 13u, 0u, 0u);
    // Only some kinds fall down, and only if they don't fly
    const uint32_t ticks = Load8(data + 1170);
    if (ticks <= 1 || ((Load32(definition + 784) >> kFallsDown) & 1) == 0 || Load8(data + 1218) == kFlies)
        return 1;
    // Up to half of the time is added by chance. The random numbers of the game itself are the same each time a film is played
    const uint32_t more = NextRandomBelow(TlsSlot(ctx, tls::kRandomState), int32_t(ticks / 2));
    Store8(data + 1170, Load8(data + 1170) + more);
    // From now on the physics moves the body
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, uint32_t(kIsStunned));
    return 1;
})

// A character has left its seat and stands on the ground, or falls.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(82395C60, motor_task_biped_vehicle_exit_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kStands = 1, kMustTellVehicle = 2;
    GuestFrame frame(ctx, base, 80);
    // {.., +16 the vehicle, .., +358 where its state is, .., +362 where the task's own data is: here only bits}
    const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + 358), vehicle = Load32(data + 16);
    const uint32_t bits = Load32(data + SignedShort(data + 362)), mustTell = (bits & kMustTellVehicle) != 0 ? 1 : 0;
    // Which state comes next goes here, if it must change
    const uint32_t nextAt = frame.Address(0);
    Store32(nextAt, kNone);
    Call(ctx, base, unit_start_and_keep_movement, unit, bits & kStands, 0u, 1u, mustTell, nextAt);
    if (True(mustTell))
        Call(ctx, base, unit_finish_vehicle_exit, unit, vehicle);
    const uint32_t next = Load32(nextAt);
    if (next != kNone)
        Call(ctx, base, unit_state_change, state, unit, next);
    // Nothing was said about it: a character (0) stands or falls
    else if (Load8(ObjectEntry(ctx, unit) + 3) == 0)
        Call(ctx, base, unit_state_change, state, unit, uint32_t((bits & kStands) != 0 ? motor_states::kGround : motor_states::kAirborne));
    return 1;
})

// A character gets a push, such as from an explosion.
//   In:  r3 unit: the character
//        r4 the task: +12 the push
//   Out: r3 = always 1
H3_REPLACE_INT(82396160, motor_task_biped_accelerate_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // All other arguments are only handed on
    Call(ctx, base, biped_accelerate, unit, task + 12);
    return 1;
})

// A character begins to leave its posture, with one of two animations, or at once.
//   In:  r3 unit: the character
//        r4 the task: +12 whether it stands after it, +13 at once, +14 which animation
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(82396188, motor_task_posture_exit_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kGoesOn = 2, kLimpBody = 4, kExitPatrol = 86;  // (the last is the game's name "exit_patrol")
    const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + 358);
    // Only out of a posture, or with a limp body
    const bool isLimp = Load8(data + 154) == 0 && Load8(data + 1218) == kLimpBody;
    if (!isLimp && Load32(state) != motor_states::kExternal)
        return 0;
    const auto Begin = [&](uint32_t animation)
    {
        // The arguments 9 and 10 lie on the stack: 29, and whether it is smooth
        Store32(frame.Address(4), 29);
        Store8(frame.Address(15), Load8(task + 1));
        ctx.f1.f64 = Real(kTenth);
        const uint32_t begun = Call(ctx, base, unit_begin_task_with_animation, unit, 32u, Load32(task + 8), names::kCurrent, animation, 0u, 15u, 0u);
        // What the task must know later: whether the character stands after it
        if (begun != 0)
            Store8(begun + 16, Load8(task + 12));
        return begun != 0;
    };
    if (Load8(task + 13) == 0)
    {
        // May the character do that now?
        if (Load8(task + 1) == 0 && !True(Call(ctx, base, motor_action_may_begin, unit, Load32(task + 8), 1u)))
            return 0;
        // A character that only stood around so far can have an animation of its own for it
        if ((Load8(task + 14) != 0 && Begin(kExitPatrol)) || Begin(names::kExit))
            return kGoesOn;
    }
    // Without an animation: stand as usual
    Call(ctx, base, unit_begin_moving_animation, unit, Call(ctx, base, unit_get_combat_or_armored_mode, unit), names::kCurrent, names::kCurrent,
        names::kIdle);
    Call(ctx, base, unit_state_change, state, unit, uint32_t(Load8(task + 12) == 0 ? motor_states::kAirborne : motor_states::kGround));
    return 1;
})

// A character has left its posture and stands, or falls.
//   In:  r3 unit: the character
//        r4 slotData: the task's data: +16 whether it stands
//   Out: r3 = always 1
H3_REPLACE_INT(82396320, motor_task_posture_exit_ended, {
    const uint32_t unit = ctx.r3.u32, slotData = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Data(ctx, unit);
    const uint32_t movementOffset = SignedShort(data + 358);
    // Stand as usual again. 226 is "current": the weapon that is held now, and so on
    const uint32_t mode = Call(ctx, base, unit_get_combat_or_armored_mode, unit);
    Call(ctx, base, unit_begin_moving_animation, unit, mode, 226u, 226u, 12u);
    // State 0 is on the ground, 1 in the air
    const uint32_t falls = Load8(slotData + 16) == 0 ? 1u : 0u;
    Call(ctx, base, unit_state_change, movementOffset + data, unit, falls);
    return 1;
})

// Leaving a posture is stopped: the same as at its normal end.
//   In:  r3 unit: the character
//        r4 slotData: the task's data
//   Out: r3 = always 1
H3_REPLACE_INT(823963A8, motor_task_posture_exit_interrupted, {
    const uint32_t unit = ctx.r3.u32, slotData = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, motor_task_posture_exit_ended, unit, slotData);
    return 1;
})

// A character begins the animation for throwing a grenade: with the weapon in the hand if there is one for this, otherwise the general
// one.
//   In:  r3 unit: the character
//        r4 the task: +1, +4 and +8 how
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82396790, motor_task_grenade_throw_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kHasBegun = 2;
    const uint32_t data = Data(ctx, unit), isOverheated = Call(ctx, base, unit_weapon_in_hand_is_overheated, unit, 0u);
    const auto Begin = [&](uint32_t animation, uint32_t posture)
    {
        const uint32_t action = Load32(task + 8), request = Load32(task + 4);
        Store8(frame.Address(7), Load8(task + 1));
        ctx.f1.f64 = Real(kFourFrames);
        return Call(ctx, base, unit_begin_action, unit, request, action, animation, posture, 0u, 0u) != 0;
    };
    const auto BeginAny = [&]
    {
        // There is an animation of its own for a weapon that is too hot
        if (True(isOverheated) && Begin(names::kThrowOverheated, names::kCurrent))
            return true;
        if (Begin(names::kThrowGrenade, names::kCurrent))
            return true;
        // Standing or crouching: try the animation of the usual posture, if it isn't in that one already
        const uint32_t now = Data(ctx, unit), movement = Load32(now + SignedShort(now + 358)), posture = frame.Address(16);
        if (movement != 0 && movement != 7)
            return false;
        if (!True(Call(ctx, base, object_get_attachment_pair, unit, posture, frame.Address(20))) || Load32(posture) == names::kCombat)
            return false;
        return Begin(names::kThrowGrenade, names::kCombat);
    };
    if (!BeginAny())
        return 0;
    // The body turns to where the character aims, unless it sits
    if (Load32(data + 16) == kNone)
        Call(ctx, base, object_set_forward, unit, Data(ctx, unit) + 424);
    return kHasBegun;
})

// A character begins the animation for using a piece of equipment.
//   In:  r3 unit: the character
//        r4 the task: +1, +4 and +8 how
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82396930, motor_task_equipment_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kGoesOn = 2;
    const uint32_t data = Data(ctx, unit), posture = frame.Address(16);
    const auto Begin = [&](uint32_t forPosture)
    {
        // Whether it is smooth lies on the stack, as the ninth argument
        Store8(frame.Address(7), Load8(task + 1));
        ctx.f1.f64 = Real(kFourFrames);
        return Call(ctx, base, unit_begin_action, unit, Load32(task + 4), Load32(task + 8), names::kThrowEquipment, forPosture, 0u, 0u) != 0;
    };
    // The animation for the posture in which the character is now
    if (!Begin(names::kCurrent))
    {
        // It has none for this posture. On the ground or on a wall, try the one of the posture "combat"
        const uint32_t state = Load32(data + SignedShort(data + 358));
        if (state != motor_states::kGround && state != motor_states::kClimb)
            return 0;
        // It is in this posture already, so there is no such animation at all
        if (!True(Call(ctx, base, object_get_attachment_pair, unit, posture, frame.Address(20))) || Load32(posture) == names::kCombat)
            return 0;
        if (!Begin(names::kCombat))
            return 0;
    }
    // It doesn't sit in anything: turn it to where it looks
    if (Load32(data + 16) == kNone)
        Call(ctx, base, object_set_forward, unit, Data(ctx, unit) + 424);
    return kGoesOn;
})

// A character in a posture is hit. A light hit is only a small movement; a strong one ends the posture. Characters of the
// computer that keep their posture when they are hit take a medium hit like a light one.
//   In:  r3 unit: the character
//        r4 the task: +12 how strong
//   Out: r3 = 2 if it goes on, 1 if it is done, 0 if it isn't possible
H3_REPLACE_INT(82396F60, motor_task_biped_posture_ping_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kAllSlots = 15, kIsLimp = 2048, kPostureBytes = 20;
    constexpr int32_t kMedium = 2, kStrong = 3;  // how strong the hit is; less is light
    if (!True(Call(ctx, base, motor_action_may_begin, unit, Load32(task + 8), kAllSlots)))
        return 0;
    const uint32_t data = Data(ctx, unit), actor = Load32(data + 364);
    // A character of the computer: is it in a posture in which it stays, for example injured at a wall?
    bool staysInIt = false;
    if (actor != kNone)
    {
        const uint32_t posture = Call(ctx, base, actor_get_posture, actor);
        staysInIt = int32_t(posture) > 0 && Load8(kStaysWhenHit + posture * kPostureBytes) != 0;
    }
    // Then a medium hit counts as a light one
    const int32_t strength = int8_t(Load8(task + 12));
    const bool isLessened = strength == kMedium && staysInIt;
    if (strength < kMedium || isLessened)
    {
        // Only flinch
        const uint32_t flinch = frame.Address(0);
        Call(ctx, base, memory_copy, flinch, task, 60u);
        Store8(flinch + 12, isLessened ? 1 : uint32_t(strength));
        return CallIndirect(ctx, base, Load32(kFlinchTask), unit, flinch);
    }
    // Any stronger one: free all channels of the body and stand as usual
    const uint32_t state = data + SignedShort(data + 358);
    Call(ctx, base, motor_stop_slots, unit, kAllSlots, 0u);
    Call(ctx, base, unit_begin_moving_animation, unit, Call(ctx, base, unit_get_combat_or_armored_mode, unit), names::kCurrent, names::kCurrent,
        names::kIdle);
    Call(ctx, base, unit_state_change, state, unit, 0u);
    // Ask for the hit again. Now the usual state answers, not the posture
    const uint32_t answer = Call(ctx, base, motor_submit_task, unit, task);
    if (strength >= kStrong && (actor == kNone || staysInIt))
        Store16(data + 1096, uint32_t(Load16(data + 1096)) | kIsLimp);
    return answer;
})

// Makes a character fall at once.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(82397370, motor_task_biped_force_airborne_begin, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    Call(ctx, base, unit_state_change, SignedShort(data + 358) + data, unit, 1u);
    return 1;
})

// A character begins to get ready for a jump: a simple animation.
//   In:  r3 unit: the character
//        r4 the task
//   Out: r3 = 2 if it begins, otherwise 0
H3_REPLACE_INT(82397598, motor_task_biped_leap_anticipation_begin, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32;
    return Call(ctx, base, unit_begin_simple_animation, unit, 41u, task);
})

// (zlib) Packs a block of data at once.
//   In:  r3 packedSizeAt: gets the size of the packed data
//        r4 level: how hard to try, 0 to 9
//        r5 owner: handed on to the functions for memory
//        r6 the stream: from where, to where, and how much
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(823975B8, deflate_pack_all, {
    const uint32_t packedSizeAt = ctx.r3.u32, level = ctx.r4.u32, owner = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // The stream: {from where, +4 how much, .., +12 where to, +16 how much room, +20 how much was written, +24 a text about
    // what went wrong, +28 the state, +32 and +36 the functions for memory, +40 what they get}
    Store32(stream + 40, owner);
    Store32(stream + 32, kGameAllocate);
    Store32(stream + 36, kGameFree);
    // 15: a window of 32,768 bytes
    const uint32_t error = Call(ctx, base, deflate_begin, stream, level, 0u, 15u);
    if (error != 0)
        return error;
    // 4 ("finish"): all of the data is there, so do it in one go
    const uint32_t state = Call(ctx, base, deflate, stream, 4u);
    // 1 is the end of the data. 0 means that there wasn't enough room, which is the error -5 here
    if (state != 1)
    {
        Call(ctx, base, deflate_end, stream);
        if (state == 0)
            return 0xFFFFFFFB;
        return state;
    }
    Store32(packedSizeAt, Load32(stream + 20));
    return Call(ctx, base, deflate_end, stream);
})

// (zlib) Unpacks a block of data at once.
//   In:  r3 target: where to
//        r4 sizeAt: how much room there is; gets the size of the unpacked data
//        r5 source: the packed data
//        r6 sourceSize: its size
//        r9 owner: handed on to the functions for memory
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(82397660, inflate_unpack_all, {
    const uint32_t target = ctx.r3.u32, sizeAt = ctx.r4.u32, source = ctx.r5.u32, sourceSize = ctx.r6.u32, owner = ctx.r9.u32;
    GuestFrame frame(ctx, base, 80);
    // The stream lies on the stack; what is in it, see deflate_pack_all
    Store32(frame.Address(40), owner);
    const uint32_t room = Load32(sizeAt);
    Store32(frame.Address(12), target);
    Store32(frame.Address(0), source);
    Store32(frame.Address(16), room);
    Store32(frame.Address(4), sourceSize);
    Store32(frame.Address(32), kGameAllocate);
    Store32(frame.Address(36), kGameFree);
    const uint32_t error = Call(ctx, base, inflate_begin, frame.Address(0));
    if (error != 0)
        return error;
    // 4 ("finish"): all of the data is there, so do it in one go
    const uint32_t state = Call(ctx, base, inflate, frame.Address(0), 4u);
    // 1 is the end of the data. 0 means that there wasn't enough room, which is the error -5 here
    if (state != 1)
    {
        const uint32_t stream = frame.Address(0);
        Call(ctx, base, inflate_end, stream);
        if (state == 0)
            return 0xFFFFFFFB;
        return state;
    }
    // +20 of the stream is how much was written
    Store32(sizeAt, Load32(frame.Address(20)));
    const uint32_t streamNow = frame.Address(0);
    return Call(ctx, base, inflate_end, streamNow);
})

// (zlib: deflateInit2) Prepares packing: asks for memory for the window of the last bytes and for the tables with which repeats are
// found.
//   In:  r3 the stream
//        r4 level: how hard to try, 0 to 9, or kNone for the usual 6
//        r6 windowBits: how large the window is (15 is 32,768 bytes); below 0 for data without a header
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(82397730, deflate_begin, {
    const uint32_t stream = ctx.r3.u32, level = ctx.r4.u32, windowBits = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kWrongArgument = -2, kNoMemory = -4;
    constexpr uint32_t kUsualLevel = 6, kMostLevel = 9, kLeastBits = 9, kMostBits = 15, kStateBytes = 5816;
    if (stream == 0)
        return kWrongArgument;
    Store32(stream + 24, 0);
    // No functions for memory were given: take the usual ones
    if (Load32(stream + 32) == 0)
    {
        Store32(stream + 40, 0);
        Store32(stream + 32, kUsualAllocate);
    }
    if (Load32(stream + 36) == 0)
        Store32(stream + 36, kUsualFree);
    // A negative size: without the usual head. Windows of 512 to 32,768 bytes
    const bool hasHeader = int32_t(windowBits) >= 0;
    const uint32_t levelNow = level == kNone ? kUsualLevel : level, bits = hasHeader ? windowBits : 0 - windowBits;
    if (bits < kLeastBits || bits > kMostBits || levelNow > kMostLevel)
        return kWrongArgument;
    const auto Allocate = [&](uint32_t count, uint32_t bytes) { return CallIndirect(ctx, base, Load32(stream + 32), Load32(stream + 40), count,
        bytes); };
    const uint32_t state = Allocate(1, kStateBytes);
    if (state == 0)
        return kNoMemory;
    Store32(stream + 28, state);
    Store32(state, stream);
    Store32(state + 24, hasHeader ? 0 : 1);
    Store32(state + 40, bits);
    // The table with which repeats are found has 32,768 places: {+68 how many, +72 how many bits, +76 a mask, +80 the shift for the next byte}
    Store32(state + 72, 15);
    Store32(state + 76, 0x7FFF);
    Store32(state + 68, 0x8000);
    Store32(state + 80, 5);
    const uint32_t windowSize = ShiftBit(bits);
    Store32(state + 36, windowSize);
    Store32(state + 44, windowSize - 1);
    // The window (twice as large, so that it must be moved less often), for each place in it the one before with the same bytes, and
    // the table with the newest place for each number
    Store32(state + 48, Allocate(windowSize, 2));
    Store32(state + 56, Allocate(Load32(state + 36), 2));
    Store32(state + 60, Allocate(Load32(state + 68), 2));
    // 16,384 letters and repeats at most in one block. The room for them is also used for the output
    Store32(state + 5780, 0x4000);
    const uint32_t pending = Allocate(0x4000, 4), blockSize = Load32(state + 5780);
    Store32(state + 8, pending);
    Store32(state + 12, blockSize * 4);
    if (Load32(state + 48) == 0 || Load32(state + 56) == 0 || Load32(state + 60) == 0 || pending == 0)
    {
        // Something is missing: give all back
        Store32(stream + 24, Load32(kNoMemoryText));
        Call(ctx, base, deflate_end, stream);
        return kNoMemory;
    }
    Store32(state + 124, levelNow);
    Store32(state + 128, 0);
    Store32(state + 5788, pending + (blockSize & ~1u));
    Store32(state + 5776, pending + blockSize * 3);
    Store8(state + 29, 8);  // the only way of packing that there is ("deflated")
    return Call(ctx, base, deflate_reset, stream);
})

// (zlib: flush_pending) Copies as much packed data as possible to where it shall go.
//   In:  r3 the stream
//   Out: r3 = a leftover
H3_REPLACE_INT(82397AD8, deflate_flush_pending, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = Load32(stream + 28);
    // The stream says how much room there is, the state how much waits (+20) and from where on (+16)
    const uint32_t room = Load32(stream + 16);
    const uint32_t waiting = Load32(state + 20);
    const uint32_t count = waiting > room ? room : waiting;
    if (count == 0)
        return stream;
    const uint32_t wasCopied = Call(ctx, base, memory_copy, Load32(stream + 12), Load32(state + 16), count);
    const uint32_t stateNow = Load32(stream + 28);
    // Both go on by as much as was copied
    Store32(stream + 12, Load32(stream + 12) + count);
    Store32(stateNow + 16, Load32(stateNow + 16) + count);
    const uint32_t roomBefore = Load32(stream + 16);
    const uint32_t stateThen = Load32(stream + 28);
    Store32(stream + 20, Load32(stream + 20) + count);
    Store32(stream + 16, roomBefore - count);
    Store32(stateThen + 20, Load32(stateThen + 20) - count);
    const uint32_t stateLast = Load32(stream + 28);
    // Something still waits. If not, begin at the start of the room (+8) again
    if (Load32(stateLast + 20) != 0)
        return wasCopied;
    Store32(stateLast + 16, Load32(stateLast + 8));
    return wasCopied;
})

// (zlib: deflateEnd) Ends packing and gives all memory back.
//   In:  r3 the stream
//   Out: r3 = 0, or an error (below 0)
H3_REPLACE_INT(82397FA0, deflate_end, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (stream != 0)
    {
        const uint32_t state = Load32(stream + 28);
        // -2 (at the end) is a wrong argument
        if (state != 0)
        {
            const uint32_t status = Load32(state + 4);
            // The three states that there are: 42 it has just begun, 113 it is at work, 666 it is done
            if (status == 42 || status == 113 || status == 666)
            {
                // Give back the four pieces of memory in the opposite order in which they were taken, then the state itself
                const uint32_t pending = Load32(state + 8);
                if (pending != 0)
                    CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), pending);
                const uint32_t heads = Load32(Load32(stream + 28) + 60);
                if (heads != 0)
                    CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), heads);
                const uint32_t previous = Load32(Load32(stream + 28) + 56);
                if (previous != 0)
                    CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), previous);
                const uint32_t window = Load32(Load32(stream + 28) + 48);
                if (window != 0)
                    CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), window);
                CallIndirect(ctx, base, Load32(stream + 36), Load32(stream + 40), Load32(stream + 28));
                Store32(stream + 28, 0);
                // -3 means that it was ended in the middle of the work, so something is missing
                if (status != 113)
                    return 0;
                return 0xFFFFFFFD;
            }
        }
    }
    return 0xFFFFFFFE;
})

// (zlib: longest_match) Finds the longest earlier place in the window with the same bytes as now.
//   In:  r3 state: the state of packing
//        r4 candidate: the first place to compare
//   Out: r3 = how many bytes are the same
H3_REPLACE_INT(823980B0, deflate_find_longest_match, {
    constexpr uint32_t kLongest = 258, kRest = 262;  // a match can't be longer; and this many bytes at the end of the window are left out
    const uint32_t state = ctx.r3.u32;
    const uint32_t windowSize = Load32(state + 36), mask = Load32(state + 44), window = Load32(state + 48);
    const uint32_t previous = Load32(state + 56);  // for each place in the window the one before it with the same beginning
    const uint32_t position = Load32(state + 100), lookahead = Load32(state + 108);
    // Not farther back than the window reaches
    const uint32_t limit = position > windowSize - kRest ? position - (windowSize - kRest) : 0;
    // The settings of packing: how many places to try (less if the last match was good already), and when to be content
    uint32_t best = Load32(state + 112), triesLeft = Load32(state + 116);
    if (best >= Load32(state + 132))
        triesLeft >>= 2;
    const uint32_t enough = std::min(Load32(state + 136), lookahead);

    const uint32_t scan = window + position;
    uint32_t candidate = ctx.r4.u32;
    do
    {
        const uint32_t match = window + candidate;
        const auto IsSame = [&](uint32_t i) { return Load8(match + i) == Load8(scan + i); };
        // It is only better if it also has the byte where the best one ends. Then look at the beginning
        if (IsSame(best) && IsSame(best - 1) && IsSame(0) && IsSame(1))
        {
            uint32_t length = 3;  // (all places in the table have the third byte in common, too)
            while (length < kLongest && IsSame(length))
                ++length;
            if (int32_t(length) > int32_t(best))
            {
                Store32(state + 104, candidate);
                best = length;
                if (int32_t(length) >= int32_t(enough))
                    break;
            }
        }
        candidate = Load16(previous + (candidate & mask) * 2);
    } while (candidate > limit && --triesLeft != 0);
    return std::min(best, lookahead);
})

// (zlib: fill_window) Reads more data into the window. When it is full, the second half is moved to the first, and all places in the
// tables are changed by this.
//   In:  r3 state: the state of packing
//   Out: r3 = a leftover
H3_REPLACE_INT(823982B0, deflate_fill_window, {
    constexpr uint32_t kRest = 262, kShortest = 3;  // the longest match and a bit more; the shortest match
    // In the state of packing
    constexpr uint32_t kSize = 36, kWindow = 48, kRoom = 52, kPrevious = 56, kHeads = 60, kHash = 64, kHeadCount = 68, kHashMask = 76;
    constexpr uint32_t kHashShift = 80, kBlockStart = 84, kPosition = 100, kMatchStart = 104, kLookahead = 108;
    // In the stream: the next byte and how many there are, how many were read, its state, and the check number
    constexpr uint32_t kNextIn = 0, kAvailable = 4, kTotalIn = 8, kStreamState = 28, kChecksum = 48;
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t size = Load32(state + kSize);
    const auto Add32 = [](uint32_t at, uint32_t by) { Store32(at, Load32(at) + by); };

    // Moves the second half of the window to the front. What a table says about places in the first half is forgotten
    const auto MoveWindow = [&] {
        const uint32_t window = Load32(state + kWindow);
        Call(ctx, base, memory_copy, window, window + size, size);
        for (const uint32_t place : {kPosition, kMatchStart, kBlockStart})
            Add32(state + place, 0 - size);
        const auto MoveTable = [&](uint32_t table, uint32_t count) {
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t place = Load16(table + i * 2);
                Store16(table + i * 2, place < size ? 0 : place - size);
            }
        };
        MoveTable(Load32(state + kHeads), Load32(state + kHeadCount));
        MoveTable(Load32(state + kPrevious), size);
    };
    // Takes the next bytes of the stream, at most `room`, and works out their check number
    const auto ReadBytes = [&](uint32_t stream, uint32_t room) {
        const uint32_t to = Load32(state + kWindow) + Load32(state + kPosition) + Load32(state + kLookahead);
        const uint32_t count = std::min(Load32(stream + kAvailable), room);
        if (count == 0)
            return count;
        Add32(stream + kAvailable, 0 - count);
        if (Load32(Load32(stream + kStreamState) + 24) == 0)
            Store32(stream + kChecksum, Call(ctx, base, data_get_adler32, Load32(stream + kChecksum), Load32(stream + kNextIn), count));
        Call(ctx, base, memory_copy, to, Load32(stream + kNextIn), count);
        Add32(stream + kNextIn, count);
        Add32(stream + kTotalIn, count);
        return count;
    };

    do
    {
        // How much room is left behind the bytes that wait to be packed? (The two odd cases are from times with 16 bits)
        const uint32_t position = Load32(state + kPosition), lookahead = Load32(state + kLookahead);
        uint32_t room = Load32(state + kRoom) - position - lookahead;
        if (room == 0 && position == 0 && lookahead == 0)
            room = size;
        else if (room == kNone)
            --room;
        else if (position >= size + (Load32(state + kSize) - kRest))
        {
            MoveWindow();
            room += size;
        }
        // Read as much as fits
        const uint32_t stream = Load32(state);
        if (Load32(stream + kAvailable) == 0)
            break;
        Add32(state + kLookahead, ReadBytes(stream, room));
        // Begin the number of the first three bytes, by which the tables are sorted
        if (Load32(state + kLookahead) >= kShortest)
        {
            const uint32_t next = Load32(state + kWindow) + Load32(state + kPosition), first = Load8(next);
            Store32(state + kHash, (ShiftLeft(first, Load32(state + kHashShift)) ^ Load8(next + 1)) & Load32(state + kHashMask));
        }
        // Go on until there is enough for a match of any length, or nothing more to read
    } while (Load32(state + kLookahead) < kRest && Load32(Load32(state) + kAvailable) != 0);
    return 0;
})

// (zlib: deflate_stored) Copies data without packing it (level 0), in blocks of at most 65,535 bytes.
//   In:  r3 state: the state of packing
//        r4 flush: how to end; 4 is the end of the data
//   Out: r3 = how far it is: 0 to 3
H3_REPLACE_INT(823984C0, deflate_stored, {
    const uint32_t state = ctx.r3.u32, flush = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The state of packing {the stream, .., +12 the room for the output, .., +36 the size of the window, .., +48 the window, .., +84 where the
    // block begins, .., +100 where it is now, .., +108 how many bytes are ahead}
    constexpr uint32_t kNoFlush = 0, kFinish = 4, kLeastAhead = 262;  // the longest repeat (258), the shortest one (3), and one more
    enum : uint32_t { kNeedsMore = 0, kBlockIsDone = 1, kFinishHasBegun = 2, kFinishIsDone = 3 };
    // Writes this many bytes from the beginning of the block on. Is there room for more afterwards?
    const auto Flush = [&](uint32_t size, uint32_t isLast)
    {
        const uint32_t begin = Load32(state + 84);
        Call(ctx, base, deflate_flush_block, state, int32_t(begin) >= 0 ? Load32(state + 48) + begin : 0, size, isLast);
        const uint32_t stream = Load32(state);
        Store32(state + 84, Load32(state + 100));
        Call(ctx, base, deflate_flush_pending, stream);
        return Load32(Load32(state) + 16) != 0;
    };
    // Each block has 5 bytes of its own, and its size is written with 16 bits. One block must fit into the room for the output
    const uint32_t mostBlock = std::min(Load32(state + 12) - 5, 0xFFFFu);
    while (true)
    {
        // Nearly nothing is ahead: read more into the window
        if (Load32(state + 108) <= 1)
        {
            Call(ctx, base, deflate_fill_window, state);
            if (Load32(state + 108) == 0)
            {
                if (flush == kNoFlush)
                    return kNeedsMore;
                break;
            }
        }
        // Take all of it, without looking for repeats
        const uint32_t ahead = Load32(state + 108), now = ahead + Load32(state + 100), mostNow = Load32(state + 84) + mostBlock;
        Store32(state + 108, 0);
        Store32(state + 100, now);
        if (now == 0 || now >= mostNow)
        {
            // The block is as large as is allowed
            Store32(state + 100, mostNow);
            Store32(state + 108, now - mostNow);
            if (!Flush(mostBlock, 0))
                return kNeedsMore;
        }
        // Write the block early enough, before the window moves
        if (const uint32_t size = Load32(state + 100) - Load32(state + 84); size >= Load32(state + 36) - kLeastAhead)
            if (!Flush(size, 0))
                return kNeedsMore;
    }
    // No more data: write the last block
    const bool hasRoom = Flush(Load32(state + 100) - Load32(state + 84), flush == kFinish ? 1 : 0);
    if (flush == kFinish)
        return hasRoom ? kFinishIsDone : kFinishHasBegun;
    return hasRoom ? kBlockIsDone : kNeedsMore;
})
