// Finding the right animation for what an object does, and playing overlays: animations that are put on top of others, such
// as leaning into a turn, or wheels that turn.
//
// An animation is looked up with four words (string ids): how it moves ("combat", "crouch"...), the class of its weapon,
// the weapon itself, and the action ("reload"). If there is none for a word, "any" is tried.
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
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_820E6368);  // short_to_real_scaled: a 16-bit fraction as a real
PPC_EXTERN_FUNC(sub_820E8710);  // object_animation_modes_resolve
PPC_EXTERN_FUNC(sub_820E8850);  // animation_table_find: an animation table's entry by name
PPC_EXTERN_FUNC(sub_820E88E0);  // animation_graph_lookup_8
PPC_EXTERN_FUNC(sub_820E8A20);  // animation_graph_search_next: the next table of a search by modes
PPC_EXTERN_FUNC(sub_820E97A8);  // animation_overlay_get
PPC_EXTERN_FUNC(sub_820E9830);  // animation_get_blend_rate_and_weight
PPC_EXTERN_FUNC(sub_822FC408);  // animation_graph_get_animation: an animation by its handle
PPC_EXTERN_FUNC(sub_822FC468);  // animation_graph_find_mode_class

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
    constexpr uint32_t kAny = names::kAny;
    constexpr uint32_t kLeastRate = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kRateRange = 0x8203385C;  // 0.2
    constexpr uint32_t kRateLeast = 0x82022510;  // 0.8
    constexpr uint32_t kFractionSource = 0x8200099C;  // 8192.0
    constexpr uint32_t kFractionFlag = 0x827C8898;  // whether that factor is worked out
    constexpr uint32_t kFraction = 0x827C8894;  // a factor, worked out the first time
    constexpr uint32_t kRealFlag = 0x827C88A4;  // whether that factor is worked out
    constexpr uint32_t kSequences = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kTime = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time
    constexpr uint32_t kThousand = 0x820336F0;  // 1000.0
}

namespace
{
    // One step of an animation that lies on top of others. (The code of animation_overlay_step)
    std::optional<uint32_t> OverlayStep(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t direction,
        uint32_t way, double wanted)
    {
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
        auto stop = [&] {
            memory.Store16(state + 40, 0);
            return 0u;
        };
        // Is there an animation on top at all?
        uint32_t tag = memory.Load32(state), handle = memory.Load32(state + 8);
        if (memory.Load8(state + 17) == 0 || tag == kNone || memory.Load16(state + 10) >= 0x8000)
            return stop();
        uint32_t graph = RawTagAddress(tag), animation = Call(ctx, base, sub_822FC408, graph, handle);
        // It has to have more than one picture, and a second one to go to
        if (animation == 0 || memory.Load8(animation + 19) == 0 || memory.Load16(state + 34) >= 0x8000)
            return stop();
        // It is held as it is
        if ((memory.Load8(state + 50) & 0x20) != 0)
            return 1;
        if ((memory.Load32(kRealFlag) & 1) == 0 || std::isnan(wanted))
            return std::nullopt;  // sub_820E6368's first call makes its constant
        // How far to go in this tick: a quarter of the way, if not told otherwise
        double one = real(kRealOne), part = wanted > real(kRealZero) ? (wanted < one ? wanted : one) : real(kRealQuarter);
        GuestFrame buffer(ctx, base, 32);
        uint32_t fractionAt = buffer.Address(0), rateAt = buffer.Address(4);
        // Where should it be, and how fast should it play?
        uint32_t second = objects::Load32(Call(ctx, base, sub_820E97A8, buffer.Address(8), state, 0u, rateAt));
        Call(ctx, base, sub_820E9830, graph, handle, second, direction, way, fractionAt, rateAt);
        // Where is it now?
        Call(ctx, base, sub_820E6368, state + 40);
        double fraction = ctx.f1.f64, rate = real(state + 20);
        // Go a part of the way
        fraction = Single(Single(at(fractionAt) - fraction) * part + fraction);
        rate = Single(Single(at(rateAt) - rate) * part + rate);
        if (std::isnan(fraction) || std::isnan(rate))
            return std::nullopt;
        // The first call makes the factor from "0 to 1" to "0 to 8192"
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

// Lets an overlay go a bit further in the direction where it should be, so that it doesn't jump.
//   In:  r3 overlay {+20 speed, +40 how far}; r4 direction; r6 a flag that is passed on; f1 how much of the way
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820E95C8, animation_overlay_step, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    // What the original function leaves on the stack
    Store64(memory, ctx.r1.u32 - 80, ctx.f31.u64);
    PushFrame(memory, ctx, 24, 176);
    return OverlayStep(memory, ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r6.u32, ctx.f1.f64);
})

// Finds an animation by its name, first for exactly these words, then with "any" for more and more of them.
//   In:  r3 where to put the handle; r4 graph; r5 to r7 words, NONE for "any"; r8 name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(821214B0, animation_search_modes, {
    StoreOverlay memory(stores);
    uint32_t out = ctx.r3.u32, name = ctx.r8.u32;
    // Set up the search on the stack
    const uint32_t search[7] = { ctx.r4.u32, ctx.r5.u32 == kNone ? kAny : ctx.r5.u32, ctx.r6.u32 == kNone ? kAny : ctx.r6.u32,
        ctx.r7.u32 == kNone ? kAny : ctx.r7.u32, 0, 0, 0 };
    PushFrame(memory, ctx, 28, 176);
    GuestFrame buffer(ctx, base, 48);
    for (uint32_t i = 0; i < 3; i++)
        h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = kNone;
    for (uint32_t i = 0; i < 7; i++)
        h3::GuestRef<uint32_t>(buffer.Address(16 + i * 4)) = search[i];
    uint32_t handle = kNone;
    // Try one table after the other until one has it
    for (uint32_t steps = 0; (handle & 0xFFFF) >= 0x8000; steps++)
    {
        if (steps > 64)
            return std::nullopt;
        uint32_t table =
            Call(ctx, base, sub_820E8A20, buffer.Address(16), buffer.Address(8), buffer.Address(4), buffer.Address(0));
        if (table == 0)
            break;
        // Look the name up in this table (8 bytes for each entry)
        uint32_t entry = Call(ctx, base, sub_820E8850, table + 16, name, 8u);
        handle = entry != 0 ? memory.Load32(entry + 4) : kNone;
    }
    // (The handle is written as two halves, as in the original)
    memory.Store16(out, uint16_t(handle >> 16));
    memory.Store16(out + 2, uint16_t(handle));
    return out;
})

// Finds the animation for what an object does, and tells for which words it was found.
//   In:  r3 object; r4 to r6 words; r7 action; r8 flags: 2 "idle" is good enough, 4 it is enough when there is
//        anything for these words; r9 where to put the words asked for; r10 where to put the words found; on the
//        stack: where to put the handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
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
    // The object can use other words than those asked for (a weapon can count as another one)
    Call(ctx, base, sub_820E8710, object, wanted[0], wanted[1], wanted[2], name, modesBuffer);
    for (uint32_t i = 0; i < 4; i++)
    {
        modes[i] = objects::Load32(modesBuffer + i * 4);
        memory.Store32(modesAt + i * 4, modes[i]);
        h3::GuestRef<uint32_t>(foundBuffer + i * 4) = modes[i];
    }
    uint32_t handle = 0;
    // Look for one action
    auto lookup = [&](uint32_t which) {
        h3::GuestRef<uint32_t>(buffer.Address(4)) = foundBuffer + 8;
        handle = objects::Load32(Call(ctx, base, sub_820E88E0, handleBuffer, graph, modes[0], modes[1], modes[2], which, foundBuffer,
            foundBuffer + 4));
        return int16_t(uint16_t(handle)) >= 0;
    };
    // Is there anything for this word?
    auto entry = [&](uint32_t table, uint32_t mode) {
        return table != 0 && Call(ctx, base, sub_820E8850, table + 4, mode, 52u) != 0;
    };
    // First the action itself, then "idle"
    bool result = lookup(modes[3]), idle = false;
    if (!result && (flags & 2) != 0)
        result = idle = lookup(names::kIdle);
    for (uint32_t i = 0; i < 4; i++)
        found[i] = objects::Load32(foundBuffer + i * 4);
    if (idle)
        found[3] = names::kIdle;
    // Neither: is there anything for these words? Put in "any", from the last word to the first
    if (!result && (flags & 4) != 0)
    {
        // The first two words are known; the third as it is, or "any"
        uint32_t table = Call(ctx, base, sub_822FC468, graph, modes[0], modes[1]);
        if (entry(table, modes[2]))
            result = true;
        else if (entry(table, kAny))
        {
            result = true;
            found[2] = kAny;
        }
        // Then with "any" for the second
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
        // And at last with "any" for all three
        if (!result)
        {
            table = Call(ctx, base, sub_822FC468, graph, kAny, kAny);
            if (entry(table, kAny))
            {
                result = true;
                found[0] = found[1] = found[2] = kAny;
            }
        }
        // A special case: 182 goes back to the way 138
        if (!result && name == names::kUserAnimation)
        {
            result = true;
            found[0] = 138;
            found[1] = found[2] = kAny;
            found[3] = 182;
        }
    }
    for (uint32_t i = 0; i < 4; i++)
        // Hand out what was found
        memory.Store32(foundAt + i * 4, found[i]);
    memory.Store16(out, uint16_t(handle >> 16));
    memory.Store16(out + 2, uint16_t(handle));
    return result ? 1 : 0;
})

// Lets a sound that is asked for again and again go on step by step: a different version when it comes often.
//   In:  r3 sound; r4 where to put the step, NONE when the sound has no steps
//   Out: r3 = 1 when the present step is still going on, else 0
// (name unconfirmed)
H3_REPLACE_STORES(821A3FD0, tag_sequence_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t out = ctx.r4.u32, sp = ctx.r1.u32;
    auto signedAt = [&](uint32_t address) { return int32_t(memory.Load32(address)); };
    int32_t index = int8_t(memory.Load8(RawTagAddress(ctx.r3.u32) + 16));
    // The original leaves its registers on the stack; so do we
    Store64(memory, sp - 16, ctx.r30.u64);
    Store64(memory, sp - 8, ctx.r31.u64);
    uint32_t sequence = index == -1 ? 0 : memory.Load32(memory.Load32(kSequences) + 164) + uint32_t(index * 36);
    if (sequence == 0)
    {
        memory.Store32(out, kNone);
        return 0;
    }
    // The present time, in milliseconds. Is the step over?
    int32_t time = signedAt(memory.Load32(kTime) + 168);
    if (signedAt(sequence + 32) <= time)
    {
        memory.Store32(sequence + 32, 0);
        memory.Store32(sequence + 24, kNone);
    }
    // How long ago was the last call?
    uint32_t passed = uint32_t(time) - memory.Load32(sequence + 28), values = memory.Load32(sequence + 16);
    int32_t count = signedAt(sequence + 12), steps = signedAt(sequence), step = 0;
    if (count > 0x10000 || steps > 0x10000)
        return std::nullopt;
    // Each step has a counter that goes down with time
    for (int32_t i = 0; i < count; i++)
    {
        int32_t left = int32_t(memory.Load32(values + uint32_t(i) * 4) - passed);
        memory.Store32(values + uint32_t(i) * 4, left < 0 ? 0 : uint32_t(left));
    }
    // And up with each call. When it is over its limit, go on to the next step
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
    // A step can't be followed by a lower one before its time is over
    bool holds = step <= current && time < signedAt(sequence + 32);
    if (step >= current && !holds)
    {
        memory.Store32(sequence + 24, uint32_t(step));
        // A new step: until when does it go on?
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

// Plays an animation of moving as fast as the object moves in the direction the animation is made for.
//   In:  r3 animation on top {+20 speed, +40 how far}; r4 direction, 1 long at full speed; r6 a flag that is passed
//        on; f1 how much of the way in one tick
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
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
    // Is there one at all?
    uint32_t tag = memory.Load32(state);
    if (memory.Load8(state + 17) == 0 || tag == kNone || memory.Load16(state + 10) >= 0x8000)
        return stop();
    uint32_t animation = Call(ctx, base, sub_822FC408, RawTagAddress(tag), memory.Load32(state + 8));
    if (animation == 0 || memory.Load8(animation + 19) == 0)
        return stop();
    const double v[3] = { real(direction), real(direction + 4), real(direction + 8) };
    const double own[3] = { real(animation + 116), real(animation + 120), real(animation + 124) };
    // How much of the movement is in its direction? 0 to 1
    double along = Single(own[0] * v[0] + Single(own[1] * v[1] + Single(own[2] * v[2])));
    // The upper limit is tested on a sum in another order.
    double tested = Single(v[0] * own[0] + Single(own[2] * v[2] + Single(own[1] * v[1])));
    if (std::isnan(along) || std::isnan(part))
        return std::nullopt;
    along = !(along > zero) ? zero : tested < one ? along : one;
    // With a second animation: it lies on top. Hand over the speed that this gives
    if (memory.Load16(state + 34) < 0x8000)
    {
        // Units a second = units a frame, times ticks a second, times how much of it goes this way
        int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
        double speed = Single(Single(Single(double(rate)) * real(animation + 128)) * along);
        GuestFrame buffer(ctx, base, 64);
        // Each of the three directions gets its part
        for (uint32_t i = 0; i < 3; i++)
        {
            uint32_t bits = SingleBits(Single(own[i] * speed));
            h3::GuestRef<uint32_t>(buffer.Address(i * 4)) = bits;
            memory.Store32(frame + 80 + i * 4, bits);
        }
        std::optional<uint32_t> result = OverlayStep(memory, ctx, base, state, buffer.Address(0), way, part);
        // 0 means that there is nothing to play
        if (result && *result == 0)
            return stop();
        return result;
    }
    if ((memory.Load8(state + 50) & 0x20) != 0)
        return stop();
    // Else just let it play faster or slower, 0.8 to 1 times its speed; go there a quarter of the way in each tick
    double current = real(state + 20), least = real(kLeastRate);
    double wanted = Single(along * real(kRateRange) + real(kRateLeast));
    double value = Single(Single(wanted - current) * (part > zero ? part : real(kRealQuarter)) + current);
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(state + 20, SingleBits(value > least ? value : least));
    return 1;
})
