// How an object's animation state changes, and how animations are looked up.
//
// An animation "state" says what is playing: which animation, at which frame, how fast. An animation graph is the tag with
// all animations of a model. They are found in it step by step: by mode ("crouch"), by class of weapon ("rifle"), by the
// weapon itself, and at last by what is done ("fire"). For each step a graph can also have an entry "any" (200), that is
// taken when there is none for the wanted one.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/animation_state_calls.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kGameTime = 188;  // TLS 188: +4 s16 ticks per second, +8 seconds per tick, +12 ticks

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTolerance = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kScaleInitial = 0x820332B0;  // 256.0
    constexpr uint32_t kFractionMaximum = 0x82000A40;  // 127.0
    constexpr uint32_t kFourBytesScale = 0x82058680;  // 1 / 1020
    constexpr uint32_t kScaleGuard = 0x827C888C;  // whether that factor is worked out
    constexpr uint32_t kScaleValue = 0x827C8890;  // a factor, worked out the first time
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is

    // More than this can't be right: then the original function handles it
    constexpr int32_t kMaxBlockCount = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address)
    {
        uint32_t bits = memory.Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }

    // Stores a register: 64 bits, the upper half first
    void StoreRegister(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // What the original function leaves on the stack: three registers and the return address
    void SaveGprLr29(StoreOverlay& memory, const PPCContext& ctx)
    {
        const PPCRegister* registers[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
        for (uint32_t i = 0; i < 3; i++)
            StoreRegister(memory, ctx.r1.u32 - 32 + 8 * i, registers[i]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Sets the state of an animation back. (The code of animation_state_record_reset)
    void RecordReset(StoreOverlay& memory, uint32_t record)
    {
        // No animation
        memory.Store32(record + 0, 0xFFFFFFFF);
        memory.Store32(record + 4, 0xFFFFFFFF);
        memory.Store16(record + 8, 0xFFFF);
        memory.Store16(record + 10, 0xFFFF);
        memory.Store16(record + 12, 0);
        memory.Store8(record + 14, 0);
        // The two slots are empty, too
        for (uint32_t i = 0; i < 2; i++)
        {
            memory.Store16(record + 32 + 4 * i, 0xFFFF);
            memory.Store16(record + 34 + 4 * i, 0xFFFF);
            memory.Store16(record + 40 + 2 * i, 0);
        }
        memory.Store16(record + 44, 0);
        memory.Store16(record + 46, 0);
        memory.Store16(record + 48, 0);
        memory.Store8(record + 50, 0);
        // At the usual speed (1), at its beginning (0)
        uint32_t zero = FloatRegisterBits(memory.Load32(kRealZero));
        memory.Store32(record + 20, FloatRegisterBits(memory.Load32(kRealOne)));
        memory.Store32(record + 24, zero);
        memory.Store32(record + 28, zero);
    }

    // Notes a change of a channel, but only once: when it is the same again, only a lower value counts. (The code of
    // animation_channel_record_update)
    void ChannelRecordUpdate(StoreOverlay& memory, uint32_t record, uint32_t byte, int32_t count, uint32_t value)
    {
        // How important it is, 0 to 6
        if (count <= 0)
            count = 0;
        else if (count >= 6)
            count = 6;
        // The same as before: only take the new time if it is shorter
        if (byte == memory.Load8(record + 9) && uint32_t(count) == memory.Load8(record + 8))
        {
            bool above = int16_t(memory.Load16(record + 6)) > int16_t(memory.Load16(value));
            memory.Store16(record + 6, above ? memory.Load16(value) : memory.Load16(record + 6));
            return;
        }
        // Another one: begin again
        memory.Store8(record + 9, uint8_t(byte));
        memory.Store8(record + 8, uint8_t(count));
        memory.Store16(record + 4, memory.Load16(value));
        memory.Store16(record + 6, memory.Load16(value));
        memory.Store16(record + 2, memory.Load16(record));
    }

    // Compares two states of an animation: a bit for each thing that is different. (The code of
    // animation_state_compare_15)
    void StateCompare15(StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b)
    {
        uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
        // One bit for each thing that differs. The original writes the result again after each step; so do we
        uint32_t flags = b0 != a0 ? 1u : 0u;
        memory.Store32(out, flags);
        flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
        memory.Store32(out, flags);
        // 4: another animation
        bool halves = memory.Load16(a + 8) != memory.Load16(b + 8) || memory.Load16(a + 10) != memory.Load16(b + 10);
        flags = memory.Load32(out);
        memory.Store32(out, halves ? (flags | 4) : (flags & ~4u));
        // 8: another number at +12
        bool at12 = memory.Load16(a + 12) != memory.Load16(b + 12);
        flags = memory.Load32(out);
        memory.Store32(out, at12 ? (flags | 8) : (flags & ~8u));
        // 16: another byte at +14
        bool at14 = memory.Load8(a + 14) != memory.Load8(b + 14);
        flags = memory.Load32(out);
        memory.Store32(out, at14 ? (flags | 16) : (flags & ~16u));
    }

    // Works out again the values that are kept ready. (The code of animation_cached_values_update.) The original
    // leaves some numbers on the stack on the way; so do we
    void CachedValuesUpdate(const PPCContext& ctx, GuestStores& stores, StoreOverlay& memory, uint32_t sp, uint32_t state, uint32_t mask)
    {
        auto copyReal = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        // What is needed, isn't there yet, and is asked for now?
        uint32_t valid = memory.Load32(state + 60);
        uint32_t update = (memory.Load32(state + 64) & ~valid) & mask;
        if (update == 0)
        {
            memory.Store32(state + 60, valid | update);
            return;
        }
        // These come from the first source...
        if ((update & 0x60) != 0)
        {
            uint32_t source = memory.Load32(state + 8);
            copyReal(state + 32, source + 44);
            copyReal(state + 36, source + 48);
            copyReal(state + 40, source + 28);
        }
        // ... these from the second...
        if ((update & 1800) != 0)
        {
            uint32_t source = memory.Load32(state + 0);
            copyReal(state + 24, source + 28);
            // The whole number at +40 is needed as a float
            int32_t count = int32_t(memory.Load32(source + 40));
            stores.Store64(sp - 16, uint64_t(int64_t(count)));
            memory.Store32(state + 44, SingleBits(Single(double(int64_t(count)))));
            copyReal(state + 48, source + 32);
            copyReal(state + 52, source + 36);
        }
        // Nobody wants the time: note what is up to date, and be done
        if ((update & 4) == 0)
        {
            memory.Store32(state + 60, valid | update);
            return;
        }
        // ... and this is the time: the part of the present second
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t ticksPerSecond = int32_t(int16_t(memory.Load16(time + 4)));
        double secondsPerTick = Real(memory, time + 8);
        int32_t ticks = int32_t(memory.Load32(time + 12));
        memory.Store32(state + 60, valid | update);
        // What is left over when the ticks are divided by the ticks of a second
        int32_t quotient = (ticksPerSecond == 0 || (ticks == INT32_MIN && ticksPerSecond == -1)) ? 0 : ticks / ticksPerSecond;
        int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(ticksPerSecond));
        stores.Store64(sp - 16, uint64_t(int64_t(remainder)));
        double f13 = Single(double(int64_t(remainder)));
        // In seconds
        memory.Store32(state + 20, SingleBits(Single(f13 * secondsPerTick)));
    }

    // Two averages of four bytes, as numbers from 0 to 1. (The code of byte_quads_average.) The original leaves
    // all the bytes on the stack on the way; so do we
    void ByteQuadsAverage(StoreOverlay& memory, uint32_t sp, uint64_t saved31, uint32_t record, uint32_t outA, uint32_t outB)
    {
        auto byte = [&](uint32_t o) { return uint64_t(memory.Load8(record + o)); };
        memory.Store32(sp - 8, uint32_t(saved31 >> 32));
        memory.Store32(sp - 4, uint32_t(saved31));
        uint64_t b12 = byte(12), b13 = byte(13), b16 = byte(16), b17 = byte(17), b18 = byte(18);
        auto spill = [&](uint32_t at, uint64_t value) {
            memory.Store32(sp - at, uint32_t(value >> 32));
            memory.Store32(sp - at + 4, uint32_t(value));
        };
        // The original leaves each number on the stack; so do we
        spill(80, b12);
        spill(72, b13);
        uint64_t b14 = byte(14), b15 = byte(15), b19 = byte(19);
        spill(64, b16);
        spill(56, b17);
        spill(40, b18);
        spill(48, b14);
        spill(32, b15);
        spill(24, b19);
        auto single = [](uint64_t value) { return Single(double(int64_t(value))); };
        // Add four numbers and divide by 4 * 255: that is their average, from 0 to 1
        double f0 = Single(single(b12) + single(b13));
        double f13 = Single(single(b16) + single(b17));
        f0 = Single(f0 + single(b14));
        double f11 = Single(f13 + single(b18));
        f13 = Single(f0 + single(b15));
        double scale = Real(memory, kFourBytesScale);
        double f12 = Single(f11 + single(b19));
        memory.Store32(outA, SingleBits(Single(f13 * scale)));
        memory.Store32(outB, SingleBits(Single(f12 * scale)));
    }

    // Drives a value up or down. (The code of real_drive_toward_limit)
    void DriveTowardLimit(StoreOverlay& memory, uint32_t value, uint32_t parameters, double f1, double f2)
    {
        double f0 = ppc::Abs(f1);
        double f12 = Real(memory, kRealZero);
        // How fast it may go up, and how fast it brakes, in this time
        double f13 = Single(Real(memory, parameters + 8) * f0);
        f0 = Single(Real(memory, parameters + 12) * f0);
        double f11 = Single(f13 * f2);
        f13 = Real(memory, value);
        f0 = Single(f0 * f2);
        // Up
        if (f1 > f12)
        {
            double f10 = ppc::Neg(f0);
            // It is going down fast: brake
            if (!(f13 > f10))
                f0 = Single(f13 + f0);
            // It is going up already: faster
            else if (!(f13 < f12))
                f0 = Single(f13 + f11);
            else
            {
                // In between: brake to 0 first, and use what is left of the time for going up
                f13 = Single(f13 / f0);
                f0 = Single(f13 + Real(memory, kRealOne));
                f0 = Single(f0 * f11);
            }
            memory.Store32(value, SingleBits(f0));
            // Not faster than allowed
            double maximum = Real(memory, parameters + 0);
            if (f0 > maximum)
                f0 = maximum;
            memory.Store32(value, SingleBits(f0));
            return;
        }
        // The same for down. It is going up fast: brake
        if (!(f13 < f0))
            f0 = Single(f13 - f0);
        // It is going down already: faster
        else if (!(f13 > f12))
            f0 = Single(f13 - f11);
        else
        {
            // In between: brake to 0 first, then use the rest of the time
            f13 = Single(f13 / f0);
            f0 = Single(f13 - Real(memory, kRealOne));
            f0 = Single(f0 * f11);
        }
        memory.Store32(value, SingleBits(f0));
        // Not faster than allowed
        double minimum = ppc::Neg(Real(memory, parameters + 4));
        if (!(f0 > minimum))
            f0 = minimum;
        memory.Store32(value, SingleBits(f0));
    }

    // Which inputs a definition needs: a bit for each. No value when it can't be right
    std::optional<uint32_t> DefinitionMask(const StoreOverlay& memory, uint32_t table, uint32_t definition)
    {
        // Put together what all blocks of the definition need
        uint32_t tag = memory.Load32(((memory.Load32(definition + 16) << 3) & 0x0007FFF8) + table + 4);
        int32_t count = int32_t(memory.Load32(tag + 0));
        uint32_t mask = 0;
        // No blocks: nothing is needed
        if (count <= 0)
            return mask;
        if (count > kMaxBlockCount)
            return std::nullopt;
        // Each block has 520 bytes, and at +476 the bits for what it needs
        uint32_t at = memory.Load32(tag + 4) + 476;
        for (; count != 0; count--, at += 520)
            mask |= memory.Load32(at);
        return mask;
    }
}

// This one is also used by other files (objects/animation_state_calls.h)
void h3::native::objects::animation_calls::StateRecordClear(StoreOverlay& memory, uint32_t record)
{
    // No animation: NONE in every link, and 0 in every counter
    memory.Store8(record + 15, 0xFF);
    memory.Store8(record + 16, 0);
    memory.Store8(record + 17, 1);
    // The set of animations and the animation: none
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store32(record + 4, 0xFFFFFFFF);
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 14, 0);
    // The two it could mix with: none
    for (uint32_t i = 0; i < 2; i++)
    {
        memory.Store16(record + 32 + 4 * i, 0xFFFF);
        memory.Store16(record + 34 + 4 * i, 0xFFFF);
        memory.Store16(record + 40 + 2 * i, 0);
    }
    RecordReset(memory, record);
}

// Empties an animation state: nothing plays.
//   In:  r3 state
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DB4C8, animation_state_record_clear, {
    StoreOverlay memory(stores);
    h3::native::objects::animation_calls::StateRecordClear(memory, ctx.r3.u32);
    return ctx.r3.u32;
})

// Tells an animation channel in how many seconds something will be ready.
//   In:  r3 channel; r4 which event; r5 how important, 0 to 6; f1 seconds, 127 at most
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DBED0, animation_channel_update_from_fraction, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t count = int32_t(ctx.r5.u32);
    // There is room for six at most
    if (count <= 0)
        count = 0;
    else if (count >= 6)
        count = 6;
    // What the original leaves on the stack when it begins
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t frame = sp - 112;
    memory.Store32(frame, sp);
    double f1 = ctx.f1.f64;
    double zero = Real(memory, kRealZero);
    // Between 0 and 127
    if (f1 > zero)
    {
        double maximum = Real(memory, kFractionMaximum);
        if (!(f1 < maximum))
            f1 = maximum;
    }
    else
        f1 = zero;
    // Times 256, so that it fits into a whole number. That number is only set up the first time
    uint32_t guard = memory.Load32(kScaleGuard);
    double scale;
    if ((guard & 1) == 0)
    {
        memory.Store32(kScaleGuard, guard | 1);
        scale = Real(memory, kScaleInitial);
        memory.Store32(kScaleValue, SingleBits(scale));
    }
    else
        scale = Real(memory, kScaleValue);
    // Its lower half is used
    int32_t quantized = ppc::Fctiwz(Single(scale * f1));
    uint64_t spilled = uint64_t(int64_t(quantized));
    memory.Store32(frame + 88, uint32_t(spilled >> 32));
    memory.Store32(frame + 92, uint32_t(spilled));
    memory.Store16(frame + 80, memory.Load16(frame + 94));
    ChannelRecordUpdate(memory, record, ctx.r4.u32, count, frame + 80);
    return ctx.r3.u32;
})

// This one is also used by other files (objects/animation_state_calls.h)
std::optional<uint32_t> h3::native::objects::animation_calls::StateCompare(StoreOverlay& memory, const PPCContext& ctx)
{
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, sp = ctx.r1.u32;
    // The original leaves its registers on the stack; so do we
    SaveGprLr29(memory, ctx);
    memory.Store32(sp - 112, sp);
    StateCompare15(memory, out, a, b);
    // Does it play in one and stand still in the other?
    bool parity = ((memory.Load32(b + 16) ^ memory.Load32(a + 16)) & 1) != 0;
    uint32_t flags = memory.Load32(out);
    memory.Store32(out, parity ? (flags | 0x20) : (flags & 0xFFFFFFDF));
    // Numbers count as the same when they are almost equal
    double tolerance = Real(memory, kRealTolerance);
    double d20 = ppc::Abs(Single(Real(memory, a + 20) - Real(memory, b + 20)));
    flags = memory.Load32(out);
    memory.Store32(out, !(d20 < tolerance) ? (flags | 0x40) : (flags & 0xFFFFFFBF));
    double d24 = ppc::Abs(Single(Real(memory, a + 24) - Real(memory, b + 24)));
    flags = memory.Load32(out);
    memory.Store32(out, !(d24 < tolerance) ? (flags | 0x80) : (flags & 0xFFFFFF7F));
    // The two sources that are mixed in, and how strongly
    for (uint32_t i = 0; i < 2; i++)
    {
        bool halves = memory.Load16(a + 28 + 4 * i) != memory.Load16(b + 28 + 4 * i) ||
            memory.Load16(a + 30 + 4 * i) != memory.Load16(b + 30 + 4 * i);
        if (halves)
            memory.Store32(out, memory.Load32(out) | 0x100);
        if (!(Real(memory, a + 36 + 4 * i) == Real(memory, b + 36 + 4 * i)))
            memory.Store32(out, memory.Load32(out) | 0x200);
    }
    return ctx.r3.u32;
}

// Notes in what two animation states differ, one bit for each thing: so that only that is sent over the network.
//   In:  r3 where to put the bits; r4 and r5 the two states
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820DD0D0, animation_state_compare, {
    StoreOverlay memory(stores);
    return h3::native::objects::animation_calls::StateCompare(memory, ctx);
})

// Gives a set of numbers that are kept ready for the screen (the HUD) another source.
//   In:  r3 the numbers {+0 source, +60 which are ready, +64 which are needed}; r4 new source, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82300688, hud_cached_values_set_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t old = memory.Load32(state + 0);
    // It is the same
    if (source == old)
        return ctx.r3.u32;
    uint32_t table = memory.Load32(kTagTable);
    // What the old one needed isn't needed any more
    uint32_t oldMask = 0;
    if (old != 0)
    {
        std::optional<uint32_t> mask = DefinitionMask(memory, table, old);
        if (!mask)
            return std::nullopt;
        oldMask = *mask;
    }
    // Which values are needed, and which are ready? Take away what only the old one needed
    uint32_t wanted = memory.Load32(state + 64);
    uint32_t valid = memory.Load32(state + 60);
    uint32_t kept = wanted & ~oldMask;
    memory.Store32(state + 0, source);
    memory.Store32(state + 64, kept);
    // What came from the old source isn't valid any more
    memory.Store32(state + 60, valid & 0xFFFFFFF7 & 0xFFFFF8FF);
    // But what the new one needs is
    uint32_t newMask = 0;
    if (source != 0)
    {
        std::optional<uint32_t> mask = DefinitionMask(memory, table, source);
        if (!mask)
            return std::nullopt;
        newMask = *mask;
    }
    memory.Store32(state + 64, kept | newMask);
    CachedValuesUpdate(ctx, stores, memory, ctx.r1.u32, state, 3980);
    return ctx.r3.u32;
})

// Gives how strongly a vehicle's engine works, with a certain name: for its sounds and lights.
//   In:  r3 vehicle's state {+12 to +19 eight numbers, 0 to 255, +92}; r5 name (a string id); r6 where to put it
//   Out: r3 = 1, or 0 when it is another name
// (name unconfirmed)
H3_REPLACE_STORES(82376F48, function_value_from_byte_quads, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, out = ctx.r6.u32, sp = ctx.r1.u32;
    int32_t id = int32_t(ctx.r5.u32);
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 24, ctx.r30.u64);
    stores.Store64(sp - 16, ctx.r31.u64);
    uint32_t frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(frame, sp);
    // Only these five names are known here; for any other the answer is no
    if (id != 571 && id != 558 && id != 572 && id != 573 && id != 1187)
        return 0u;
    uint32_t bits;
    if (id == 1187)
        bits = FloatRegisterBits(memory.Load32(record + 92));
    else
    {
        // The average of the first four, and of the other four
        ByteQuadsAverage(memory, frame, ctx.r6.u64, record, frame + 80, frame + 84);
        double a = Real(memory, frame + 80), b = Real(memory, frame + 84);
        // The average of both; the larger one; or one of them
        if (id == 571)
            bits = SingleBits(Single(Single(a + b) * Real(memory, kRealHalf)));
        else if (id == 558)
            bits = SingleBits(a > b ? a : b);
        else
            bits = SingleBits(id == 572 ? a : b);
    }
    memory.Store32(out, bits);
    return 1u;
})

// Lets a number go towards a target, with limits for how fast it may speed up and brake.
//   In:  r3 the number; r4 limits {+0 most up, +4 most down, +8 speeding up, +12 braking}; f1 target; f3 seconds
//   Out: r3 = 1 when it is there, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820F1138, real_drive_to_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, parameters = ctx.r4.u32, sp = ctx.r1.u32;
    double target = ctx.f1.f64;
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    StoreOverlay memory(stores);
    memory.Store32(sp - 96, sp);
    double current = Real(memory, value);
    // Too high: down. If that is still too high, it isn't there yet
    if (current > target)
    {
        DriveTowardLimit(memory, value, parameters, Real(memory, kRealMinusOne), ctx.f3.f64);
        if (Real(memory, value) > target)
            return 0u;
    }
    else
    {
        // It is there already
        if (!(current < target))
            return 1u;
        DriveTowardLimit(memory, value, parameters, Real(memory, kRealOne), ctx.f3.f64);
        if (Real(memory, value) < target)
            return 0u;
    }
    // It is there, or went too far: exactly the target
    memory.Store32(value, SingleBits(target));
    return 1u;
})

// This one is also used by other files (objects/animation_state_calls.h)
std::optional<uint32_t> h3::native::objects::animation_calls::StateExport(StoreOverlay& memory, const PPCContext& ctx)
{
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kExportGuard = 0x827C88A4;  // whether that factor is worked out
    constexpr uint32_t kExportScale = 0x827C8888;    // 0x827D0000 - 30584
    constexpr uint32_t kExportInitial = 0x82000A04;  // 0.000122 (1 / 8192)
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t zeroBits = FloatRegisterBits(memory.Load32(kRealZero));
    // Which animation of which graph
    memory.Store32(out + 0, memory.Load32(state + 0));
    memory.Store32(out + 4, memory.Load32(state + 4));
    memory.Store16(out + 8, memory.Load16(state + 8));
    memory.Store16(out + 10, memory.Load16(state + 10));
    memory.Store8(out + 14, memory.Load8(state + 14));
    memory.Store16(out + 12, memory.Load16(state + 12));
    // Is there an animation at all?
    auto playing = [&]() {
        return memory.Load8(state + 17) != 0 && memory.Load32(state + 0) != 0xFFFFFFFF && memory.Load16(state + 10) < 0x8000;
    };
    // At which frame, and how fast
    memory.Store32(out + 20, playing() ? FloatRegisterBits(memory.Load32(state + 28)) : zeroBits);
    memory.Store32(out + 24, FloatRegisterBits(memory.Load32(state + 20)));
    memory.Store32(frame - 8, 0x820DCEA4);
    memory.Store32(frame - 96, frame);
    // It stands still when it is at its end and doesn't repeat
    bool active = false;
    if (playing())
    {
        // Something plays: is it held at its end?
        uint8_t flags = memory.Load8(state + 50);
        bool held = (memory.Load16(state + 12) & 1) != 0 && (flags & 1) == 0 && (flags & 4) == 0;
        active = !held;
    }
    // 1: it moves
    uint32_t bits = memory.Load32(out + 16);
    memory.Store32(out + 16, active ? (bits | 1) : (bits & 0xFFFFFFFE));
    // 2: a flag from the state, just as it is
    bool flagged = (memory.Load8(state + 50) & 0x20) != 0;
    bits = memory.Load32(out + 16);
    memory.Store32(out + 16, flagged ? (bits | 2) : (bits & 0xFFFFFFFD));
    uint32_t guard = memory.Load32(kExportGuard);
    // And which animation it is
    memory.Store16(out + 28, memory.Load16(state + 32));
    memory.Store16(out + 30, memory.Load16(state + 34));
    // How strongly the other two are mixed in is kept as a whole number: times 2^-13 gives the real one
    double scale;
    // The scale is set up on the first call only, and kept for all the others
    if ((guard & 1) == 0)
    {
        scale = Real(memory, kExportInitial);
        memory.Store32(kExportScale, SingleBits(scale));
        memory.Store32(kExportGuard, guard | 1);
    }
    else
        scale = Real(memory, kExportScale);
    // The original goes through the stack to turn a whole number into a float; so do we
    auto convert = [&](uint32_t from, uint32_t to) {
        int64_t value = int16_t(memory.Load16(state + from));
        memory.Store32(frame + 80, uint32_t(uint64_t(value) >> 32));
        memory.Store32(frame + 84, uint32_t(uint64_t(value)));
        memory.Store32(out + to, SingleBits(Single(Single(double(value)) * scale)));
    };
    // First the strength and the animation of the one, then the same for the other
    convert(40, 36);
    memory.Store16(out + 32, memory.Load16(state + 36));
    memory.Store16(out + 34, memory.Load16(state + 38));
    convert(42, 40);
    return active ? 1u : 0u;
}

// Copies what others need to know about an animation state.
//   In:  r3 state; r4 where to put it
//   Out: r3 = 1 when it moves, 0 when it stands still
// (name unconfirmed)
H3_REPLACE_STORES(820DCDF0, animation_state_export, {
    StoreOverlay memory(stores);
    return h3::native::objects::animation_calls::StateExport(memory, ctx);
})

namespace
{
    // Finds an entry in a sorted table: look in the middle, then go on in the half where it has to be. 0 when
    // there is none. The original leaves a register on the stack; so do we
    std::optional<uint32_t> BinarySearch(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t table, int32_t key, uint32_t stride)
    {
        // The original leaves a register on the stack; so do we
        StoreRegister(memory, sp - 8, r31);
        uint32_t found = 0;
        // Between these two numbers it has to be
        int32_t low = 0, high = int32_t(memory.Load32(table) - 1);
        bool last = false;
        for (uint32_t steps = 0; !last && !(high < low); steps++)
        {
            if (steps >= 64)
                return std::nullopt;
            int32_t sum = int32_t(uint32_t(high) + uint32_t(low));
            uint32_t entries = memory.Load32(table + 4);
            // Only one is left: this is the last try
            last = uint32_t(high) - uint32_t(low) == 0;
            // The table is sorted: look in the middle, and go on in the half where it has to be
            int32_t mid = sum >> 1;
            uint32_t entry = uint32_t(mid) * stride + entries;
            int32_t value = int32_t(memory.Load32(entry));
            // Is it this one? Else leave out the half where it can't be
            if (value == key)
                found = entry;
            else if (value > key)
                high = mid - 1;
            else
                low = mid + 1;
            if (found != 0)
                break;
        }
        return found;
    }

    // Looks for the next entry that fits. First with the exact names (how one stands, which weapon class, which
    // weapon), then with "any" instead. The original calls a function for this (animation_graph_search_next),
    // which leaves some registers on the stack; so do we
    std::optional<uint32_t> GraphSearchNext(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t (&saved)[8],
        uint64_t iteratorRegister, uint32_t out0, uint32_t out1, uint32_t out2)
    {
        uint32_t iterator = uint32_t(iteratorRegister), frame = sp - 160;
        // The original leaves its registers on the stack; so do we
        for (uint32_t i = 0; i < 8; i++)
            StoreRegister(memory, sp - 72 + 8 * i, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        const uint32_t outs[] = { out0, out1, out2 };
        // A level's key: bit set -> the wildcard 200 (no search when the iterator's own key is 200 already), else the
        // iterator's key; stored to out. Returns false when no search runs. What to look for on a level: the wanted
        // one, or "any" (200)
        auto key = [&](uint32_t state, uint32_t bit, uint32_t keyAt, uint32_t out) {
            uint32_t own = memory.Load32(iterator + keyAt);
            // This time "any" is asked for. If the state's own name is "any" already, that would be the same question
            // again
            if ((state & bit) != 0)
            {
                if (int32_t(own) == 200)
                    return false;
                memory.Store32(out, 200);
                return true;
            }
            memory.Store32(out, own);
            return true;
        };
        uint32_t result = 0;
        // Ask with one name after another, from the most exact to the most general
        for (uint32_t step = 0; result == 0; step++)
        {
            if (step >= 64)
                return std::nullopt;
            // The state counts from 0 to 7: its three bits say on which of the three levels "any" is taken. So first
            // the exact entry is tried, then with "any" on the last level, and so on
            uint32_t state = memory.Load32(iterator + 16);
            if (state >= 8)
                break;
            // Level 1: the mode
            if (memory.Load32(iterator + 20) == 0 && key(state, 4, 4, outs[0]))
            {
                std::optional<uint32_t> found =
                    BinarySearch(memory, frame, iteratorRegister, memory.Load32(iterator + 0) + 92, int32_t(memory.Load32(outs[0])), 40);
                if (!found)
                    return std::nullopt;
                memory.Store32(iterator + 20, *found);
                memory.Store32(iterator + 24, 0);
            }
            uint32_t first = memory.Load32(iterator + 20);
            // There is none: go on to "any" on this level
            if (first == 0)
            {
                memory.Store32(iterator + 24, 0);
                memory.Store32(iterator + 16, (state + 4) & 0xFFFFFFFC);
                continue;
            }
            // Level 2: the class of weapon
            if (memory.Load32(iterator + 24) == 0 && key(state, 2, 8, outs[1]))
            {
                std::optional<uint32_t> found =
                    BinarySearch(memory, frame, iteratorRegister, first + 4, int32_t(memory.Load32(outs[1])), 28);
                if (!found)
                    return std::nullopt;
                memory.Store32(iterator + 24, *found);
            }
            uint32_t second = memory.Load32(iterator + 24);
            if (second == 0)
            {
                // Not in the list: go on to "any" on this level. If that was tried already, begin again on the level
                // above
                uint32_t next = (state + 2) & 0xFFFFFFFE;
                memory.Store32(iterator + 16, next);
                if ((next & 2) == 0)
                    memory.Store32(iterator + 20, 0);
                continue;
            }
            // Level 3: the weapon
            if (key(state, 1, 12, outs[2]))
            {
                std::optional<uint32_t> found =
                    BinarySearch(memory, frame, iteratorRegister, second + 4, int32_t(memory.Load32(outs[2])), 52);
                if (!found)
                    return std::nullopt;
                result = *found;
            }
            // Next time go on with the next state. Levels that change have to be searched again
            uint32_t next = state + 1;
            memory.Store32(iterator + 16, next);
            if ((next & 1) == 0)
            {
                memory.Store32(iterator + 24, 0);
                if ((next & 2) == 0)
                    memory.Store32(iterator + 20, 0);
            }
        }
        return result;
    }

    // What both lookups have in common: a cursor on the stack goes through all entries that could fit, the best
    // first; "inner" says whether there is an animation in one. The first that has one is the result, or else
    // none
    template <typename Inner, typename Registers>
    std::optional<uint32_t> GraphLookup(StoreOverlay& memory, const PPCContext& ctx, uint32_t firstLr, uint32_t nextLr,
        Registers registers, Inner inner)
    {
        uint32_t out = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 192;
        const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        // The original leaves its registers on the stack; so do we
        for (uint32_t i = 0; i < 7; i++)
            StoreRegister(memory, sp - 64 + 8 * i, saved[i]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(frame, sp);
        // Nothing found yet
        memory.Store16(out + 0, 0xFFFF);
        memory.Store16(out + 2, 0xFFFF);
        if (ctx.r6.u32 == 0xFFFFFFFF)
            return out;
        // Set up a cursor for the search on the stack
        uint32_t iterator = frame + 96;
        // Nothing found yet
        memory.Store32(frame + 84, 0xFFFFFFFF);
        memory.Store32(frame + 88, 0xFFFFFFFF);
        memory.Store32(frame + 92, 0xFFFFFFFF);
        // What to look for: how it holds itself, which kind of weapon, and so on
        memory.Store32(iterator + 0, ctx.r4.u32);
        memory.Store32(iterator + 4, ctx.r5.u32);
        // Begin at the first graph
        memory.Store32(iterator + 16, 0);
        memory.Store32(iterator + 20, 0);
        memory.Store32(iterator + 24, 0);
        memory.Store32(iterator + 8, ctx.r6.u32);
        memory.Store32(iterator + 12, ctx.r7.u32);
        uint64_t iteratorRegister = uint64_t(frame) + 96;
        uint64_t first[8];
        registers(first, uint64_t(0), true);
        // Find the first entry that fits
        std::optional<uint32_t> entry =
            GraphSearchNext(memory, frame, firstLr, first, iteratorRegister, frame + 84, frame + 88, frame + 92);
        if (!entry)
            return std::nullopt;
        // Go through the entries until one has the wanted animation (0x8000 and up is "none")
        for (uint32_t steps = 0; memory.Load16(out + 2) >= 0x8000 && *entry != 0; steps++)
        {
            if (steps > 0x10000)
                return std::nullopt;
            // Ask this entry which animation it has, with an answer of "none" to begin with
            memory.Store16(frame + 80, 0xFFFF);
            memory.Store16(frame + 82, 0xFFFF);
            if (!inner(frame, *entry))
                return std::nullopt;
            memory.Store32(out + 0, memory.Load32(frame + 80));
            // None again: go on to the next entry
            if (memory.Load16(out + 2) >= 0x8000)
            {
                uint64_t next[8];
                registers(next, uint64_t(*entry), false);
                entry = GraphSearchNext(memory, frame, nextLr, next, iteratorRegister, frame + 84, frame + 88, frame + 92);
                if (!entry)
                    return std::nullopt;
            }
        }
        // The two halves are stored first, and then the whole word over them. The check compares stores of the
        // same size, so store the halves once more with what they are now
        memory.Store16(out + 0, memory.Load16(out + 0));
        memory.Store16(out + 2, memory.Load16(out + 2));
        memory.Store16(frame + 80, memory.Load16(frame + 80));
        memory.Store16(frame + 82, memory.Load16(frame + 82));
        return out;
    }
}

// Goes on to the next entry of an animation graph that fits mode, class of weapon and weapon: first the exact one,
// then those for "any".
//   In:  r3 cursor {+0 graph, +4 mode, +8 class, +12 weapon, +16 state, +20 and +24 where it is}; r4 to r6 where to
//        put what was found on each level
//   Out: r3 = entry, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820E8A20, animation_graph_search_next, {
    StoreOverlay memory(stores);
    const uint64_t saved[8] = { ctx.r24.u64, ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64,
        ctx.r31.u64 };
    return GraphSearchNext(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

// Finds an animation in a graph by mode, class of weapon, weapon and what is done.
//   In:  r3 where to put it; r4 graph; r5 mode; r6 class; r7 weapon; r8 what is done; r9, r10 and on the stack: where
//        to put under which mode, class and weapon it was found, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820E88E0, animation_graph_lookup_8, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    // What the search leaves on the stack depends on the registers the original has at that time
    auto registers = [&](uint64_t (&saved)[8], uint64_t entry, bool first) {
        const uint64_t values[8] = { ctx.r24.u64, ctx.r10.u64, ctx.r9.u64, ctx.r8.u64, ctx.r5.u64, first ? ctx.r4.u64 : entry,
            ctx.r3.u64, 0xFFFFFFFFFFFFFFFFull };
        for (uint32_t i = 0; i < 8; i++)
            saved[i] = values[i];
    };
    // In an entry: look for what is done
    auto inner = [&](uint32_t frame, uint32_t entry) {
        // The list is sorted, so search by halves
        std::optional<uint32_t> found = BinarySearch(memory, frame, 0xFFFFFFFFFFFFFFFFull, entry + 4, int32_t(ctx.r8.u32), 8);
        if (!found)
            return false;
        // Found: note what goes with it
        if (*found != 0)
            memory.Store32(frame + 80, memory.Load32(*found + 4));
        return true;
    };
    std::optional<uint32_t> out = GraphLookup(memory, ctx, 0x820E895C, 0x820E89C4, registers, inner);
    // Without a wish for a certain entry, that is all
    if (!out || ctx.r6.u32 == 0xFFFFFFFF)
        return out;
    uint32_t frame = sp - 192;
    // The caller can also ask where it was found: write only what is asked for
    if (ctx.r9.u32 != 0)
        memory.Store32(ctx.r9.u32, memory.Load32(frame + 84));
    if (ctx.r10.u32 != 0)
        memory.Store32(ctx.r10.u32, memory.Load32(frame + 88));
    uint32_t third = memory.Load32(sp + 84);
    if (third != 0)
        memory.Store32(third, memory.Load32(frame + 92));
    return out;
})

// Finds an animation for being hurt or dying in a graph: also by from where, and on which part of the body.
//   In:  r3 where to put it; r4 graph; r5 mode; r6 class; r7 weapon; r8 what is done; r9 direction; r10 part of the
//        body; on the stack: where to put under which mode, class and weapon it was found, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822FC4C8, animation_graph_find_damage_animation, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    // What the search leaves on the stack depends on the registers the original has at that time
    auto registers = [&](uint64_t (&saved)[8], uint64_t entry, bool first) {
        const uint64_t values[8] = { ctx.r24.u64, ctx.r8.u64, ctx.r3.u64, ctx.r9.u64, ctx.r10.u64, 0xFFFFFFFFFFFFFFFFull,
            ctx.r5.u64, first ? ctx.r4.u64 : entry };
        for (uint32_t i = 0; i < 8; i++)
            saved[i] = values[i];
    };
    int32_t row = int32_t(ctx.r9.u32), column = int32_t(ctx.r10.u32);
    // In an entry: look for what is done, then for the direction (12 bytes each), then for the part of the body
    auto inner = [&](uint32_t frame, uint32_t entry) {
        // The list is sorted, so search by halves
        std::optional<uint32_t> found = BinarySearch(memory, frame, entry, entry + 28, int32_t(ctx.r8.u32), 16);
        if (!found)
            return false;
        // It isn't there, or it has no such direction
        if (*found == 0 || row < 0 || row >= int32_t(memory.Load32(*found + 4)))
            return true;
        uint32_t rowAt = memory.Load32(*found + 8) + uint32_t(row) * 12;
        // It has no such part of the body
        if (column < 0 || column >= int32_t(memory.Load32(rowAt)))
            return true;
        memory.Store32(frame + 80, memory.Load32(memory.Load32(rowAt + 4) + uint32_t(column) * 4));
        return true;
    };
    std::optional<uint32_t> out = GraphLookup(memory, ctx, 0x822FC544, 0x822FC5F0, registers, inner);
    // Without a wish for a certain entry, that is all
    if (!out || ctx.r6.u32 == 0xFFFFFFFF)
        return out;
    uint32_t frame = sp - 192;
    // The caller can also ask where it was found: write only what is asked for
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t target = memory.Load32(sp + 84 + 8 * i);
        if (target != 0)
            memory.Store32(target, memory.Load32(frame + 84 + 4 * i));
    }
    return out;
})
