// Playing animations: starting anew, going to a certain picture, how fast one moves a character, and turning the upper body
// to where the unit aims.
//
// An animation has 30 pictures a second. While one plays, its state (52 bytes) says which animation it is, how fast it goes
// (+20), at which picture it is (+24), and what part of it is over (+28). "Overlays" are animations that are added on top.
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

PPC_EXTERN_FUNC(sub_820E1DA0);  // animation_state_offset_get
PPC_EXTERN_FUNC(sub_820E0028);  // animation_graph_find_animation: an animation's resource and entry
PPC_EXTERN_FUNC(sub_820E20F8);  // animation_movement_open
PPC_EXTERN_FUNC(sub_820E2180);  // animation_channel_frame_cursor_new: an accessor of its movement data
PPC_EXTERN_FUNC(sub_820E97A8);  // animation_overlay_get
PPC_EXTERN_FUNC(sub_821022B8);  // animation_get_dominant_animation: the animation that counts for events
PPC_EXTERN_FUNC(sub_820E6368);  // short_to_real_scaled: a 16-bit fraction as a real
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_822FAB28);  // animation_state_offsets_get
PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation: an animation by its handle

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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kLeastAngle = 0x8202490C;  // 0.0001
    constexpr uint32_t kTurn = 0x820249C8;  // 2 pi, a full turn
    constexpr uint32_t kFrameRate = 0x8202AF7C;  // 30.0
    constexpr uint32_t kNearMoving = 0x8279D44C;  // how near is "there", while it moves
    constexpr uint32_t kNearResting = 0x8279D450;  // how near is "there", at rest
    constexpr uint32_t kKindNames = 0x82744620;  // names of the kinds, 8 bytes for each
    constexpr uint32_t kFractionReady = 0x827C88A4;  // whether that factor is worked out

    bool Playing(const StoreOverlay& memory, uint32_t state)
    {
        // Turned on, with a graph and an animation
        return memory.Load8(state + 17) != 0 && memory.Load32(state) != kNone && memory.Load16(state + 10) < 0x8000;
    }

    // How far a frame is in an animation, 0 to 1
    double FramePart(const StoreOverlay& memory, uint32_t animation, double frame)
    {
        double zero = double(memory.LoadFloat(kRealZero)), one = double(memory.LoadFloat(kRealOne));
        // The pictures count from 0, so the last is one less than how many there are
        double last = Single(double(int32_t(int16_t(memory.Load16(animation + 16))) - 1));
        // Only one picture: it is over already
        if (!(last > zero))
            return one;
        double part = Single(frame / last);
        return !(part > zero) ? zero : part < one ? part : one;
    }

    // Notes which events of an animation are still to come (which = 1) or are over (which = 0), a bit for each
    uint32_t EventsMark(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t which)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        memory.Store16(state + 46, 0);
        if (!Playing(memory, state) || (memory.Load16(state + 12) & 0x80) != 0)
            return state;
        // When several are mixed, the one that weighs the most counts
        uint32_t animation = Call(ctx, base, sub_821022B8, state);
        if (which > 1)
            return animation;
        double frame = real(state + 24);
        // Backwards? Then it is the other way round
        bool later = (real(state + 20) < double(memory.LoadFloat(kRealZero))) != (which == 1);
        uint32_t bits = state + (which == 1 ? 46 : 48), events = memory.Load32(animation + 48);
        int32_t count = events != 0 ? int32_t(memory.Load32(animation + 44)) : 0;
        for (int32_t i = 0; i < count; i++)
        {
            // 4 bytes each: kind, and at which picture
            uint32_t event = events + uint32_t(i) * 4;
            double at = Single(double(int16_t(memory.Load16(event + 2))));
            if (later ? at > frame : at < frame)
                memory.Store16(bits,
                    uint16_t(memory.Load16(bits) | objects::ShiftBit(uint32_t(int32_t(int16_t(memory.Load16(event)))))));
        }
        return animation;
    }

    // An aim angle's target and value (at +target and +value) for a wanted one, between its limits (+least, + 4 the
    // most). When it can't turn all the way round, one turn less or more is tried too, if that is nearer.
    void AimAngleSet(StoreOverlay& memory, uint32_t state, double wanted, uint32_t least, uint32_t target, uint32_t value)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        double low = real(state + least), high = real(state + least + 4), turn = real(kTurn), small = real(kLeastAngle);
        // Keep it between the limits
        double angle = wanted > low ? wanted : low;
        if (!(angle < high))
            angle = high;
        // It can turn all the way round: then the angle is simply taken, for the target and for the present value
        if (ppc::Abs(Single(Single(high - low) - turn)) < small)
        {
            memory.Store32(state + target, SingleBits(angle));
            memory.Store32(state + value, SingleBits(angle));
            return;
        }
        // Else: is it a shorter way to the same angle, one turn less or more?
        double current = real(state + value), apart = ppc::Abs(Single(current - angle));
        for (double other : { Single(wanted - turn), Single(wanted + turn) })
        {
            // It can't turn that far
            if (other < low || other > high)
                continue;
            // (The original compares the square of this distance with the plain distance above)
            double away = Single(current - other);
            away = Single(away * away);
            if (!(away < apart))
                continue;
            angle = other;
            apart = away;
        }
        // Near enough? Then it is there. While it turns, "near" is another distance than at rest
        bool moving = !(ppc::Abs(Single(real(state + target) - current)) < small);
        memory.Store32(state + target, SingleBits(angle));
        if (apart < real(moving ? kNearMoving : kNearResting))
            memory.Store32(state + value, SingleBits(angle));
    }
}

// Resets an animation's state: nothing plays.
//   In:  r3 state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DB528, animation_state_initialize, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32;
    // No animation, normal speed, at the beginning
    memory.Store32(state, kNone);
    memory.Store32(state + 4, kNone);
    memory.Store16(state + 8, 0xFFFF);
    memory.Store16(state + 10, 0xFFFF);
    memory.Store16(state + 12, 0);
    memory.Store8(state + 14, 0);
    memory.Store32(state + 20, memory.Load32(kRealOne));
    memory.Store32(state + 24, memory.Load32(kRealZero));
    memory.Store32(state + 28, memory.Load32(kRealZero));
    // No animations on top of others
    memory.Store32(state + 32, kNone);
    memory.Store32(state + 36, kNone);
    for (uint32_t offset = 40; offset < 50; offset += 2)
        memory.Store16(state + offset, 0);
    memory.Store8(state + 50, 0);
    return state;
})

// Sets to which side the upper body should turn.
//   In:  r3 aim; f1 angle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DBB78, aim_yaw_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    AimAngleSet(memory, ctx.r3.u32, ctx.f1.f64, 36, 28, 20);
    return ctx.r3.u32;
})

// Sets how far up or down the upper body should turn.
//   In:  r3 aim; f1 angle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DBCA0, aim_pitch_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    AimAngleSet(memory, ctx.r3.u32, ctx.f1.f64, 44, 32, 24);
    return ctx.r3.u32;
})

// Gives which animation an animation on top is, and how much it weighs.
//   In:  r3 where to put the animation; r4 state; r5 which animation on top; r6 where to put the weight, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820E97A8, animation_overlay_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, index = ctx.r5.u32, weight = ctx.r6.u32, overlay = state + 32 + index * 4;
    // What the original leaves on its stack
    PushFrame(memory, ctx, 28, 128);
    // The weight is kept as a whole number of 16 bits. Below 0 means that it doesn't count: then it is 0
    if (weight != 0)
    {
        uint32_t bits = memory.Load32(kRealZero);
        if (memory.Load16(overlay + 2) < 0x8000)
        {
            // This is made on the first call. Let the original function do that
            if ((memory.Load32(kFractionReady) & 1) == 0)
                return std::nullopt;
            Call(ctx, base, sub_820E6368, state + (index + 20) * 2);
            bits = SingleBits(ctx.f1.f64);
        }
        memory.Store32(weight, bits);
    }
    // The animation itself: two halves of 16 bits
    memory.Store16(out, memory.Load16(overlay));
    memory.Store16(out + 2, memory.Load16(overlay + 2));
    return out;
})

// Goes to a certain picture of an animation.
//   In:  r3 state; f1 picture
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822FCDC0, animation_state_set_frame, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, sp = ctx.r1.u32;
    double wanted = ctx.f1.f64, zero = double(memory.LoadFloat(kRealZero));
    uint32_t frame = PushFrame(memory, ctx, 31, 112);
    memory.Store32(sp + 28, SingleBits(wanted));
    if (memory.Load16(state + 10) >= 0x8000)
        return std::nullopt;  // the original reads through null
    uint32_t animation = Call(ctx, base, sub_822FC408, RawTagAddress(memory.Load32(state)), memory.Load32(state + 8));
    int32_t last = int32_t(int16_t(memory.Load16(animation + 16))) - 1;
    // Not before the first and not after the last one
    double most = Single(double(last)), value = wanted > zero ? Single(wanted) : zero;
    // The original leaves its numbers on the stack; so do we
    memory.Store32(frame + 80, SingleBits(zero));
    memory.Store32(frame + 88, SingleBits(most));
    memory.Store32(frame + 92, uint32_t(last));
    memory.Store32(state + 20, SingleBits(value < most ? value : most));
    return animation;
})

// Gives how fast an animation moves a character just now: ahead, to the side, up, and how fast it turns.
//   In:  r3 state; r4 where to put the speed; r5 where to put the turning
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822FAF30, animation_state_velocity_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, turn = ctx.r5.u32;
    Store64(memory, ctx.r1.u32 - 32, ctx.f31.u64);
    PushFrame(memory, ctx, 30, 144);
    // Nothing plays: it stands
    if (!Playing(memory, state))
    {
        memory.Store32(turn, memory.Load32(kRealZero));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, 0);
        return state;
    }
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    // From "in one picture" to "in one second": 30 pictures, and as fast as it plays
    double rate = Single(real(state + 20) * real(kFrameRate));
    GuestFrame buffer(ctx, base, 64);
    uint32_t result = Call(ctx, base, sub_820E1DA0, state, uint32_t(objects::TruncateToInt32(real(state + 24))), buffer.Address(8),
        buffer.Address(0));
    auto scaled = [&](uint32_t offset) { return SingleBits(Single(double(objects::LoadFloat(buffer.Address(offset))) * rate)); };
    for (uint32_t i = 0; i < 12; i += 4)
        // Where it moves to, and how fast it turns
        memory.Store32(out + i, scaled(8 + i));
    memory.Store32(turn, scaled(0));
    return result;
})

// Gives around which point an animation turns a character, and how fast that point moves.
//   In:  r3 state; r4 where to put the point; r5 where to put the speed
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(822FAA68, animation_state_pivot_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, offset = ctx.r4.u32, velocity = ctx.r5.u32;
    PushFrame(memory, ctx, 30, 128);
    // Without an animation there is no such point
    if (!Playing(memory, state))
        return 0;
    // The original makes a number the first time; until then let it do that
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 48);
    uint32_t second = buffer.Address(0), first = buffer.Address(16);
    // The function that is called reads and writes the place in a buffer of our own
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(first + i) = memory.Load32(offset + i);
    ctx.f1.f64 = real(state + 24);
    if ((Call(ctx, base, sub_822FAB28, state, offset, first, second) & 0xFF) == 0)
        return 0;
    // From "in one picture" to "in one second"
    double rate = real(kFrameRate);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        memory.Store32(offset + i, objects::Load32(first + i));
        memory.Store32(velocity + i, SingleBits(Single(double(objects::LoadFloat(second + i)) * rate)));
    }
    return 1;
})

// Finds an object's animation by its name, for how it stands or sits now.
//   In:  r3 where to put it; r4 object's animations {+132 how it stands or sits}; r5 weapon's class; r6 weapon; r7
//        name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821215C8, object_animation_find_current, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    // The weapon's class, the weapon, and what the object does
    const uint32_t wanted[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    // Room for the answer, and for the words for which it is found (nobody needs those here)
    PushFrame(memory, ctx, 30, 176);
    GuestFrame buffer(ctx, base, 96);
    uint32_t handle = buffer.Address(16);
    // The function has more arguments than registers; the rest go over the stack
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;
    h3::GuestRef<uint32_t>(handle) = kNone;
    // Look it up in the animations of the object's model
    bool found = (Call(ctx, base, sub_820E84A8, object, memory.Load32(object + 132), wanted[0], wanted[1], wanted[2], 0u,
                      buffer.Address(48), buffer.Address(32)) & 0xFF) != 0;
    // Not found: both halves are -1
    uint32_t value = found ? objects::Load32(handle) : kNone;
    memory.Store16(out, uint16_t(value >> 16));
    memory.Store16(out + 2, uint16_t(value));
    return out;
})

// Finds an object's animation for one of four kinds of thing it can do.
//   In:  r3 where to put it; r4 object's animations; r5 to r7 how it stands or sits, weapon's class, weapon; r8 kind;
//        r9 where to put the animation's name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821205D0, object_animation_find_kind, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, kind = ctx.r8.u32, nameAt = ctx.r9.u32, name = kNone, value = kNone;
    const uint32_t modes[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    PushFrame(memory, ctx, 28, 176);
    for (uint32_t i = 0; i < 4; i++)
        // What is it called?
        if (memory.Load32(kKindNames + i * 8) == kind)
        {
            name = memory.Load32(kKindNames + i * 8 + 4);
            break;
        }
    if (name != kNone)
    {
        GuestFrame buffer(ctx, base, 96);
        uint32_t handle = buffer.Address(64);
        // The function has more arguments than registers; the rest go over the stack
        h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;
        h3::GuestRef<uint32_t>(handle) = kNone;
        // Look for it. When there is none, the name is forgotten, too
        if ((Call(ctx, base, sub_820E84A8, object, modes[0], modes[1], modes[2], name, 0u, buffer.Address(32), buffer.Address(16))
                & 0xFF) != 0)
            value = objects::Load32(handle);
        else
            name = kNone;
    }
    memory.Store32(nameAt, name);
    // (The handle is written as two halves, as in the original)
    memory.Store16(out, uint16_t(value >> 16));
    memory.Store16(out + 2, uint16_t(value));
    return out;
})

// Adds 256 samples of sound to a channel: that is how sounds are mixed.
//   In:  r3 mixer; r4 channel; r5 samples
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822F8AE8, sample_block_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t mixer = ctx.r3.u32, channel = ctx.r4.u32, samples = ctx.r5.u32, blocks = memory.Load32(mixer + 28);
    // The original leaves its registers on the stack; so do we
    Store64(memory, ctx.r1.u32 + 32, ctx.r5.u64);
    if (blocks == 0 || channel >= memory.Load32(blocks))
        return mixer;
    uint32_t block = memory.Load32(blocks + 4) + (channel << 10);
    for (uint32_t i = 0; i < 256; i++)
    {
        double sample = double(objects::LoadFloat(samples + i * 4)), sum = double(objects::LoadFloat(block + i * 4));
        // When two numbers aren't numbers (NaN), it depends on the order which one comes out. So keep the
        // original's order
        memory.Store32(block + i * 4, SingleBits(Single((i & 7) == 3 ? sum + sample : sample + sum)));
    }
    return mixer;
})

// Brings some inputs of an effect up to date (see effects/effect_state_writers.cpp for how that works).
//   In:  r3 inputs {+0 and +8 the sources, +60 which are up to date, +64 which are needed}; r4 which ones, one bit
//        each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82300598, script_values_refresh, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t values = ctx.r3.u32, done = memory.Load32(values + 60), groups = memory.Load32(values + 64) & ~done & ctx.r4.u32;
    auto copy = [&](uint32_t to, uint32_t from) { memory.Store32(values + to, FloatRegisterBits(memory.Load32(from))); };
    // The original leaves its numbers on the stack; so do we
    auto convert = [&](int32_t value) {
        Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(value)));
        return Single(double(value));
    };
    // Only what is asked for and isn't ready yet. These three come from the second source, just as they are
    if ((groups & 0x60) != 0)
    {
        uint32_t record = memory.Load32(values + 8);
        copy(32, record + 44);
        copy(36, record + 48);
        copy(40, record + 28);
    }
    // These come from the first source; one of them is a whole number and has to be turned into a float
    if ((groups & 0x708) != 0)
    {
        uint32_t record = memory.Load32(values);
        copy(24, record + 28);
        memory.Store32(values + 44, SingleBits(convert(int32_t(memory.Load32(record + 40)))));
        copy(48, record + 32);
        copy(52, record + 36);
    }
    // Note which ones are ready now
    memory.Store32(values + 60, done | groups);
    if ((groups & 4) != 0)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t rate = int16_t(memory.Load16(time + 4)), ticks = int32_t(memory.Load32(time + 12));
        // Can't be right: let the original function handle it
        if (rate == 0 || rate == -1)
            return std::nullopt;
        // The part of the present second that is over
        memory.Store32(values + 20, SingleBits(Single(convert(ticks % rate) * double(memory.LoadFloat(time + 8)))));
    }
    return values;
})

// Gives what part of an animation is over at a certain picture.
//   In:  r3 animation; f1 picture
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(820E09E8, animation_frame_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    // The original leaves the number on the stack; so do we
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(int16_t(memory.Load16(ctx.r3.u32 + 16))) - 1));
    return float(FramePart(memory, ctx.r3.u32, ctx.f1.f64));
})

// Goes to a certain picture of an animation, and notes what happens there.
//   In:  r3 state; f1 picture
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820EDAF8, animation_state_seek, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112);
    double wanted = ctx.f1.f64, zero = double(memory.LoadFloat(kRealZero));
    if (memory.Load16(state + 10) >= 0x8000 || std::isnan(wanted))
        return std::nullopt;  // the original reads through null
    uint32_t animation = Call(ctx, base, sub_822FC408, RawTagAddress(memory.Load32(state)), memory.Load32(state + 8));
    int32_t last = int32_t(int16_t(memory.Load16(animation + 16))) - 1;
    // Not before the first and not after the last one
    double most = Single(double(last)), value = wanted > zero ? wanted : zero;
    value = value < most ? value : most;
    Store64(memory, frame + 80, uint64_t(int64_t(last)));
    memory.Store32(state + 24, SingleBits(value));
    memory.Store32(state + 28, SingleBits(FramePart(memory, animation, value)));
    // Which of its moments are over, and which are still to come?
    EventsMark(memory, ctx, base, state, 0);
    uint32_t result = EventsMark(memory, ctx, base, state, 1);
    uint8_t flags = memory.Load8(state + 50);
    // At the end. 2: at the last picture, 4: and it doesn't begin again
    if (!(most > double(memory.LoadFloat(state + 24))))
    {
        memory.Store32(state + 28, memory.Load32(kRealOne));
        flags = (memory.Load16(state + 12) & 2) != 0 ? uint8_t((flags | 2) & 0xFB) : uint8_t(flags | 6);
    }
    memory.Store8(state + 50, uint8_t(flags | 24));
    return result;
})

// Prepares reading how an animation moves a character.
//   In:  r3 graph; r4 animation; r5 where to put what is needed for reading (12 bytes)
//   Out: r3 = 1, or 0 when it doesn't move the character
// (name unconfirmed)
H3_REPLACE_STORES(820E20F8, animation_movement_open, {
    StoreOverlay memory(stores);
    uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = PushFrame(memory, ctx, 30, 112);
    memory.Store32(sp + 28, handle);
    if ((handle & 0xFFFF) >= 0x8000)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    for (uint32_t i = 0; i < 8; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = 0;
    // Where is the animation?
    Call(ctx, base, sub_820E0028, graph, handle, buffer.Address(0), buffer.Address(4));
    // Without its data there is nothing to add
    uint32_t resource = objects::Load32(buffer.Address(0)), entry = objects::Load32(buffer.Address(4));
    memory.Store32(frame + 80, resource);
    memory.Store32(frame + 84, entry);
    if (resource == 0 || entry == 0)
        return 0;
    uint32_t accessor = buffer.Address(16);
    // Work on a copy, and store it back when it is done
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(accessor + i) = memory.Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E2180, resource, entry, accessor);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(accessor + i));
    return result;
})

// Does the same for an overlay.
//   In:  r3 state; r4 which overlay; r5 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820FE170, animation_overlay_movement_open, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    PushFrame(memory, ctx, 29, 128);
    // This is made on the first call. Let the original function do that
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 48);
    // Which animation plays, and at which place in it?
    Call(ctx, base, sub_820E97A8, buffer.Address(0), state, index, buffer.Address(4));
    uint32_t handle = objects::Load32(buffer.Address(0)), graph = RawTagAddress(memory.Load32(state));
    // No animation
    if ((handle & 0xFFFF) >= 0x8000 || graph == 0)
        return 0;
    // Work on a copy, and store it back when it is done
    uint32_t accessor = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(accessor + i) = memory.Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E20F8, graph, handle, accessor);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(accessor + i));
    return result;
})
