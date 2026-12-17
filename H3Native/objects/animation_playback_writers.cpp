// Playing animations: resets, frames, movement scaled to a second, lookups
// by kind, the two aim angles an overlay is at, samples added to a buffer
// (docs/ROADMAP.md 6.4 simulation; addresses 820D-820E, 8212, 822F-8230),
// decompiled as H3_REPLACE_STORES (replace.h). The callees store only to
// their stack or an output given in a GuestFrame; they are called
// (guest_call.h). Frames are recorded (cseries/call_frame.h). Float natives
// turn flush mode off; comparisons with NaN go the way the originals'
// branches do. Reads that follow a store go through a StoreOverlay. Names
// are guesses ("name unconfirmed").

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
PPC_EXTERN_FUNC(sub_820E0028);  // an animation's resource and entry
PPC_EXTERN_FUNC(sub_820E20F8);  // animation_movement_open
PPC_EXTERN_FUNC(sub_820E2180);  // an accessor of its movement data
PPC_EXTERN_FUNC(sub_820E97A8);  // animation_overlay_get
PPC_EXTERN_FUNC(sub_821022B8);  // the animation that counts for events
PPC_EXTERN_FUNC(sub_820E6368);  // a 16-bit fraction as a real
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_822FAB28);  // animation_state_offsets_get
PPC_EXTERN_FUNC(sub_822FC408);  // an animation by its handle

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
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 18700 0.0001, +
    // 18888 2 pi; lis -32253 - 20612 30.0 (frames a second); lis -32134
    // (0x827A0000) - 11188 / - 11184 how near an angle has to be; lis -32140
    // + 17952 four pairs {kind, name}; lis -32131 - 30556 set once
    // sub_820E6368 has made its constant.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kLeastAngle = 0x8202490C;
    constexpr uint32_t kTurn = 0x820249C8;
    constexpr uint32_t kFrameRate = 0x8202AF7C;
    constexpr uint32_t kNearMoving = 0x8279D44C;
    constexpr uint32_t kNearResting = 0x8279D450;
    constexpr uint32_t kKindNames = 0x82744620;
    constexpr uint32_t kFractionReady = 0x827C88A4;

    bool Playing(const StoreOverlay& memory, uint32_t state)
    {
        return memory.Load8(state + 17) != 0 && memory.Load32(state) != kNone && memory.Load16(state + 10) < 0x8000;
    }

    // How far a frame is in an animation, 0.0 to 1.0 (820E09E8).
    double FramePart(const StoreOverlay& memory, uint32_t animation, double frame)
    {
        double zero = double(memory.LoadFloat(kRealZero)), one = double(memory.LoadFloat(kRealOne));
        double last = Single(double(int32_t(int16_t(memory.Load16(animation + 16))) - 1));
        if (!(last > zero))
            return one;
        double part = Single(frame / last);
        return !(part > zero) ? zero : part < one ? part : one;
    }

    // 820E0278 without its frame: the bits of the events
    // still to come (+46, which = 1) or gone by (+48, which = 0) at the
    // frame (+24); +46 is cleared first either way.
    uint32_t EventsMark(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t which)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        memory.Store16(state + 46, 0);
        if (!Playing(memory, state) || (memory.Load16(state + 12) & 0x80) != 0)
            return state;
        uint32_t animation = Call(ctx, base, sub_821022B8, state);
        if (which > 1)
            return animation;
        double frame = real(state + 24);
        bool later = (real(state + 20) < double(memory.LoadFloat(kRealZero))) != (which == 1);
        uint32_t bits = state + (which == 1 ? 46 : 48), events = memory.Load32(animation + 48);
        int32_t count = events != 0 ? int32_t(memory.Load32(animation + 44)) : 0;
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t event = events + uint32_t(i) * 4;
            double at = Single(double(int16_t(memory.Load16(event + 2))));
            if (later ? at > frame : at < frame)
                memory.Store16(bits,
                    uint16_t(memory.Load16(bits) | objects::ShiftBit(uint32_t(int32_t(int16_t(memory.Load16(event)))))));
        }
        return animation;
    }

    // An aim angle's target and value (at +target and +value) for a wanted
    // one, between its limits (+least, + 4 the most); a full circle's goes
    // the shorter way round.
    void AimAngleSet(StoreOverlay& memory, uint32_t state, double wanted, uint32_t least, uint32_t target, uint32_t value)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        double low = real(state + least), high = real(state + least + 4), turn = real(kTurn), small = real(kLeastAngle);
        double angle = wanted > low ? wanted : low;
        if (!(angle < high))
            angle = high;
        if (ppc::Abs(Single(Single(high - low) - turn)) < small)
        {
            memory.Store32(state + target, SingleBits(angle));
            memory.Store32(state + value, SingleBits(angle));
            return;
        }
        double current = real(state + value), apart = ppc::Abs(Single(current - angle));
        for (double other : { Single(wanted - turn), Single(wanted + turn) })
        {
            if (other < low || other > high)
                continue;
            double away = Single(current - other);
            away = Single(away * away);
            if (!(away < apart))
                continue;
            angle = other;
            apart = away;
        }
        bool moving = !(ppc::Abs(Single(real(state + target) - current)) < small);
        memory.Store32(state + target, SingleBits(angle));
        if (apart < real(moving ? kNearMoving : kNearResting))
            memory.Store32(state + value, SingleBits(angle));
    }
}

// animation_state_initialize(r3 state) -> state: nothing playing, its rate
// 1.0 (name unconfirmed).
H3_REPLACE_STORES(820DB528, animation_state_initialize, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32;
    memory.Store32(state, kNone);
    memory.Store32(state + 4, kNone);
    memory.Store16(state + 8, 0xFFFF);
    memory.Store16(state + 10, 0xFFFF);
    memory.Store16(state + 12, 0);
    memory.Store8(state + 14, 0);
    memory.Store32(state + 20, memory.Load32(kRealOne));
    memory.Store32(state + 24, memory.Load32(kRealZero));
    memory.Store32(state + 28, memory.Load32(kRealZero));
    memory.Store32(state + 32, kNone);
    memory.Store32(state + 36, kNone);
    for (uint32_t offset = 40; offset < 50; offset += 2)
        memory.Store16(state + offset, 0);
    memory.Store8(state + 50, 0);
    return state;
})

// aim_yaw_set(r3 aim, f1 wanted) -> aim: AimAngleSet with the limits +36 /
// +40, the target +28 and the value +20 (name unconfirmed).
H3_REPLACE_STORES(820DBB78, aim_yaw_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    AimAngleSet(memory, ctx.r3.u32, ctx.f1.f64, 36, 28, 20);
    return ctx.r3.u32;
})

// aim_pitch_set(r3 aim, f1 wanted) -> aim: the same at +44 / +48, +32, +24
// (name unconfirmed).
H3_REPLACE_STORES(820DBCA0, aim_pitch_set, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    AimAngleSet(memory, ctx.r3.u32, ctx.f1.f64, 44, 32, 24);
    return ctx.r3.u32;
})

// animation_overlay_get(r3 out handle, r4 state, r5 index, r6 optional out
// weight) -> out: an overlay's handle (+32, 4 bytes each) and its weight
// (u16 +40 as a real; 0.0 without one). Saves r28-r31, a 128-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(820E97A8, animation_overlay_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, state = ctx.r4.u32, index = ctx.r5.u32, weight = ctx.r6.u32, overlay = state + 32 + index * 4;
    PushFrame(memory, ctx, 28, 128);
    if (weight != 0)
    {
        uint32_t bits = memory.Load32(kRealZero);
        if (memory.Load16(overlay + 2) < 0x8000)
        {
            if ((memory.Load32(kFractionReady) & 1) == 0)
                return std::nullopt;
            Call(ctx, base, sub_820E6368, state + (index + 20) * 2);
            bits = SingleBits(ctx.f1.f64);
        }
        memory.Store32(weight, bits);
    }
    memory.Store16(out, memory.Load16(overlay));
    memory.Store16(out + 2, memory.Load16(overlay + 2));
    return out;
})

// animation_state_set_frame(r3 state, f1 frame) -> the animation: the frame
// (+20) between 0.0 and the last one. f1's home (sp + 28), LR, r31 and the
// 112-byte frame recorded (name unconfirmed).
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
    double most = Single(double(last)), value = wanted > zero ? Single(wanted) : zero;
    memory.Store32(frame + 80, SingleBits(zero));
    memory.Store32(frame + 88, SingleBits(most));
    memory.Store32(frame + 92, uint32_t(last));
    memory.Store32(state + 20, SingleBits(value < most ? value : most));
    return animation;
})

// animation_state_velocity_get(r3 state, r4 out velocity, r5 out turn) ->
// the r3 the last call leaves: what its movement at the frame (+24) is a
// second at its rate (+20); zero when nothing plays. LR, r30 / r31, f31 and
// the 144-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822FAF30, animation_state_velocity_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, turn = ctx.r5.u32;
    Store64(memory, ctx.r1.u32 - 32, ctx.f31.u64);
    PushFrame(memory, ctx, 30, 144);
    if (!Playing(memory, state))
    {
        memory.Store32(turn, memory.Load32(kRealZero));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, 0);
        return state;
    }
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    double rate = Single(real(state + 20) * real(kFrameRate));
    GuestFrame buffer(ctx, base, 64);
    uint32_t result = Call(ctx, base, sub_820E1DA0, state, uint32_t(objects::TruncateToInt32(real(state + 24))), buffer.Address(8),
        buffer.Address(0));
    auto scaled = [&](uint32_t offset) { return SingleBits(Single(double(objects::LoadFloat(buffer.Address(offset))) * rate)); };
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, scaled(8 + i));
    memory.Store32(turn, scaled(0));
    return result;
})

// animation_state_pivot_get(r3 state, r4 out offset, r5 out velocity) ->
// bool: animation_state_offsets_get at its frame (+24), the second one a
// second. LR, r30 / r31 and the 128-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822FAA68, animation_state_pivot_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, offset = ctx.r4.u32, velocity = ctx.r5.u32;
    PushFrame(memory, ctx, 30, 128);
    if (!Playing(memory, state))
        return 0;
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 48);
    uint32_t second = buffer.Address(0), first = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(first + i) = memory.Load32(offset + i);
    ctx.f1.f64 = real(state + 24);
    if ((Call(ctx, base, sub_822FAB28, state, offset, first, second) & 0xFF) == 0)
        return 0;
    double rate = real(kFrameRate);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        memory.Store32(offset + i, objects::Load32(first + i));
        memory.Store32(velocity + i, SingleBits(Single(double(objects::LoadFloat(second + i)) * rate)));
    }
    return 1;
})

// object_animation_find_current(r3 out handle, r4 object, r5 / r6 modes, r7
// name) -> out: object_animation_find by the object's own first mode
// (+132), NONE without one. LR, r30 / r31 and the 176-byte frame recorded
// (name unconfirmed).
H3_REPLACE_STORES(821215C8, object_animation_find_current, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    const uint32_t wanted[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    PushFrame(memory, ctx, 30, 176);
    GuestFrame buffer(ctx, base, 96);
    uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;
    h3::GuestRef<uint32_t>(handle) = kNone;
    bool found = (Call(ctx, base, sub_820E84A8, object, memory.Load32(object + 132), wanted[0], wanted[1], wanted[2], 0u,
                      buffer.Address(48), buffer.Address(32)) & 0xFF) != 0;
    uint32_t value = found ? objects::Load32(handle) : kNone;
    memory.Store16(out, uint16_t(value >> 16));
    memory.Store16(out + 2, uint16_t(value));
    return out;
})

// object_animation_find_kind(r3 out handle, r4 object, r5 / r6 / r7 modes,
// r8 kind, r9 out name) -> out: object_animation_find by the kind's name
// (four pairs), both NONE without one. Saves r28-r31, a 176-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(821205D0, object_animation_find_kind, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32, kind = ctx.r8.u32, nameAt = ctx.r9.u32, name = kNone, value = kNone;
    const uint32_t modes[3] = { ctx.r5.u32, ctx.r6.u32, ctx.r7.u32 };
    PushFrame(memory, ctx, 28, 176);
    for (uint32_t i = 0; i < 4; i++)
        if (memory.Load32(kKindNames + i * 8) == kind)
        {
            name = memory.Load32(kKindNames + i * 8 + 4);
            break;
        }
    if (name != kNone)
    {
        GuestFrame buffer(ctx, base, 96);
        uint32_t handle = buffer.Address(64);
        h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;
        h3::GuestRef<uint32_t>(handle) = kNone;
        if ((Call(ctx, base, sub_820E84A8, object, modes[0], modes[1], modes[2], name, 0u, buffer.Address(32), buffer.Address(16))
                & 0xFF) != 0)
            value = objects::Load32(handle);
        else
            name = kNone;
    }
    memory.Store32(nameAt, name);
    memory.Store16(out, uint16_t(value >> 16));
    memory.Store16(out + 2, uint16_t(value));
    return out;
})

// sample_block_add(r3 mixer, r4 channel, r5 samples (low word)) -> mixer:
// 256 samples added to the channel's block (1024 bytes) of the mixer's +28.
// r5's home (sp + 32) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES(822F8AE8, sample_block_add, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t mixer = ctx.r3.u32, channel = ctx.r4.u32, samples = ctx.r5.u32, blocks = memory.Load32(mixer + 28);
    Store64(memory, ctx.r1.u32 + 32, ctx.r5.u64);
    if (blocks == 0 || channel >= memory.Load32(blocks))
        return mixer;
    uint32_t block = memory.Load32(blocks + 4) + (channel << 10);
    for (uint32_t i = 0; i < 256; i++)
    {
        double sample = double(objects::LoadFloat(samples + i * 4)), sum = double(objects::LoadFloat(block + i * 4));
        // Which NaN of two wins depends on the operands' order.
        memory.Store32(block + i * 4, SingleBits(Single((i & 7) == 3 ? sum + sample : sample + sum)));
    }
    return mixer;
})

// script_values_refresh(r3 values, r4 wanted) -> values: the wanted groups
// (+64) not yet in +60: 0x60: +32 .. +40 of the +8 record, 0x708: +24, +44
// .. +52 of the +0 record, 4: +20, the part of a second gone. The int's
// conversion (sp - 16) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES(82300598, script_values_refresh, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t values = ctx.r3.u32, done = memory.Load32(values + 60), groups = memory.Load32(values + 64) & ~done & ctx.r4.u32;
    auto copy = [&](uint32_t to, uint32_t from) { memory.Store32(values + to, FloatRegisterBits(memory.Load32(from))); };
    auto convert = [&](int32_t value) {
        Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(value)));
        return Single(double(value));
    };
    if ((groups & 0x60) != 0)
    {
        uint32_t record = memory.Load32(values + 8);
        copy(32, record + 44);
        copy(36, record + 48);
        copy(40, record + 28);
    }
    if ((groups & 0x708) != 0)
    {
        uint32_t record = memory.Load32(values);
        copy(24, record + 28);
        memory.Store32(values + 44, SingleBits(convert(int32_t(memory.Load32(record + 40)))));
        copy(48, record + 32);
        copy(52, record + 36);
    }
    memory.Store32(values + 60, done | groups);
    if ((groups & 4) != 0)
    {
        uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
        int32_t rate = int16_t(memory.Load16(time + 4)), ticks = int32_t(memory.Load32(time + 12));
        if (rate == 0 || rate == -1)
            return std::nullopt;
        memory.Store32(values + 20, SingleBits(Single(convert(ticks % rate) * double(memory.LoadFloat(time + 8)))));
    }
    return values;
})

// animation_frame_part(r3 animation, f1 frame) -> f1: how far the frame is
// in it, 0.0 to 1.0 (1.0 for one of a single frame). The last frame (sp -
// 16) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES_FLOAT(820E09E8, animation_frame_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(int16_t(memory.Load16(ctx.r3.u32 + 16))) - 1));
    return float(FramePart(memory, ctx.r3.u32, ctx.f1.f64));
})

// animation_state_seek(r3 state, f1 frame) -> the r3 the last call leaves:
// the frame (+24) within the animation, how far that is (+28), the events'
// bits and the flags (+50): 2 at the end, with 4 unless flag 2 of u16 +12;
// 8 and 16. LR, r30 / r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(820EDAF8, animation_state_seek, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112);
    double wanted = ctx.f1.f64, zero = double(memory.LoadFloat(kRealZero));
    if (memory.Load16(state + 10) >= 0x8000 || std::isnan(wanted))
        return std::nullopt;  // the original reads through null
    uint32_t animation = Call(ctx, base, sub_822FC408, RawTagAddress(memory.Load32(state)), memory.Load32(state + 8));
    int32_t last = int32_t(int16_t(memory.Load16(animation + 16))) - 1;
    double most = Single(double(last)), value = wanted > zero ? wanted : zero;
    value = value < most ? value : most;
    Store64(memory, frame + 80, uint64_t(int64_t(last)));
    memory.Store32(state + 24, SingleBits(value));
    memory.Store32(state + 28, SingleBits(FramePart(memory, animation, value)));
    EventsMark(memory, ctx, base, state, 0);
    uint32_t result = EventsMark(memory, ctx, base, state, 1);
    uint8_t flags = memory.Load8(state + 50);
    if (!(most > double(memory.LoadFloat(state + 24))))
    {
        memory.Store32(state + 28, memory.Load32(kRealOne));
        flags = (memory.Load16(state + 12) & 2) != 0 ? uint8_t((flags | 2) & 0xFB) : uint8_t(flags | 6);
    }
    memory.Store8(state + 50, uint8_t(flags | 24));
    return result;
})

// animation_movement_open(r3 graph, r4 handle, r5 out accessor) -> bool:
// its movement data's accessor (12 bytes). The handle's home (sp + 28), LR,
// r30 / r31 and the 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820E20F8, animation_movement_open, {
    StoreOverlay memory(stores);
    uint32_t graph = ctx.r3.u32, handle = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = PushFrame(memory, ctx, 30, 112);
    memory.Store32(sp + 28, handle);
    if ((handle & 0xFFFF) >= 0x8000)
        return 0;
    GuestFrame buffer(ctx, base, 32);
    for (uint32_t i = 0; i < 8; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = 0;
    Call(ctx, base, sub_820E0028, graph, handle, buffer.Address(0), buffer.Address(4));
    uint32_t resource = objects::Load32(buffer.Address(0)), entry = objects::Load32(buffer.Address(4));
    memory.Store32(frame + 80, resource);
    memory.Store32(frame + 84, entry);
    if (resource == 0 || entry == 0)
        return 0;
    uint32_t accessor = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(accessor + i) = memory.Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E2180, resource, entry, accessor);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(accessor + i));
    return result;
})

// animation_overlay_movement_open(r3 state, r4 index, r5 out accessor) ->
// bool: the same for an overlay of a state. Saves r29-r31, a 128-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(820FE170, animation_overlay_movement_open, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    PushFrame(memory, ctx, 29, 128);
    if ((memory.Load32(kFractionReady) & 1) == 0)
        return std::nullopt;
    GuestFrame buffer(ctx, base, 48);
    Call(ctx, base, sub_820E97A8, buffer.Address(0), state, index, buffer.Address(4));
    uint32_t handle = objects::Load32(buffer.Address(0)), graph = RawTagAddress(memory.Load32(state));
    if ((handle & 0xFFFF) >= 0x8000 || graph == 0)
        return 0;
    uint32_t accessor = buffer.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(accessor + i) = memory.Load32(out + i);
    uint32_t result = Call(ctx, base, sub_820E20F8, graph, handle, accessor);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(accessor + i));
    return result;
})
