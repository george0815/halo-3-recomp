// How characters move their bodies: animations that belong to weapons and hands, feet that are put on the ground, and the places in
// vehicles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210B0B8, matrix4x3_from_forward_up);
H3_GAME_FUNCTION(8210B140, model_nodes_transform_below);
H3_GAME_FUNCTION(8219E430, limb_reach);
H3_GAME_FUNCTION(8228E4C8, animation_play_mixed);
H3_GAME_FUNCTION(82353E50, vehicle_move_bones);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235EC08, unit_find_floor);
H3_GAME_FUNCTION(824739B8, first_person_start_movement);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kUnits = 0x1003;            // the types of objects that are characters, vehicles or giants: one bit each

    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }

    // Calls a function of the motor state that a character is in, if the state has it. All arguments go on as they came
    //   at: where the function's address is in the state
    uint32_t AskMotorState(PPCContext& ctx, uint8_t* base, uint32_t at)
    {
        const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = Load32(data + uint32_t(Short(data + 358)));
        const uint32_t description = state == kNone ? 0 : Load32(kMotorStates + state * 4);
        const uint32_t function = description == 0 ? 0 : Load32(description + at);
        return function == 0 ? unit : CallIndirect(ctx, base, function, unit);
    }

    // A slot for a small task of the motor system: {task, .., +8 state, .., +26 is it valid}
    bool SlotIsUsed(uint32_t slot) { return Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0; }

    // vector = a - b, made one long
    void Direction(PPCContext& ctx, uint8_t* base, uint32_t vector, uint32_t a, uint32_t b)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Real(a + i) - Real(b + i));
        Call(ctx, base, vector3d_normalize, vector);
    }
}

// Asks the motor state of a character something: the function at +40 of the state's description.
//   In:  r3 character; the others go on to that function
//   Out: r3 the answer, or the character if the state has no such function
// (name unconfirmed)
H3_REPLACE_INT(823534F8, unit_motor_state_ask_at_40, { return AskMotorState(ctx, base, 40); })

// Asks the motor state of a character something: the function at +48 of the state's description.
//   In:  r3 character; the others go on to that function
//   Out: r3 the answer, or the character if the state has no such function
// (name unconfirmed)
H3_REPLACE_INT(82353558, unit_motor_state_ask_at_48, { return AskMotorState(ctx, base, 48); })

// Moves a vehicle's own bones (wheels, steering wheel, turrets ..), with the usual way of adding an animation to a pose.
//   In:  r3 vehicle, r4, r5, r6 what the function that adds an animation needs: notes and the pose
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82354260, vehicle_move_bones_of_pose, {
    constexpr uint32_t kAddAnimation = 0x82353DB8;  // the function that adds one animation
    const uint32_t vehicle = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t pose = frame.Address(0);
    Store32(pose, second);
    Store32(pose + 4, third);
    Store32(pose + 8, first);
    return Call(ctx, base, vehicle_move_bones, vehicle, kAddAnimation, pose);
})

// Tells a character that something happens with the weapon in one of its hands. The body plays the fitting animation, and the hands on the
// screen of its player are told too.
//   In:  r3 character, r4 the weapon, r5 what happens (1 to 15), r6 which hand (0 right, 1 left)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82354BE0, unit_weapon_event, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLastShot = 4, kFourteenth = 14, kFifteenth = 15;  // 1 to 4 are ways to fire
    constexpr uint32_t kSeconds = 0x82022518;                             // 0.3
    const uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32, what = ctx.r5.u32, hand = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    if (what >= 1 && what <= kLastShot)
    {
        // For a short while the arm is held as if it fires
        const double ticks = double(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4)) * Real(kSeconds) + 0.5;
        Store8(Data(ctx, unit) + (hand == 0 ? 580 : 581), ToWhole(Single(ticks)));
    }
    else if (what == kFourteenth)
        Call(ctx, base, unit_begin_plain_task, unit, hand == 0 ? 78u : 81u);
    else if (what == kFifteenth)
        Call(ctx, base, unit_begin_plain_task, unit, hand == 0 ? 80u : 83u);
    return Call(ctx, base, first_person_start_movement, unit, weapon, what, hand);
})

// Lets the upper body of a character go back to its usual animations after its set of animations has changed: the ones of both arms, and
// the ones for a weapon in each hand. If a usual one can't be found, the small task that uses this part of the body is stopped.
//   In:  r3 character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82355B38, unit_restart_upper_animations, {
    // The types of objects {.., +20 which kind of animations}, and these kinds: 300 bytes each {.., +28 where the channels begin, +32 how
    // many there are}
    constexpr uint32_t kKindSize = 300, kChannelSize = 0x8273DDF8;
    constexpr uint32_t kSlotSize = 28;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));
    GuestFrame frame(ctx, base, 80);
    const uint32_t left = Call(ctx, base, object_get_animation_channel, unit, 2u);

    // The channel for weapons in both hands: only if this type of object has more than one
    uint32_t both = 0;
    const uint32_t kind = Load32(Load32(kObjectTypes + uint32_t(Load8(ObjectEntry(ctx, unit) + 3)) * 4) + 20);
    if (kind != kNone && int16_t(Load32(kMixingBoards + 32 + kind * kKindSize)) > 1)
    {
        const uint32_t stateNow = data + uint32_t(Short(data + 336)), kindNow = Load32(stateNow + 116);
        const uint32_t channels = Load32((kindNow <= 2 ? kMixingBoards + kindNow * kKindSize : 0) + 28);
        both = channels + Load32(kChannelSize) + stateNow + 176;
    }
    uint32_t result = Call(ctx, base, object_get_animation_channel, unit, 1u);
    const uint32_t right = result;

    const auto Restart = [&](uint32_t channel, uint32_t firstName, uint32_t secondName, uint32_t slotNumber) {
        result = Call(ctx, base, animation_play_mixed, state, channel, firstName, secondName);
        if (True(result))
            return;
        const uint32_t now = Data(ctx, unit), slot = now + uint32_t(Short(now + 354)) + slotNumber * kSlotSize;
        if (slot != 0 && SlotIsUsed(slot))
            result = Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    };
    if (left != 0)
        Restart(left, names::kCurrent, names::kCurrent, 2);
    if (right != 0)
        Restart(right, names::kCurrent, names::kCurrent, 1);
    if (both != 0)
    {
        const bool isUnit = (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kUnits) != 0;
        const uint32_t weapon = isUnit ? Load32(data + uint32_t(Short(data + 1018)) + 60) : kNone;
        Restart(both, names::kDual, weapon, 3);
    }
    return result;
})

// Finds one of the flying vehicles that hang on an object (a big ship can carry several).
//   In:  r3 object or -1, r4 which of them (0 for the first)
//   Out: r3 the vehicle or -1
// (name unconfirmed)
H3_REPLACE_INT(8235B778, object_get_carried_vehicle, {
    constexpr uint32_t kVehicle = 2, kWaysToMove = 10;
    constexpr uint32_t kFlies = 5;  // the way of moving: 0 on tracks, 1 on wheels .., 5 as the alien fighters do
    const int32_t wanted = int16_t(ctx.r4.u32);
    if (ctx.r3.u32 == kNone)
        return kNone;
    int32_t found = 0;
    for (uint32_t child = Load32(Data(ctx, ctx.r3.u32) + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
    {
        const uint32_t data = Data(ctx, child);
        if ((ShiftBit(uint32_t(Byte(data + 154))) & kVehicle) == 0)
            continue;
        // The description has a list for each way of moving. Only one of them has anything in it
        const uint32_t definition = Definition(data);
        uint32_t way = 0;
        while (way < kWaysToMove && Load32(definition + 784 + way * 12) == 0)
            ++way;
        if (way != kFlies)
            continue;
        if (wanted == int16_t(found))
            return child;
        ++found;
    }
    return kNone;
})

// Bends an arm or a leg so that a marker on it (a hand or a foot) comes to a place, such as the ground or a steering wheel.
//   In:  r3 object, r4 the place (vector), r6 the marker's name, r9 which of the bones to move along (a bit for each), r10 the bones'
//        matrices, f1 how far it goes (0 not at all, 1 all the way)
//   Out: r3 = 1 if the marker is there
// (name unconfirmed)
H3_REPLACE_INT(8235F1C0, object_bend_limb_to_place, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMost = 0x82022BA4, kLeast = 0x82058940;  // +-100: further up or down the place isn't looked for
    constexpr uint32_t kNear = 0x820334A8;                       // 0.01, the square of the distance
    constexpr uint32_t kMatrixSize = 52, kNodeSize = 32;
    const uint32_t object = ctx.r3.u32, target = ctx.r4.u32, name = ctx.r6.u32, matrices = ctx.r10.u32;
    const double share = ctx.f1.f64;
    const uint32_t data = Data(ctx, object);
    const uint32_t graph = TagData(Load32(data + uint32_t(Short(data + 336)) + 124)), model = TagData(Load32(Definition(data) + 64));
    GuestFrame frame(ctx, base, 864);

    // The marker {which bone, .., +56 its matrix {size, +4 forward, +16 left, +28 up, +40 place}}
    const uint32_t marker = frame.Address(208), markerPlace = marker + 96;
    if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) == 0)
        return 0;
    const int32_t node = Short(marker), parentNode = Short(Load32(graph + 24) + uint32_t(node) * kNodeSize + 8);
    if (parentNode == -1)
        return 0;
    // The lower part of the limb (its bone has the marker) and the upper part (the bone before it)
    const uint32_t lower = matrices + uint32_t(node) * kMatrixSize, upper = matrices + uint32_t(parentNode) * kMatrixSize;
    const uint32_t lowerPlace = lower + 40, upperPlace = upper + 40;
    const uint32_t oldLowerBack = frame.Address(512);
    Call(ctx, base, matrix4x3_inverse, lower, oldLowerBack);
    const float markerX = LoadFloat(markerPlace), markerY = LoadFloat(markerPlace + 4), markerZ = LoadFloat(markerPlace + 8);

    // Directions: from the shoulder to the hand, from the elbow to the hand, from the shoulder to the elbow
    const uint32_t side = frame.Address(0), lowerWay = frame.Address(32), upperWay = frame.Address(16);
    Direction(ctx, base, side, markerPlace, upperPlace);
    Direction(ctx, base, lowerWay, markerPlace, lowerPlace);
    Direction(ctx, base, upperWay, lowerPlace, upperPlace);
    // The limb bends around this direction: at right angles to two of these
    const double x = Real(side), y = Real(side + 4), z = Real(side + 8);
    const double upperX = Real(upperWay), upperY = Real(upperWay + 4), upperZ = Real(upperWay + 8);
    StoreFloat(side, Single(upperZ * y - Single(upperY * z)));
    StoreFloat(side + 4, Single(z * upperX - Single(upperZ * x)));
    StoreFloat(side + 8, Single(upperY * x - Single(y * upperX)));
    Call(ctx, base, vector3d_normalize, side);

    const uint32_t markerNow = frame.Address(384);
    Call(ctx, base, matrix4x3_from_forward_up, markerNow, markerPlace, lowerWay, side);

    // Where the marker shall go: a part of the way to the place, but not into the ground
    double up = Single(Real(target + 8) - markerZ);
    if (!(up > Real(kLeast)))
        up = Real(kLeast);
    else if (!(up < Real(kMost)))
        up = Real(kMost);
    const double goalX = Single(Single(Real(target) - markerX) * share + markerX);
    const double goalY = Single(Single(Real(target + 4) - markerY) * share + markerY);
    double goalZ = Single(up * share + markerZ);
    const uint32_t goal = frame.Address(48), floor = frame.Address(64);
    StoreFloat(goal, goalX);
    StoreFloat(goal + 4, goalY);
    StoreFloat(goal + 8, goalZ);
    if (share < 1.0 && True(Call(ctx, base, unit_find_floor, object, goal, 0u, 0u, floor)) && goalZ < Real(floor + 8))
    {
        goalZ = Real(floor + 8);
        StoreFloat(goal + 8, goalZ);
    }

    // Three simple matrices: the marker at its goal, the upper and the lower bone. They are bent together
    const uint32_t markerGoal = frame.Address(576), upperNow = frame.Address(144), lowerNow = frame.Address(80);
    Call(ctx, base, matrix4x3_from_forward_up, markerGoal, goal, lowerWay, side);
    Call(ctx, base, matrix4x3_from_forward_up, upperNow, upperPlace, upperWay, side);
    Call(ctx, base, matrix4x3_from_forward_up, lowerNow, lowerPlace, lowerWay, side);
    // How the real bones lie in these simple matrices
    const uint32_t back = frame.Address(320), lowerBack = frame.Address(640), upperInside = frame.Address(448), lowerInside = back;
    Call(ctx, base, matrix4x3_inverse, upperNow, back);
    Call(ctx, base, matrix4x3_inverse, lowerNow, lowerBack);
    Call(ctx, base, matrix4x3_multiply, back, upper, upperInside);
    Call(ctx, base, matrix4x3_multiply, lowerBack, lower, lowerInside);
    Call(ctx, base, limb_reach, markerGoal, upperNow, lowerNow, markerNow);
    Call(ctx, base, matrix4x3_multiply, upperNow, upperInside, upper);
    Call(ctx, base, matrix4x3_multiply, lowerNow, lowerInside, lower);

    // How the lower bone has moved. Everything that hangs on it (fingers or toes) moves the same way
    const uint32_t change = upperNow, changeCopy = lowerNow;
    Call(ctx, base, matrix4x3_multiply, lower, oldLowerBack, change);
    Copy(changeCopy, change, kMatrixSize);
    Call(ctx, base, matrix4x3_from_forward_up, change, changeCopy + 40, changeCopy + 4, changeCopy + 28);

    // Is the marker there now?
    bool reached = false;
    if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) != 0)
    {
        const double awayY = Single(Real(markerPlace + 4) - goalY), awayZ = Single(Real(markerPlace + 8) - goalZ);
        const double awayX = Single(Real(markerPlace) - goalX);
        reached = Single(awayX * awayX + Single(awayZ * awayZ + Single(awayY * awayY))) < Real(kNear);
    }
    Call(ctx, base, model_nodes_transform_below, TagData(Load32(model + 12)), change, uint32_t(node), 0u, matrices);
    return reached ? 1u : 0u;
})

// Has an object an animation for this? If not, the one for fighting may be used in its place.
//   In:  r3 object, r4 how it stands or what it is doing (name), r5 with which weapon (name), r6 which animation (name), r7 fightingToo: the one for
//        fighting will do too
//   Out: r3 = 1 if it has
// (name unconfirmed)
H3_REPLACE_INT(82361E60, object_has_animation_or_for_fighting, {
    const uint32_t object = ctx.r3.u32, stance = ctx.r4.u32, weapon = ctx.r5.u32, action = ctx.r6.u32, fightingToo = ctx.r7.u32;
    const uint32_t data = Data(ctx, object), state = data + uint32_t(Short(data + 336));
    GuestFrame frame(ctx, base, 128);
    const uint32_t found = frame.Address(16);  // {which set of animations, +2 which animation}
    const auto Has = [&](uint32_t how) {
        Store16(found, 0xFFFF);
        Store16(found + 2, 0xFFFF);
        Store32(frame.Address(4), found);
        Call(ctx, base, object_animation_find, state, how, weapon, action, 12u, 2u, frame.Address(48), frame.Address(32));
        return Short(found + 2) >= 0;
    };
    // With its own way of standing, or with the one for fighting
    return Has(stance) || (True(fightingToo) && stance != names::kCombat && Has(names::kCombat)) ? 1u : 0u;
})
