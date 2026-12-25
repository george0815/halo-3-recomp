// Animations that move an object: with some of them (a jump out of a vehicle, for example) it is the animation that says
// where the object is in each picture. These functions work out how far that is, also when several are mixed.
//
// "State" is what an object plays now: the main animation, and up to two others that are mixed in. How strongly each
// counts is its weight; 8192 is all of it.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820A0538);  // unit_state_animation_is
PPC_EXTERN_FUNC(sub_820E01E0);  // animation_frame_in_other: a frame of one animation in another's time
PPC_EXTERN_FUNC(sub_820E2080);  // animation_state_movement_open: an animation's movement data
PPC_EXTERN_FUNC(sub_820E22A8);  // keyframe_value_get: its offset and turn at a frame
PPC_EXTERN_FUNC(sub_820E2418);  // animation_blend_get_base_weight: the weight left for the base animation
PPC_EXTERN_FUNC(sub_820E6368);  // short_to_real_scaled: a 16-bit fraction as a real
PPC_EXTERN_FUNC(sub_820E66F8);  // object_rotate_nodes_between
PPC_EXTERN_FUNC(sub_820FE170);  // animation_overlay_movement_open: an overlay's movement data
PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation: an animation by its handle
PPC_EXTERN_FUNC(sub_822FCF70);  // keyframe_position_and_delta: two offsets at a frame

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kFractionReady = 0x827C88A4;  // whether that factor is worked out
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kStepUp = 0x82022838;  // 0.05
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kUp = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kWhole = 8192;  // a weight of 1.0

    // A number with a decimal point
    double At(uint32_t address) { return double(objects::LoadFloat(address)); }
    void Put(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }

    // Whether the state has an animation
    bool Playing(const StoreOverlay& memory, uint32_t state)
    {
        // From 0x8000 on it is no animation
        return memory.Load8(state + 17) != 0 && memory.Load32(state) != kNone && memory.Load16(state + 10) < 0x8000;
    }
    double Fraction(PPCContext& ctx, uint8_t* base, uint32_t address)
    {
        // Divides by 8192
        Call(ctx, base, sub_820E6368, address);
        return ctx.f1.f64;
    }
    // A movement accessor, empty.
    void ClearAccessor(uint32_t address)
    {
        // Nothing opened yet
        Put(address, 0);
        Put(address + 4, 0);
        h3::GuestRef<uint16_t>(address + 8) = 0;
    }
}

// Gives how far an object moves and turns at one picture of its animation.
//   In:  r3 state; r4 which picture; r5 where to put the movement; r6 where to put the angle
//   Out: r3 = 1, or 0 when it doesn't move it
// (name unconfirmed)
H3_REPLACE_STORES(820E1DA0, animation_state_offset_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, frameIndex = ctx.r4.u32, out = ctx.r5.u32, turnAt = ctx.r6.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    Store64(memory, sp - 120, ctx.f30.u64);
    Store64(memory, sp - 112, ctx.f31.u64);
    PushFrame(memory, ctx, 20, 272);
    uint32_t zero = memory.Load32(kRealZero);
    // Hand it out
    auto give = [&](const double (&offset)[3], double turn) {
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + i * 4, SingleBits(offset[i]));
        memory.Store32(turnAt, SingleBits(turn));
    };
    double offset[3] = {}, turn = 0.0;
    give(offset, turn);
    if (!Playing(memory, state))
        return 0;
    // This is made on the first call. Let the original function do that
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 80);
    // As the original's frame: the second offset goes where the first accessor was.
    uint32_t weightAt = buffer.Address(0), turnBuffer = buffer.Address(4), accessor = buffer.Address(32), second = buffer.Address(48);
    uint32_t offsetBuffer = buffer.Address(64);
    ClearAccessor(accessor);
    // Does the main animation have a movement?
    if ((Call(ctx, base, sub_820E2080, state, accessor) & 0xFF) == 0)
        return 0;
    for (uint32_t i = 0; i < 12; i += 4)
        Put(offsetBuffer + i, zero);
    Put(turnBuffer, zero);
    // What does it say at this picture?
    Call(ctx, base, sub_820E22A8, accessor, frameIndex, offsetBuffer, turnBuffer);
    for (uint32_t i = 0; i < 3; i++)
        offset[i] = At(offsetBuffer + i * 4);
    turn = At(turnBuffer);
    Call(ctx, base, sub_820E2418, weightAt, state);
    // Nothing is mixed in: that is all
    if (objects::Load16(weightAt) == kWhole)
    {
        give(offset, turn);
        return 1;
    }
    // Else it only counts a part
    double weight = Fraction(ctx, base, weightAt);
    for (double& value : offset)
        value = Single(value * weight);
    turn = Single(turn * weight);
    uint32_t graph = RawTagAddress(memory.Load32(state)), animation = Call(ctx, base, sub_822FC408, graph, memory.Load32(state + 8));
    for (uint32_t i = 0; i < 2; i++)
    {
        if (memory.Load16(state + 34 + i * 4) >= 0x8000 || int16_t(memory.Load16(state + 40 + i * 2)) <= 0)
            continue;
        // And the others count, too. They can be longer or shorter than the main one
        uint32_t overlay = Call(ctx, base, sub_822FC408, graph, memory.Load32(state + 32 + i * 4));
        double ratio = Single(Single(double(int16_t(memory.Load16(overlay + 16)))) / Single(double(int16_t(memory.Load16(animation + 16)))));
        double part = Fraction(ctx, base, state + 40 + i * 2);
        ctx.f1.f64 = Single(double(int32_t(frameIndex)));
        // Which of its pictures goes with this one?
        Call(ctx, base, sub_820E01E0, animation, overlay);
        uint32_t overlayFrame = uint32_t(objects::TruncateToInt32(ctx.f1.f64));
        ClearAccessor(second);
        if ((Call(ctx, base, sub_820FE170, state, i, second) & 0xFF) == 0)
            continue;
        Call(ctx, base, sub_820E22A8, second, overlayFrame, accessor, turnBuffer);
        turn = Single(Single(At(turnBuffer) * part) * ratio + turn);
        // Add its part. In a shorter animation there is more movement in each picture
        double scale = Single(part * ratio);
        for (uint32_t axis = 0; axis < 3; axis++)
        {
            double value = Single(At(accessor + axis * 4) * scale);
            Put(accessor + axis * 4, SingleBits(value));
            offset[axis] = Single(offset[axis] + value);
        }
    }
    // Not a number: let the original function handle it
    if (std::isnan(turn) || std::isnan(offset[0]) || std::isnan(offset[1]) || std::isnan(offset[2]))
        return std::nullopt;
    give(offset, turn);
    return 1;
})

// Gives where an object is and how it goes on at one picture of its animation: two vectors.
//   In:  r3 state; r5 and r6 where to put the vectors; f1 which picture
//   Out: r3 = 1, or 0 when it doesn't move it
// (name unconfirmed)
H3_REPLACE_STORES(822FAB28, animation_state_offsets_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, sp = ctx.r1.u32;
    const uint32_t outs[2] = { ctx.r5.u32, ctx.r6.u32 };
    double frameValue = ctx.f1.f64, offsets[2][3];
    // What the original function leaves on the stack
    Store64(memory, sp - 104, ctx.f30.u64);
    Store64(memory, sp - 96, ctx.f31.u64);
    PushFrame(memory, ctx, 22, 240);
    if (!Playing(memory, state))
        return 0;
    // This is made on the first call. Let the original function do that
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 96);
    uint32_t weightAt = buffer.Address(0), accessor = buffer.Address(8), first = buffer.Address(24), second = buffer.Address(40);
    const uint32_t buffers[2] = { buffer.Address(56), buffer.Address(72) };
    ClearAccessor(accessor);
    // Does the main animation have a movement of this kind?
    if ((Call(ctx, base, sub_820E2080, state, accessor) & 0xFF) == 0 || memory.Load16(objects::Load32(accessor + 4) + 4) == 0)
        return 0;
    for (uint32_t o = 0; o < 2; o++)
        for (uint32_t i = 0; i < 12; i += 4)
            Put(buffers[o] + i, memory.Load32(outs[o] + i));
    // What does it say at this picture?
    Call(ctx, base, sub_822FCF70, accessor, uint32_t(objects::TruncateToInt32(frameValue)), buffers[0], buffers[1]);
    for (uint32_t o = 0; o < 2; o++)
        for (uint32_t i = 0; i < 3; i++)
            offsets[o][i] = At(buffers[o] + i * 4);
    Call(ctx, base, sub_820E2418, weightAt, state);
    // Something is mixed in: so the main one only counts a part
    if (objects::Load16(weightAt) != kWhole)
    {
        double weight = Fraction(ctx, base, weightAt);
        for (auto& offset : offsets)
            for (double& value : offset)
                value = Single(value * weight);
        // Then add what the two mixed ones move, each by its own part
        uint32_t graph = RawTagAddress(memory.Load32(state));
        uint32_t animation = Call(ctx, base, sub_822FC408, graph, memory.Load32(state + 8));
        for (uint32_t i = 0; i < 2; i++)
        {
            // This one isn't used, or counts for nothing
            if (memory.Load16(state + 34 + i * 4) >= 0x8000 || int16_t(memory.Load16(state + 40 + i * 2)) <= 0)
                continue;
            double part = Fraction(ctx, base, state + 40 + i * 2);
            // And the others count, too
            uint32_t overlay = Call(ctx, base, sub_822FC408, graph, memory.Load32(state + 32 + i * 4));
            ctx.f1.f64 = frameValue;
            // Which of its pictures goes with this one?
            Call(ctx, base, sub_820E01E0, animation, overlay);
            uint32_t overlayFrame = uint32_t(objects::TruncateToInt32(ctx.f1.f64));
            ClearAccessor(second);
            if ((Call(ctx, base, sub_820FE170, state, i, second) & 0xFF) == 0)
                continue;
            Call(ctx, base, sub_822FCF70, second, overlayFrame, first, accessor);
            const uint32_t added[2] = { first, accessor };
            for (uint32_t o = 0; o < 2; o++)
                for (uint32_t axis = 0; axis < 3; axis++)
                {
                    // Add its part
                    double value = Single(At(added[o] + axis * 4) * part);
                    Put(added[o] + axis * 4, SingleBits(value));
                    offsets[o][axis] = Single(offsets[o][axis] + value);
                }
        }
    }
    for (uint32_t o = 0; o < 2; o++)
        for (uint32_t i = 0; i < 3; i++)
        {
            // Not a number: let the original function handle it
            if (std::isnan(offsets[o][i]))
                return std::nullopt;
            memory.Store32(outs[o] + i * 4, SingleBits(offsets[o][i]));
        }
    return 1;
})

// Turns an object, together with all its nodes (bones), so that it looks in a direction.
//   In:  r3 object {+96 forward}; r4 direction
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820E6660, object_turn_to_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, direction = ctx.r4.u32, frame = PushFrame(memory, ctx, 30, 128);
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t data = memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    // As large as the original's: the result can be an address in there
    GuestFrame buffer(ctx, base, 48);
    uint32_t vector = buffer.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        Put(vector + i, memory.Load32(direction + i));
    // Make the direction 1 long
    Call(ctx, base, sub_8209B308, vector);
    // Turn the nodes from the old direction to the new one
    uint32_t result = Call(ctx, base, sub_820E66F8, object, data + 96, vector);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        memory.Store32(frame + 80 + i, objects::Load32(vector + i));
        memory.Store32(data + 96 + i, objects::Load32(vector + i));
    }
    return result;
})

// Gives in which direction a biped pushes off or is thrown when it jumps off something or is thrown off, and from
// where.
//   In:  r3 biped; r4 its place, may be changed; r5 where to put the direction
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(823459E8, biped_launch_point_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t object = ctx.r3.u32, position = ctx.r4.u32, direction = ctx.r5.u32;
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t data = memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    PushFrame(memory, ctx, 28, 128);
    double back = real(kMinusOne), step = real(kStepUp);
    // Copies three numbers: x, y and z
    auto copy = [&](uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    };
    // The opposite direction
    auto against = [&](uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(direction + i, SingleBits(Single(real(from + i) * back)));
    };
    // A step in a direction
    auto ahead = [&](uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(position + i, SingleBits(Single(real(from + i) * step + real(position + i))));
    };
    // What does it do now?
    uint32_t state = memory.Load32(data + uint32_t(int32_t(int16_t(memory.Load16(data + 358)))));
    // 5: back from where it looks
    if (state == 5)
    {
        against(data + 96);
        return 1;
    }
    // 7: back from what is up for it
    if (state == 7)
    {
        against(data + 108);
        ahead(data + 108);
        return 1;
    }
    // It is on something, such as a vehicle
    if (memory.Load8(data + 154) == 0 && memory.Load8(data + 1218) == 4)
    {
        if ((Call(ctx, base, sub_820A0538, object, 41u) & 0xFF) != 0)
        {
            GuestFrame buffer(ctx, base, 16);
            // Take the place of the object itself
            Call(ctx, base, sub_8209A080, object, buffer.Address(0));
            for (uint32_t i = 0; i < 12; i += 4)
                memory.Store32(position + i, objects::Load32(buffer.Address(i)));
            ahead(data + 96);
        }
        else
            copy(position, data + 1224);
        copy(direction, kUp);
        return 1;
    }
    // It touches the ground or a wall: away from that
    if ((memory.Load16(data + 1096) & 8) != 0)
    {
        against(data + 1136);
        copy(position, data + 1148);
    }
    else
        copy(direction, kUp);
    memory.Store32(position, FloatRegisterBits(memory.Load32(position)));
    memory.Store32(position + 4, FloatRegisterBits(memory.Load32(position + 4)));
    // A step higher
    memory.Store32(position + 8, SingleBits(Single(real(position + 8) + step)));
    return 1;
})
