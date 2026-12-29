// Animations that move an object: with some of them (a jump out of a vehicle, for example) it is the animation that says
// where the object is in each picture. These functions work out how far that is, also when several are mixed.
//
// "State" is what an object plays now: the main animation, and up to two others that are mixed in. How strongly each
// counts is its weight; 8192 is all of it.
//
// The functions they call can only write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820E01E0, animation_frame_in_other);
H3_GAME_FUNCTION(820E2080, animation_state_movement_open);
H3_GAME_FUNCTION(820E22A8, keyframe_value_get);
H3_GAME_FUNCTION(820E2418, animation_blend_get_base_weight);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E66F8, object_rotate_nodes_between);
H3_GAME_FUNCTION(820FE170, animation_overlay_movement_open);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FCF70, keyframe_position_and_delta);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kStepUp = 0x82022838;  // 0.05
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kDown = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kWhole = 8192;  // a weight of 1.0

    // Prepares the 10 bytes that a function fills in which finds the movement of an animation: nothing is found yet
    void ClearMovement(uint32_t movement)
    {
        Store32(movement, 0);
        Store32(movement + 4, 0);
        Store16(movement + 8, 0);
    }

    // Makes three numbers (x, y and z) larger or smaller
    void Scale(uint32_t vector, double scale)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Single(Real(vector + i) * scale));
    }

    // Adds three numbers to three others
    void Add(uint32_t vector, uint32_t other)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Single(Real(vector + i) + Real(other + i)));
    }
}

// Gives how far an object moves and turns at one picture of its animation.
//   In:  r3 state; r4 which picture; r5 where to put the movement; r6 where to put the angle
//   Out: r3 = 1, or 0 when it doesn't move it
// (name unconfirmed)
H3_REPLACE_INT(820E1DA0, animation_state_offset_get, {
    const uint32_t state = ctx.r3.u32, picture = ctx.r4.u32, moveOut = ctx.r5.u32, turnOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 192);
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing, as long as nothing is found
    const double zero = Real(kZero);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(moveOut + i, zero);
    StoreFloat(turnOut, zero);
    if (!AnimationIsPlaying(state))
        return 0;
    // Does the main animation move it? What does it say at this picture?
    const uint32_t movement = frame.Address(32);
    ClearMovement(movement);
    if (!True(Call(ctx, base, animation_state_movement_open, state, movement)))
        return 0;
    Call(ctx, base, keyframe_value_get, movement, picture, moveOut, turnOut);
    // Nothing is mixed in: that is all
    const uint32_t weightAt = frame.Address(0);
    Call(ctx, base, animation_blend_get_base_weight, weightAt, state);
    if (Load16(weightAt) == kWhole)
        return 1;
    // Else it only counts a part
    Call(ctx, base, short_to_real_scaled, weightAt);
    const double weight = ctx.f1.f64;
    Scale(moveOut, weight);
    StoreFloat(turnOut, Single(Real(turnOut) * weight));
    const uint32_t main = Load16(state + 10) < 0x8000 ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8)) : 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        // This one isn't used, or counts for nothing
        const uint32_t mixed = state + 32 + i * 4, shareAt = state + 40 + i * 2;
        if (Load16(mixed + 2) >= 0x8000 || Short(shareAt) <= 0)
            continue;
        // It can be longer or shorter than the main one
        const uint32_t other = Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(mixed));
        const uint32_t mainPictures = SignedShort(main + 16), pictures = SignedShort(other + 16);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(mainPictures))));
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(pictures))));
        const double ratio = Single(ToReal(pictures) / ToReal(mainPictures));
        Call(ctx, base, short_to_real_scaled, shareAt);
        const double share = ctx.f1.f64;
        // Which of its pictures goes with this one?
        Store64(frame.Address(24), uint64_t(int64_t(int32_t(picture))));
        ctx.f1.f64 = ToReal(picture);
        Call(ctx, base, animation_frame_in_other, main, other);
        const uint32_t otherMovement = frame.Address(48), otherPicture = frame.Address(0), otherTurn = frame.Address(4),
                       otherMove = frame.Address(32);
        ClearMovement(otherMovement);
        Store32(otherPicture, ToWhole(ctx.f1.f64));
        if (!True(Call(ctx, base, animation_overlay_movement_open, state, i, otherMovement)))
            continue;
        // Add its part. In a shorter animation there is more movement in each picture
        Call(ctx, base, keyframe_value_get, otherMovement, Load32(otherPicture), otherMove, otherTurn);
        StoreFloat(turnOut, Single(Single(Real(otherTurn) * share) * ratio + Real(turnOut)));
        Scale(otherMove, Single(share * ratio));
        Add(moveOut, otherMove);
    }
    return 1;
})

// Gives where an object is and how it goes on at one picture of its animation: two vectors.
//   In:  r3 state; r5 and r6 where to put the vectors; f1 which picture
//   Out: r3 = 1, or 0 when it doesn't move it
// (name unconfirmed)
H3_REPLACE_INT(822FAB28, animation_state_offsets_get, {
    const uint32_t state = ctx.r3.u32, firstOut = ctx.r5.u32, secondOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 160);
    ppc::FlushModeOff flushModeOff(ctx);
    const double picture = ctx.f1.f64;
    if (!AnimationIsPlaying(state))
        return 0;
    // Does the main animation have a movement of this kind? What does it say at this picture?
    const uint32_t movement = frame.Address(8), pictureAt = frame.Address(0), weightAt = frame.Address(0);
    ClearMovement(movement);
    if (!True(Call(ctx, base, animation_state_movement_open, state, movement)) || Load16(Load32(movement + 4) + 4) == 0)
        return 0;
    Store32(pictureAt, ToWhole(picture));
    Call(ctx, base, keyframe_position_and_delta, movement, Load32(pictureAt), firstOut, secondOut);
    // Nothing is mixed in: that is all
    Call(ctx, base, animation_blend_get_base_weight, weightAt, state);
    if (Load16(weightAt) == kWhole)
        return 1;
    // Else it only counts a part
    Call(ctx, base, short_to_real_scaled, weightAt);
    const double weight = ctx.f1.f64;
    Scale(secondOut, weight);
    Scale(firstOut, weight);
    const uint32_t main = Load16(state + 10) < 0x8000 ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8)) : 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        // This one isn't used, or counts for nothing
        const uint32_t mixed = state + 32 + i * 4, shareAt = state + 40 + i * 2;
        if (Load16(mixed + 2) >= 0x8000 || Short(shareAt) <= 0)
            continue;
        Call(ctx, base, short_to_real_scaled, shareAt);
        const double share = ctx.f1.f64;
        // Which of its pictures goes with this one?
        const uint32_t other = Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(mixed));
        ctx.f1.f64 = picture;
        Call(ctx, base, animation_frame_in_other, main, other);
        const uint32_t otherMovement = frame.Address(40), first = frame.Address(24), second = frame.Address(8);
        ClearMovement(otherMovement);
        Store32(pictureAt, ToWhole(ctx.f1.f64));
        if (!True(Call(ctx, base, animation_overlay_movement_open, state, i, otherMovement)))
            continue;
        // Add its part
        Call(ctx, base, keyframe_position_and_delta, otherMovement, Load32(pictureAt), first, second);
        Scale(second, share);
        Add(secondOut, second);
        Scale(first, share);
        Add(firstOut, first);
    }
    return 1;
})

// Turns an object, together with all its nodes (bones), so that it looks in a direction.
//   In:  r3 object {+96 forward}; r4 direction
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(820E6660, object_turn_to_direction, {
    const uint32_t object = ctx.r3.u32, direction = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Make the direction 1 long
    const uint32_t data = Data(ctx, object), wanted = frame.Address(0);
    Copy(wanted, direction, 12);
    Call(ctx, base, vector3d_normalize, wanted);
    // Turn the nodes from the old direction to the new one
    const uint32_t left = Call(ctx, base, object_rotate_nodes_between, object, data + 96, wanted);
    Copy(data + 96, wanted, 12);
    return left;
})

// Gives in which direction a biped pushes off or is thrown when it jumps off something or is thrown off, and from
// where.
//   In:  r3 biped; r4 its place, may be changed; r5 where to put the direction
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(823459E8, biped_launch_point_get, {
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, directionOut = ctx.r5.u32;
    constexpr uint32_t kGoesBack = 5, kGoesOff = 7, kOnSomething = 4, kAction = 41, kTouches = 8;  // (what the first two are isn't known)
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, object), movement = Load32(data + SignedShort(data + 358)),
                   posture = Load8(data + 154) == 0 ? Load8(data + 1218) : 0;
    const double back = Real(kMinusOne), step = Real(kStepUp);
    // The opposite of a direction
    const auto Against = [&](uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(directionOut + i, Single(Real(from + i) * back));
    };
    // A small step in a direction
    const auto GoAhead = [&](uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(from + i) * step + Real(place + i)));
    };
    // Back from where it looks
    if (movement == kGoesBack)
    {
        Against(data + 96);
        return 1;
    }
    // Back from what is up for it
    if (movement == kGoesOff)
    {
        Against(data + 108);
        GoAhead(data + 108);
        return 1;
    }
    // It is on something, such as a vehicle: down, from a bit in front of itself or from a place that it has noted
    if (posture == kOnSomething)
    {
        if (True(Call(ctx, base, unit_does_action, object, kAction)))
        {
            Call(ctx, base, object_get_origin, object, place);
            GoAhead(data + 96);
        }
        else
            Copy(place, data + 1224, 12);
        Copy(directionOut, kDown, 12);
        return 1;
    }
    // It touches the ground or a wall: away from that. Else down
    if ((Load16(data + 1096) & kTouches) != 0)
    {
        Against(data + 1136);
        Copy(place, data + 1148, 12);
    }
    else
        Copy(directionOut, kDown, 12);
    // A step higher
    StoreFloat(place + 8, Single(Real(place + 8) + step));
    return 1;
})
