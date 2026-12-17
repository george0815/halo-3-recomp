// Animation state and lookup writers over read-only callees (docs/
// ROADMAP.md 6.4 simulation; addresses 820E-8212, 821A): an overlay's next
// frame, animations by mode with fallbacks, a looping sequence of steps,
// decompiled as H3_REPLACE_STORES (replace.h). The callees store only to
// their stack or an output given in a GuestFrame; they are called
// (guest_call.h). Frames are recorded (cseries/call_frame.h). Float natives
// turn flush mode off and decline on NaN inputs. Reads that follow a store
// go through a StoreOverlay. Names are guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_820E6368);  // a 16-bit fraction as a real
PPC_EXTERN_FUNC(sub_820E8710);  // object_animation_modes_resolve
PPC_EXTERN_FUNC(sub_820E8850);  // an animation table's entry by name
PPC_EXTERN_FUNC(sub_820E88E0);  // animation_graph_lookup_8
PPC_EXTERN_FUNC(sub_820E8A20);  // the next table of a search by modes
PPC_EXTERN_FUNC(sub_820E97A8);
PPC_EXTERN_FUNC(sub_820E9830);
PPC_EXTERN_FUNC(sub_822FC408);  // an animation by its handle
PPC_EXTERN_FUNC(sub_822FC468);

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
    constexpr uint32_t kAny = 200;  // the string id of "any"
    // lis -32254 (0x82020000) + 18700 0.0001, - 9200 0.0, - 10000 1.0; lis
    // -32253 + 15296 0.25; lis -32256 + 2460 8192.0; lis -32131
    // (0x827D0000) - 30568 / - 30572 a constant made once and its flag, -
    // 30556 sub_820E6368's flag.
    constexpr uint32_t kLeastRate = 0x8202490C;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kRateRange = 0x8203385C;  // lis -32253 + 14428: 0.2
    constexpr uint32_t kRateLeast = 0x82022510;  // lis -32254 + 9488
    constexpr uint32_t kFractionSource = 0x8200099C;
    constexpr uint32_t kFractionFlag = 0x827C8898;
    constexpr uint32_t kFraction = 0x827C8894;
    constexpr uint32_t kRealFlag = 0x827C88A4;
    constexpr uint32_t kSequences = 0x827E3640;  // lis -32130 + 13888
    constexpr uint32_t kTime = 0x827D1F10;       // lis -32131 + 7952
    constexpr uint32_t kThousand = 0x820336F0;
}

namespace
{
    // animation_overlay_step's body (820E95C8) without its frame.
    std::optional<uint32_t> OverlayStep(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t direction,
        uint32_t way, double wanted)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
        auto stop = [&] {
            memory.Store16(state + 40, 0);
            return 0u;
        };
        uint32_t tag = memory.Load32(state), handle = memory.Load32(state + 8);
        if (memory.Load8(state + 17) == 0 || tag == kNone || memory.Load16(state + 10) >= 0x8000)
            return stop();
        uint32_t graph = RawTagAddress(tag), animation = Call(ctx, base, sub_822FC408, graph, handle);
        if (animation == 0 || memory.Load8(animation + 19) == 0 || memory.Load16(state + 34) >= 0x8000)
            return stop();
        if ((memory.Load8(state + 50) & 0x20) != 0)
            return 1;
        if ((memory.Load32(kRealFlag) & 1) == 0 || std::isnan(wanted))
            return std::nullopt;  // sub_820E6368's first call makes its constant
        double one = real(kRealOne), part = wanted > real(kRealZero) ? (wanted < one ? wanted : one) : real(kRealQuarter);
        GuestFrame buffer(ctx, base, 32);
        uint32_t fractionAt = buffer.Address(0), rateAt = buffer.Address(4);
        uint32_t second = objects::Load32(Call(ctx, base, sub_820E97A8, buffer.Address(8), state, 0u, rateAt));
        Call(ctx, base, sub_820E9830, graph, handle, second, direction, way, fractionAt, rateAt);
        Call(ctx, base, sub_820E6368, state + 40);
        double fraction = ctx.f1.f64, rate = real(state + 20);
        fraction = Single(Single(at(fractionAt) - fraction) * part + fraction);
        rate = Single(Single(at(rateAt) - rate) * part + rate);
        if (std::isnan(fraction) || std::isnan(rate))
            return std::nullopt;
        uint32_t made = memory.Load32(kFractionFlag);
        if ((made & 1) == 0)
        {
            memory.Store32(kFractionFlag, made | 1);
            memory.Store32(kFraction, memory.Load32(kFractionSource));
        }
        memory.Store16(state + 40, uint16_t(objects::TruncateToInt32(Single(real(kFraction) * fraction))));
        memory.Store16(state + 42, 0);
        double least = real(kLeastRate);
        memory.Store32(state + 20, SingleBits(rate > least ? rate : least));
        return 1;
    }
}

// animation_overlay_step(r3 state, r4, r6 bool, f1 part) -> whether it
// plays: a set animation (byte +17, tag +0, handle +8) with frames (byte
// +19) and a second one (u16 +34), not held (byte +50 bit 5): the fraction
// (u16 +40) and the rate (+20, at least 0.0001) go a part (0.25, or f1 up
// to 1.0) of the way to the wanted ones; without it the fraction is 0.
// Saves r24-r31 and f31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(820E95C8, animation_overlay_step, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    Store64(memory, ctx.r1.u32 - 80, ctx.f31.u64);
    PushFrame(memory, ctx, 24, 176);
    return OverlayStep(memory, ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r6.u32, ctx.f1.f64);
})

// animation_search_modes(r3 out handle, r4 graph, r5 / r6 / r7 modes (NONE:
// any), r8 name) -> out: the first table of the search (sub_820E8A20) that
// has the name (sub_820E8850, at +16, 8 bytes): its handle, else NONE.
// Saves r28-r31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(821214B0, animation_search_modes, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, name = ctx.r8.u32;
    const uint32_t search[7] = { ctx.r4.u32, ctx.r5.u32 == kNone ? kAny : ctx.r5.u32, ctx.r6.u32 == kNone ? kAny : ctx.r6.u32,
        ctx.r7.u32 == kNone ? kAny : ctx.r7.u32, 0, 0, 0 };
    PushFrame(memory, ctx, 28, 176);
    GuestFrame buffer(ctx, base, 48);
    for (uint32_t i = 0; i < 3; i++)
        h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = kNone;
    for (uint32_t i = 0; i < 7; i++)
        h3::GuestRef<uint32_t>(buffer.Address(16 + i * 4)) = search[i];
    uint32_t handle = kNone;
    for (uint32_t steps = 0; (handle & 0xFFFF) >= 0x8000; steps++)
    {
        if (steps > 64)
            return std::nullopt;
        uint32_t table =
            Call(ctx, base, sub_820E8A20, buffer.Address(16), buffer.Address(8), buffer.Address(4), buffer.Address(0));
        if (table == 0)
            break;
        uint32_t entry = Call(ctx, base, sub_820E8850, table + 16, name, 8u);
        handle = entry != 0 ? memory.Load32(entry + 4) : kNone;
    }
    memory.Store16(out, uint16_t(handle >> 16));
    memory.Store16(out + 2, uint16_t(handle));
    return out;
})

// object_animation_find(r3 object, r4 / r5 / r6 modes, r7 name, r8 flags,
// r9 out modes, r10 out found modes, caller's +84 out handle) -> bool: the
// animation for the resolved modes; with flag 2 also as name 12 ("idle"?),
// and with flag 4 whether the modes exist at all with "any" in place of
// the later ones (the found modes then say so). Name 182 that isn't there
// becomes 138 / any / any. Saves r21-r31, a 208-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(820E84A8, object_animation_find, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, name = ctx.r7.u32, flags = ctx.r8.u32, modesAt = ctx.r9.u32, foundAt = ctx.r10.u32;
    uint32_t out = memory.Load32(ctx.r1.u32 + 84), graph = RawTagAddress(memory.Load32(object + 124));
    const uint32_t wanted[3] = { ctx.r4.u32, ctx.r5.u32, ctx.r6.u32 };
    PushFrame(memory, ctx, 21, 208);
    // Past the stack argument at + 4 of the buffer space.
    GuestFrame buffer(ctx, base, 64);
    uint32_t modesBuffer = buffer.Address(16), foundBuffer = buffer.Address(32), handleBuffer = buffer.Address(48), modes[4], found[4];
    for (uint32_t i = 0; i < 16; i += 4)
        h3::GuestRef<uint32_t>(modesBuffer + i) = memory.Load32(modesAt + i);
    Call(ctx, base, sub_820E8710, object, wanted[0], wanted[1], wanted[2], name, modesBuffer);
    for (uint32_t i = 0; i < 4; i++)
    {
        modes[i] = objects::Load32(modesBuffer + i * 4);
        memory.Store32(modesAt + i * 4, modes[i]);
        h3::GuestRef<uint32_t>(foundBuffer + i * 4) = modes[i];
    }
    uint32_t handle = 0;
    auto lookup = [&](uint32_t which) {
        h3::GuestRef<uint32_t>(buffer.Address(4)) = foundBuffer + 8;
        handle = objects::Load32(Call(ctx, base, sub_820E88E0, handleBuffer, graph, modes[0], modes[1], modes[2], which, foundBuffer,
            foundBuffer + 4));
        return int16_t(uint16_t(handle)) >= 0;
    };
    auto entry = [&](uint32_t table, uint32_t mode) {
        return table != 0 && Call(ctx, base, sub_820E8850, table + 4, mode, 52u) != 0;
    };
    bool result = lookup(modes[3]), idle = false;
    if (!result && (flags & 2) != 0)
        result = idle = lookup(12);
    for (uint32_t i = 0; i < 4; i++)
        found[i] = objects::Load32(foundBuffer + i * 4);
    if (idle)
        found[3] = 12;
    if (!result && (flags & 4) != 0)
    {
        uint32_t table = Call(ctx, base, sub_822FC468, graph, modes[0], modes[1]);
        if (entry(table, modes[2]))
            result = true;
        else if (entry(table, kAny))
        {
            result = true;
            found[2] = kAny;
        }
        if (!result)
        {
            table = Call(ctx, base, sub_822FC468, graph, modes[0], kAny);
            if (entry(table, modes[2]))
            {
                result = true;
                found[1] = kAny;
            }
            else if (entry(table, kAny))
            {
                result = true;
                found[1] = found[2] = kAny;
            }
        }
        if (!result)
        {
            table = Call(ctx, base, sub_822FC468, graph, kAny, kAny);
            if (entry(table, kAny))
            {
                result = true;
                found[0] = found[1] = found[2] = kAny;
            }
        }
        if (!result && name == 182)
        {
            result = true;
            found[0] = 138;
            found[1] = found[2] = kAny;
            found[3] = 182;
        }
    }
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(foundAt + i * 4, found[i]);
    memory.Store16(out, uint16_t(handle >> 16));
    memory.Store16(out + 2, uint16_t(handle));
    return result ? 1 : 0;
})

// tag_sequence_update(r3 tag, r4 out step) -> whether the current step
// still holds: the tag's (s8 +16) 36-byte sequence: its values (+12 / +16)
// count down by the time since +28; the first step (16 bytes, +0 / +4)
// whose value + s32 +12 isn't past its length (+8, when s16 +2 is above 0)
// is the current one (+24), held until +32 (its seconds (+4) from now).
// NONE without a sequence. r30 / r31 and the time (sp - 32) recorded, no
// frame (name unconfirmed).
H3_REPLACE_STORES(821A3FD0, tag_sequence_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r4.u32, sp = ctx.r1.u32;
    auto signedAt = [&](uint32_t address) { return int32_t(memory.Load32(address)); };
    int32_t index = int8_t(memory.Load8(RawTagAddress(ctx.r3.u32) + 16));
    Store64(memory, sp - 16, ctx.r30.u64);
    Store64(memory, sp - 8, ctx.r31.u64);
    uint32_t sequence = index == -1 ? 0 : memory.Load32(memory.Load32(kSequences) + 164) + uint32_t(index * 36);
    if (sequence == 0)
    {
        memory.Store32(out, kNone);
        return 0;
    }
    int32_t time = signedAt(memory.Load32(kTime) + 168);
    if (signedAt(sequence + 32) <= time)
    {
        memory.Store32(sequence + 32, 0);
        memory.Store32(sequence + 24, kNone);
    }
    uint32_t passed = uint32_t(time) - memory.Load32(sequence + 28), values = memory.Load32(sequence + 16);
    int32_t count = signedAt(sequence + 12), steps = signedAt(sequence), step = 0;
    if (count > 0x10000 || steps > 0x10000)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
    {
        int32_t left = int32_t(memory.Load32(values + uint32_t(i) * 4) - passed);
        memory.Store32(values + uint32_t(i) * 4, left < 0 ? 0 : uint32_t(left));
    }
    for (; step < steps; step++)
    {
        uint32_t value = values + uint32_t(step) * 4, entry = memory.Load32(sequence + 4) + uint32_t(step) * 16;
        int32_t sum = int32_t(memory.Load32(value) + memory.Load32(entry + 12));
        memory.Store32(value, uint32_t(sum));
        if (int16_t(memory.Load16(entry + 2)) <= 0 || sum < signedAt(entry + 8) || step >= steps - 1)
            break;
        memory.Store32(value, 0);
    }
    memory.Store32(out, uint32_t(step));
    int32_t current = signedAt(sequence + 24);
    bool holds = step <= current && time < signedAt(sequence + 32);
    if (step >= current && !holds)
    {
        memory.Store32(sequence + 24, uint32_t(step));
        double seconds = double(memory.LoadFloat(memory.Load32(sequence + 4) + uint32_t(step) * 16 + 4));
        if (std::isnan(seconds))
            return std::nullopt;
        Store64(memory, sp - 32, uint64_t(int64_t(time)));
        memory.Store32(sequence + 32, uint32_t(objects::TruncateToInt32(
            Single(seconds * double(memory.LoadFloat(kThousand)) + Single(double(time))))));
    }
    memory.Store32(sequence + 28, uint32_t(time));
    return holds ? 1 : 0;
})

// animation_movement_rate_update(r3 state, r4 direction, r6 bool, f1 part)
// -> bool: a moving animation (byte +19) plays at the rate (+20) of how
// much of the direction is along its own (+116; held in [0, 1]): through
// its overlay (animation_overlay_step) with the velocity that gives, or
// without one a part of the way to 0.2 x that + 0.8. When it doesn't the
// overlay's fraction (u16 +40) is 0. Saves r28-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(820E9398, animation_movement_rate_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r3.u32, direction = ctx.r4.u32, way = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 144);
    double part = ctx.f1.f64, zero = real(kRealZero), one = real(kRealOne);
    auto stop = [&] {
        memory.Store16(state + 40, 0);
        return 0u;
    };
    uint32_t tag = memory.Load32(state);
    if (memory.Load8(state + 17) == 0 || tag == kNone || memory.Load16(state + 10) >= 0x8000)
        return stop();
    uint32_t animation = Call(ctx, base, sub_822FC408, RawTagAddress(tag), memory.Load32(state + 8));
    if (animation == 0 || memory.Load8(animation + 19) == 0)
        return stop();
    const double v[3] = { real(direction), real(direction + 4), real(direction + 8) };
    const double own[3] = { real(animation + 116), real(animation + 120), real(animation + 124) };
    double along = Single(own[0] * v[0] + Single(own[1] * v[1] + Single(own[2] * v[2])));
    // The upper limit is tested on a sum in another order.
    double tested = Single(v[0] * own[0] + Single(own[2] * v[2] + Single(own[1] * v[1])));
    if (std::isnan(along) || std::isnan(part))
        return std::nullopt;
    along = !(along > zero) ? zero : tested < one ? along : one;
    if (memory.Load16(state + 34) < 0x8000)
    {
        int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
        double speed = Single(Single(Single(double(rate)) * real(animation + 128)) * along);
        GuestFrame buffer(ctx, base, 64);
        for (uint32_t i = 0; i < 3; i++)
        {
            uint32_t bits = SingleBits(Single(own[i] * speed));
            h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = bits;
            memory.Store32(frame + 80 + i * 4, bits);
        }
        std::optional<uint32_t> result = OverlayStep(memory, ctx, base, state, buffer.Address(0), way, part);
        if (result && *result == 0)
            return stop();
        return result;
    }
    if ((memory.Load8(state + 50) & 0x20) != 0)
        return stop();
    double current = real(state + 20), least = real(kLeastRate);
    double wanted = Single(along * real(kRateRange) + real(kRateLeast));
    double value = Single(Single(wanted - current) * (part > zero ? part : real(kRealQuarter)) + current);
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(state + 20, SingleBits(value > least ? value : least));
    return 1;
})
