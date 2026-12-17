// Animation-state updates that call their leaf helpers (docs/ROADMAP.md
// 6.4, objects; addresses 820DB-82377): a record reset in front of
// 820DB528's, a channel update from a clamped fraction, a state
// comparison with float tolerances, a cached-values source switch, a
// function value picked by id from four averaged bytes and a real driven
// to a target, decompiled as H3_REPLACE_STORES (replace.h). Each inlines
// its callee as that callee's native computes it: 820DB528
// animation_state_record_reset, 820DBF90 animation_channel_record_update,
// 820DD230 animation_state_compare_15, 82300598
// animation_cached_values_update (a tail call), 82377030
// byte_quads_average, 820F11C8 real_drive_toward_limit (all
// H3_REPLACE_STORES natives). Frames (LR, saved registers, back chain)
// and the callees' red-zone / frame stores are recorded. Float steps
// follow the listings one single-precision rounding at a time; branch
// senses as recompiled (NaN per `fcmpu` + branch). The float ones decline
// in flush mode (ppc::FlushModeOn). Reads that follow a store go through
// a StoreOverlay. 820DB4C8, 820DD0D0 and 820DCDF0 are also functions
// (objects/animation_state_calls.h) for natives whose originals call
// them. Names are guesses ("name unconfirmed").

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

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0), + 8700 =
    // 0x820221FC (1.0), + 11712 = 0x82022DC0 (0.5), + 18700 = 0x8202490C
    // (1e-4); lis -32253 (0x82030000) + 10552 = 0x82032938 (-1.0), + 12976
    // = 0x820332B0 (256.0); lis -32256 (0x82000000) + 2624 = 0x82000A40
    // (127.0); lis -32250 (0x82060000) - 31104 = 0x82058680 (1 / 1020); lis
    // -32131 (0x827D0000) - 30580 / - 30576 = 0x827C888C / 0x827C8890 (a
    // lazily set scale: guard bit 0, value).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTolerance = 0x8202490C;
    constexpr uint32_t kRealMinusOne = 0x82032938;
    constexpr uint32_t kScaleInitial = 0x820332B0;
    constexpr uint32_t kFractionMaximum = 0x82000A40;
    constexpr uint32_t kFourBytesScale = 0x82058680;
    constexpr uint32_t kScaleGuard = 0x827C888C;
    constexpr uint32_t kScaleValue = 0x827C8890;
    // lis -32131 (0x827D0000) - 244 = 0x827CFF0C (the tag table: 8-byte
    // entries, address at +4).
    constexpr uint32_t kTagTable = 0x827CFF0C;

    // 82300688: a tag's 520-byte block count past this is stale.
    constexpr int32_t kMaxBlockCount = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address)
    {
        uint32_t bits = memory.Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }

    // A 64-bit register stored (std) through memory.
    void StoreRegister(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // __savegprlr_29: r29 .. r31 at -32 .. -16, LR at -8.
    void SaveGprLr29(StoreOverlay& memory, const PPCContext& ctx)
    {
        const PPCRegister* registers[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
        for (uint32_t i = 0; i < 3; i++)
            StoreRegister(memory, ctx.r1.u32 - 32 + 8 * i, registers[i]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // 820DB528 animation_state_record_reset(record).
    void RecordReset(StoreOverlay& memory, uint32_t record)
    {
        memory.Store32(record + 0, 0xFFFFFFFF);
        memory.Store32(record + 4, 0xFFFFFFFF);
        memory.Store16(record + 8, 0xFFFF);
        memory.Store16(record + 10, 0xFFFF);
        memory.Store16(record + 12, 0);
        memory.Store8(record + 14, 0);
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
        uint32_t zero = FloatRegisterBits(memory.Load32(kRealZero));
        memory.Store32(record + 20, FloatRegisterBits(memory.Load32(kRealOne)));
        memory.Store32(record + 24, zero);
        memory.Store32(record + 28, zero);
    }

    // 820DBF90 animation_channel_record_update(record, byte, count, s16
    // pointer): count clamped to 0..6; +9 == byte and +8 == count -> +6 =
    // *value when +6 is above it (signed); else +9 = byte, +8 = count, +4
    // = +6 = *value, +2 = +0.
    void ChannelRecordUpdate(StoreOverlay& memory, uint32_t record, uint32_t byte, int32_t count, uint32_t value)
    {
        if (count <= 0)
            count = 0;
        else if (count >= 6)
            count = 6;
        if (byte == memory.Load8(record + 9) && uint32_t(count) == memory.Load8(record + 8))
        {
            bool above = int16_t(memory.Load16(record + 6)) > int16_t(memory.Load16(value));
            memory.Store16(record + 6, above ? memory.Load16(value) : memory.Load16(record + 6));
            return;
        }
        memory.Store8(record + 9, uint8_t(byte));
        memory.Store8(record + 8, uint8_t(count));
        memory.Store16(record + 4, memory.Load16(value));
        memory.Store16(record + 6, memory.Load16(value));
        memory.Store16(record + 2, memory.Load16(record));
    }

    // 820DD230 animation_state_compare_15(out, a, b): *out = which fields
    // differ (bit 0 word +0, 1 word +4, 2 u16 +8 / +10, 3 u16 +12, 4 byte
    // +14), stored as each is decided.
    void StateCompare15(StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b)
    {
        uint32_t b0 = memory.Load32(b), a0 = memory.Load32(a), a4 = memory.Load32(a + 4), b4 = memory.Load32(b + 4);
        uint32_t flags = b0 != a0 ? 1u : 0u;
        memory.Store32(out, flags);
        flags = a4 != b4 ? (flags | 2) : (flags & ~2u);
        memory.Store32(out, flags);
        bool halves = memory.Load16(a + 8) != memory.Load16(b + 8) || memory.Load16(a + 10) != memory.Load16(b + 10);
        flags = memory.Load32(out);
        memory.Store32(out, halves ? (flags | 4) : (flags & ~4u));
        bool at12 = memory.Load16(a + 12) != memory.Load16(b + 12);
        flags = memory.Load32(out);
        memory.Store32(out, at12 ? (flags | 8) : (flags & ~8u));
        bool at14 = memory.Load8(a + 14) != memory.Load8(b + 14);
        flags = memory.Load32(out);
        memory.Store32(out, at14 ? (flags | 16) : (flags & ~16u));
    }

    // 82300598 animation_cached_values_update(state, mask) at the stack
    // pointer sp (its -16 spills recorded).
    void CachedValuesUpdate(const PPCContext& ctx, GuestStores& stores, StoreOverlay& memory, uint32_t sp, uint32_t state, uint32_t mask)
    {
        auto copyReal = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        uint32_t valid = memory.Load32(state + 60);
        uint32_t update = (memory.Load32(state + 64) & ~valid) & mask;
        if (update == 0)
        {
            memory.Store32(state + 60, valid | update);
            return;
        }
        if ((update & 0x60) != 0)
        {
            uint32_t source = memory.Load32(state + 8);
            copyReal(state + 32, source + 44);
            copyReal(state + 36, source + 48);
            copyReal(state + 40, source + 28);
        }
        if ((update & 1800) != 0)
        {
            uint32_t source = memory.Load32(state + 0);
            copyReal(state + 24, source + 28);
            int32_t count = int32_t(memory.Load32(source + 40));
            stores.Store64(sp - 16, uint64_t(int64_t(count)));
            memory.Store32(state + 44, SingleBits(Single(double(int64_t(count)))));
            copyReal(state + 48, source + 32);
            copyReal(state + 52, source + 36);
        }
        if ((update & 4) == 0)
        {
            memory.Store32(state + 60, valid | update);
            return;
        }
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t ticksPerSecond = int32_t(int16_t(memory.Load16(time + 4)));
        double secondsPerTick = Real(memory, time + 8);
        int32_t ticks = int32_t(memory.Load32(time + 12));
        memory.Store32(state + 60, valid | update);
        int32_t quotient = (ticksPerSecond == 0 || (ticks == INT32_MIN && ticksPerSecond == -1)) ? 0 : ticks / ticksPerSecond;
        int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(ticksPerSecond));
        stores.Store64(sp - 16, uint64_t(int64_t(remainder)));
        double f13 = Single(double(int64_t(remainder)));
        memory.Store32(state + 20, SingleBits(Single(f13 * secondsPerTick)));
    }

    // 82377030 byte_quads_average(record, out a, out b) at the stack
    // pointer sp with r31 = saved31: std r31 at -8 and every byte at -80
    // .. -24 (the listing's order) recorded; *a = (+12 .. +15) / 1020, *b
    // = (+16 .. +19) / 1020.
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

    // 820F11C8 real_drive_toward_limit(value, parameters, f1 input, f2
    // seconds), as its native.
    void DriveTowardLimit(StoreOverlay& memory, uint32_t value, uint32_t parameters, double f1, double f2)
    {
        double f0 = ppc::Abs(f1);
        double f12 = Real(memory, kRealZero);
        double f13 = Single(Real(memory, parameters + 8) * f0);
        f0 = Single(Real(memory, parameters + 12) * f0);
        double f11 = Single(f13 * f2);
        f13 = Real(memory, value);
        f0 = Single(f0 * f2);
        if (f1 > f12)
        {
            double f10 = ppc::Neg(f0);
            if (!(f13 > f10))
                f0 = Single(f13 + f0);
            else if (!(f13 < f12))
                f0 = Single(f13 + f11);
            else
            {
                f13 = Single(f13 / f0);
                f0 = Single(f13 + Real(memory, kRealOne));
                f0 = Single(f0 * f11);
            }
            memory.Store32(value, SingleBits(f0));
            double maximum = Real(memory, parameters + 0);
            if (f0 > maximum)
                f0 = maximum;
            memory.Store32(value, SingleBits(f0));
            return;
        }
        if (!(f13 < f0))
            f0 = Single(f13 - f0);
        else if (!(f13 > f12))
            f0 = Single(f13 - f11);
        else
        {
            f13 = Single(f13 / f0);
            f0 = Single(f13 - Real(memory, kRealOne));
            f0 = Single(f0 * f11);
        }
        memory.Store32(value, SingleBits(f0));
        double minimum = ppc::Neg(Real(memory, parameters + 4));
        if (!(f0 > minimum))
            f0 = minimum;
        memory.Store32(value, SingleBits(f0));
    }

    // 82300688's mask of a definition: the OR of the words at +476 of its
    // tag's 520-byte blocks (tag +0 count, +4 address), through the tag
    // index at +16. nullopt past kMaxBlockCount.
    std::optional<uint32_t> DefinitionMask(const StoreOverlay& memory, uint32_t table, uint32_t definition)
    {
        uint32_t tag = memory.Load32(((memory.Load32(definition + 16) << 3) & 0x0007FFF8) + table + 4);
        int32_t count = int32_t(memory.Load32(tag + 0));
        uint32_t mask = 0;
        if (count <= 0)
            return mask;
        if (count > kMaxBlockCount)
            return std::nullopt;
        uint32_t at = memory.Load32(tag + 4) + 476;
        for (; count != 0; count--, at += 520)
            mask |= memory.Load32(at);
        return mask;
    }
}

// 820DB4C8 as a function (objects/animation_state_calls.h; its native below).
void h3::native::objects::animation_calls::StateRecordClear(StoreOverlay& memory, uint32_t record)
{
    memory.Store8(record + 15, 0xFF);
    memory.Store8(record + 16, 0);
    memory.Store8(record + 17, 1);
    memory.Store32(record + 0, 0xFFFFFFFF);
    memory.Store32(record + 4, 0xFFFFFFFF);
    memory.Store16(record + 8, 0xFFFF);
    memory.Store16(record + 10, 0xFFFF);
    memory.Store16(record + 12, 0);
    memory.Store8(record + 14, 0);
    for (uint32_t i = 0; i < 2; i++)
    {
        memory.Store16(record + 32 + 4 * i, 0xFFFF);
        memory.Store16(record + 34 + 4 * i, 0xFFFF);
        memory.Store16(record + 40 + 2 * i, 0);
    }
    RecordReset(memory, record);
}

// animation_state_record_clear(r3 record) -> r3 as it came: byte +15 =
// -1, +16 = 0, +17 = 1, the head of 820DB528's reset (+0 / +4 NONE, u16
// +8 / +10 -1, +12 0, byte +14 0, the two u16 pairs and zeros) stored, then
// falls through into 820DB528 (the whole reset again) (name unconfirmed).
H3_REPLACE_STORES(820DB4C8, animation_state_record_clear, {
    StoreOverlay memory(stores);
    h3::native::objects::animation_calls::StateRecordClear(memory, ctx.r3.u32);
    return ctx.r3.u32;
})

// animation_channel_update_from_fraction(r3 record, r4 byte, r5 count,
// f1 fraction) -> r3 as it came: LR and the 112-byte frame recorded;
// count clamped to 0..6; f1 > 0.0 -> capped at 127.0 (0x82000A40, `bge`);
// else (NaN too) 0.0. The scale 0x827C8890 is set to 256.0 (0x820332B0)
// on first use (guard bit 0 of 0x827C888C). fctiwz(single(scale x f1))
// stored with stfd at frame +88, its low half copied to frame +80, then
// 820DBF90(record, byte, count, frame + 80) (name unconfirmed).
H3_REPLACE_STORES(820DBED0, animation_channel_update_from_fraction, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32;
    int32_t count = int32_t(ctx.r5.u32);
    if (count <= 0)
        count = 0;
    else if (count >= 6)
        count = 6;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    uint32_t frame = sp - 112;
    memory.Store32(frame, sp);
    double f1 = ctx.f1.f64;
    double zero = Real(memory, kRealZero);
    if (f1 > zero)
    {
        double maximum = Real(memory, kFractionMaximum);
        if (!(f1 < maximum))
            f1 = maximum;
    }
    else
        f1 = zero;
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
    int32_t quantized = ppc::Fctiwz(Single(scale * f1));
    uint64_t spilled = uint64_t(int64_t(quantized));
    memory.Store32(frame + 88, uint32_t(spilled >> 32));
    memory.Store32(frame + 92, uint32_t(spilled));
    memory.Store16(frame + 80, memory.Load16(frame + 94));
    ChannelRecordUpdate(memory, record, ctx.r4.u32, count, frame + 80);
    return ctx.r3.u32;
})

// 820DD0D0 as a function (objects/animation_state_calls.h; its native below).
std::optional<uint32_t> h3::native::objects::animation_calls::StateCompare(StoreOverlay& memory, const PPCContext& ctx)
{
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, sp = ctx.r1.u32;
    SaveGprLr29(memory, ctx);
    memory.Store32(sp - 112, sp);
    StateCompare15(memory, out, a, b);
    bool parity = ((memory.Load32(b + 16) ^ memory.Load32(a + 16)) & 1) != 0;
    uint32_t flags = memory.Load32(out);
    memory.Store32(out, parity ? (flags | 0x20) : (flags & 0xFFFFFFDF));
    double tolerance = Real(memory, kRealTolerance);
    double d20 = ppc::Abs(Single(Real(memory, a + 20) - Real(memory, b + 20)));
    flags = memory.Load32(out);
    memory.Store32(out, !(d20 < tolerance) ? (flags | 0x40) : (flags & 0xFFFFFFBF));
    double d24 = ppc::Abs(Single(Real(memory, a + 24) - Real(memory, b + 24)));
    flags = memory.Load32(out);
    memory.Store32(out, !(d24 < tolerance) ? (flags | 0x80) : (flags & 0xFFFFFF7F));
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

// animation_state_compare(r3 out flags, r4 a, r5 b) -> r3 as it came:
// __savegprlr_29 and the 112-byte frame recorded; 820DD230(out, a, b),
// then (each stored as decided, *out re-read): bit 0x20 = bit 0 of a +16
// ^ b +16; 0x40 = !(|a +20 - b +20| < 1e-4) (`bge`: NaN sets it); 0x80 the
// same for +24; then for i = 0, 1: 0x100 |= u16 a / b +28 + 4i or +30 +
// 4i differ; 0x200 |= reals +36 + 4i not equal (NaN sets it) (name
// unconfirmed).
H3_REPLACE_STORES(820DD0D0, animation_state_compare, {
    StoreOverlay memory(stores);
    return h3::native::objects::animation_calls::StateCompare(memory, ctx);
})

// animation_cached_values_set_source(r3 state, r4 source) -> r3 as it
// came: r4 == +0 -> nothing. Else wanted +64 loses the old source's
// definition mask (0 for none), +0 = r4, valid +60 &= ~0x8 & ~0x700,
// +64 = the remainder | the new source's mask, then 82300598(state,
// 3980) (tail call at our r1) (name unconfirmed).
H3_REPLACE_STORES(82300688, animation_cached_values_set_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t old = memory.Load32(state + 0);
    if (source == old)
        return ctx.r3.u32;
    uint32_t table = memory.Load32(kTagTable);
    uint32_t oldMask = 0;
    if (old != 0)
    {
        std::optional<uint32_t> mask = DefinitionMask(memory, table, old);
        if (!mask)
            return std::nullopt;
        oldMask = *mask;
    }
    uint32_t wanted = memory.Load32(state + 64);
    uint32_t valid = memory.Load32(state + 60);
    uint32_t kept = wanted & ~oldMask;
    memory.Store32(state + 0, source);
    memory.Store32(state + 64, kept);
    memory.Store32(state + 60, valid & 0xFFFFFFF7 & 0xFFFFF8FF);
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

// function_value_from_byte_quads(r3 record, r5 function id, r6 out) ->
// bool: LR, r30 / r31 at -24 / -16 and the 112-byte frame recorded. Ids
// 571 / 558 / 572 / 573 call 82377030(record, frame +80, frame +84) (its
// std r31 = r6 at frame -8 and byte spills recorded): 571 -> *out =
// single(single(a + b) x 0.5); 558 -> the larger (`bgt` a > b, else b);
// 572 -> a; 573 -> b. 1187 -> *out = the record's real +92. r3 = 1; any
// other id -> 0 (name unconfirmed).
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
    if (id != 571 && id != 558 && id != 572 && id != 573 && id != 1187)
        return 0u;
    uint32_t bits;
    if (id == 1187)
        bits = FloatRegisterBits(memory.Load32(record + 92));
    else
    {
        ByteQuadsAverage(memory, frame, ctx.r6.u64, record, frame + 80, frame + 84);
        double a = Real(memory, frame + 80), b = Real(memory, frame + 84);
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

// real_drive_to_target(r3 value, r4 parameters, f1 target, f3 seconds)
// -> bool: LR and the 96-byte frame recorded. value > target -> 820F11C8
// (value, parameters, -1.0, f3), then the value (re-read) still above it
// -> 0, else value = target, 1. value < target -> the same with 1.0 and
// `blt`. Otherwise (equal, NaN) 1 with nothing stored (name unconfirmed).
H3_REPLACE_STORES(820F1138, real_drive_to_target, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t value = ctx.r3.u32, parameters = ctx.r4.u32, sp = ctx.r1.u32;
    double target = ctx.f1.f64;
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    StoreOverlay memory(stores);
    memory.Store32(sp - 96, sp);
    double current = Real(memory, value);
    if (current > target)
    {
        DriveTowardLimit(memory, value, parameters, Real(memory, kRealMinusOne), ctx.f3.f64);
        if (Real(memory, value) > target)
            return 0u;
    }
    else
    {
        if (!(current < target))
            return 1u;
        DriveTowardLimit(memory, value, parameters, Real(memory, kRealOne), ctx.f3.f64);
        if (Real(memory, value) < target)
            return 0u;
    }
    memory.Store32(value, SingleBits(target));
    return 1u;
})

// 820DCDF0 as a function (objects/animation_state_calls.h; its native below).
std::optional<uint32_t> h3::native::objects::animation_calls::StateExport(StoreOverlay& memory, const PPCContext& ctx)
{
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kExportGuard = 0x827C88A4;    // lis -32131 (0x827D0000) - 30556
    constexpr uint32_t kExportScale = 0x827C8888;    // 0x827D0000 - 30584
    constexpr uint32_t kExportInitial = 0x82000A04;  // lis -32256 (0x82000000) + 2564: 2^-13
    uint32_t state = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    StoreRegister(memory, sp - 24, ctx.r30.u64);
    StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t zeroBits = FloatRegisterBits(memory.Load32(kRealZero));
    memory.Store32(out + 0, memory.Load32(state + 0));
    memory.Store32(out + 4, memory.Load32(state + 4));
    memory.Store16(out + 8, memory.Load16(state + 8));
    memory.Store16(out + 10, memory.Load16(state + 10));
    memory.Store8(out + 14, memory.Load8(state + 14));
    memory.Store16(out + 12, memory.Load16(state + 12));
    auto playing = [&]() {
        return memory.Load8(state + 17) != 0 && memory.Load32(state + 0) != 0xFFFFFFFF && memory.Load16(state + 10) < 0x8000;
    };
    memory.Store32(out + 20, playing() ? FloatRegisterBits(memory.Load32(state + 28)) : zeroBits);
    memory.Store32(out + 24, FloatRegisterBits(memory.Load32(state + 20)));
    memory.Store32(frame - 8, 0x820DCEA4);
    memory.Store32(frame - 96, frame);
    bool active = false;
    if (playing())
    {
        uint8_t flags = memory.Load8(state + 50);
        bool held = (memory.Load16(state + 12) & 1) != 0 && (flags & 1) == 0 && (flags & 4) == 0;
        active = !held;
    }
    uint32_t bits = memory.Load32(out + 16);
    memory.Store32(out + 16, active ? (bits | 1) : (bits & 0xFFFFFFFE));
    bool flagged = (memory.Load8(state + 50) & 0x20) != 0;
    bits = memory.Load32(out + 16);
    memory.Store32(out + 16, flagged ? (bits | 2) : (bits & 0xFFFFFFFD));
    uint32_t guard = memory.Load32(kExportGuard);
    memory.Store16(out + 28, memory.Load16(state + 32));
    memory.Store16(out + 30, memory.Load16(state + 34));
    double scale;
    if ((guard & 1) == 0)
    {
        scale = Real(memory, kExportInitial);
        memory.Store32(kExportScale, SingleBits(scale));
        memory.Store32(kExportGuard, guard | 1);
    }
    else
        scale = Real(memory, kExportScale);
    auto convert = [&](uint32_t from, uint32_t to) {
        int64_t value = int16_t(memory.Load16(state + from));
        memory.Store32(frame + 80, uint32_t(uint64_t(value) >> 32));
        memory.Store32(frame + 84, uint32_t(uint64_t(value)));
        memory.Store32(out + to, SingleBits(Single(Single(double(value)) * scale)));
    };
    convert(40, 36);
    memory.Store16(out + 32, memory.Load16(state + 36));
    memory.Store16(out + 34, memory.Load16(state + 38));
    convert(42, 40);
    return active ? 1u : 0u;
}

// animation_state_export(r3 state, r4 out) -> 820DCFC8's result (bit 0
// below; the original leaves it in r3): LR, r30 / r31 at -24 / -16 and the 112-byte frame recorded.
// out +0 / +4 = state +0 / +4, u16 +8 / +10, byte +14, u16 +12; playing =
// byte +17 set, +0 not NONE and u16 +10 below 0x8000; out +20 = playing ?
// real +28 : 0.0; out +24 = real +20. 820DCFC8 (inlined, its LR and frame
// recorded; 820DF848 inlined: playing, u16 +12 bit 0, byte +50 bits 0 / 2
// clear) -> out +16 bit 0 = playing && !820DF848; bit 1 = byte +50 bit
// 0x20 (out +16 re-read each time). u16 out +28 / +30 = +32 / +34; the
// scale 0x827C8888 set once to 2^-13 (0x82000A04; guard bit 0 of
// 0x827C88A4); out +36 = single(s16 +40 x scale) (std frame +80, fcfid,
// frsp); u16 out +32 / +34 = +36 / +38; out +40 = s16 +42 likewise (name
// unconfirmed).
H3_REPLACE_STORES(820DCDF0, animation_state_export, {
    StoreOverlay memory(stores);
    return h3::native::objects::animation_calls::StateExport(memory, ctx);
})

// animation_graph_search_next(r3 iterator, r4 / r5 / r6 key outs) -> the
// next third-level entry found, or 0: __savegprlr_24 and the 160-byte
// frame recorded, and per 820E8850 search (inlined) its std r31 (the
// iterator register) at frame -8. The iterator: +0 graph, +4 / +8 / +12
// keys, +16 state (bits 2 / 1 / 0: level 1 / 2 / 3 uses the wildcard key
// 200), +20 / +24 the level 1 / 2 entries. While state < 8 (unsigned)
// and nothing is found: level 1 (graph +92, 40-byte entries) searched by
// *r4 (= +4, or 200 unless +4 is 200: then no search) when +20 is 0
// (+24 = 0 with it); none -> state = (state + 4) & ~3, +24 = 0. Level 2
// (+20 +4, 28 bytes) by *r5 likewise when +24 is 0; none -> state =
// (state + 2) & ~1, +20 = 0 unless bit 1. Level 3 (+24 +4, 52 bytes) by
// *r6; state + 1, clearing +24 on a carry out of bit 0 and +20 when bit
// 1 is then clear (name unconfirmed).
namespace
{
    // 820E8850 (frameless, leaf): binary search of a table (s32 count at
    // +0, entries at +4; stride bytes, s32 key +0) for key; its std r31
    // (r31: the caller's register) at sp - 8 recorded. The entry or 0;
    // nullopt for a runaway search.
    std::optional<uint32_t> BinarySearch(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t table, int32_t key, uint32_t stride)
    {
        StoreRegister(memory, sp - 8, r31);
        uint32_t found = 0;
        int32_t low = 0, high = int32_t(memory.Load32(table) - 1);
        bool last = false;
        for (uint32_t steps = 0; !last && !(high < low); steps++)
        {
            if (steps >= 64)
                return std::nullopt;
            int32_t sum = int32_t(uint32_t(high) + uint32_t(low));
            uint32_t entries = memory.Load32(table + 4);
            last = uint32_t(high) - uint32_t(low) == 0;
            int32_t mid = sum >> 1;
            uint32_t entry = uint32_t(mid) * stride + entries;
            int32_t value = int32_t(memory.Load32(entry));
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

    // animation_graph_search_next's body (820E8A20) called with the stack
    // pointer sp, return address lr, the caller's r24 .. r31 (64 bits) at
    // the bl and the iterator register r3 (64 bits): what it stores (its
    // frame and the searches' std included), and r3.
    std::optional<uint32_t> GraphSearchNext(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t (&saved)[8],
        uint64_t iteratorRegister, uint32_t out0, uint32_t out1, uint32_t out2)
    {
        uint32_t iterator = uint32_t(iteratorRegister), frame = sp - 160;
        for (uint32_t i = 0; i < 8; i++)
            StoreRegister(memory, sp - 72 + 8 * i, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        const uint32_t outs[] = { out0, out1, out2 };
        // A level's key: bit set -> the wildcard 200 (no search when the
        // iterator's own key is 200 already), else the iterator's key; stored
        // to out. Returns false when no search runs.
        auto key = [&](uint32_t state, uint32_t bit, uint32_t keyAt, uint32_t out) {
            uint32_t own = memory.Load32(iterator + keyAt);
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
        for (uint32_t step = 0; result == 0; step++)
        {
            if (step >= 64)
                return std::nullopt;
            uint32_t state = memory.Load32(iterator + 16);
            if (state >= 8)
                break;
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
            if (first == 0)
            {
                memory.Store32(iterator + 24, 0);
                memory.Store32(iterator + 16, (state + 4) & 0xFFFFFFFC);
                continue;
            }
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
                uint32_t next = (state + 2) & 0xFFFFFFFE;
                memory.Store32(iterator + 16, next);
                if ((next & 2) == 0)
                    memory.Store32(iterator + 20, 0);
                continue;
            }
            if (key(state, 1, 12, outs[2]))
            {
                std::optional<uint32_t> found =
                    BinarySearch(memory, frame, iteratorRegister, second + 4, int32_t(memory.Load32(outs[2])), 52);
                if (!found)
                    return std::nullopt;
                result = *found;
            }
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

    // The graph lookups' shared shape (820E88E0 / 822FC4C8): __savegprlr_25
    // and the 192-byte frame; u16 out +0 / +2 = -1; key r6 NONE -> out.
    // Else the iterator at frame +96 (+0 r4, +4 r5, +8 r6, +12 r7, +16 ..
    // +24 = 0) with key outs at frame +84 / +88 / +92 (= -1), searched
    // (GraphSearchNext) while u16 out +2 is >= 0x8000 and an entry was
    // found: frame +80 = -1 (two sth), inner(entry) may set it, out +0 =
    // that word (the out halfwords recorded again at the end). The saved registers at each bl come from registers(entry).
    template <typename Inner, typename Registers>
    std::optional<uint32_t> GraphLookup(StoreOverlay& memory, const PPCContext& ctx, uint32_t firstLr, uint32_t nextLr,
        Registers registers, Inner inner)
    {
        uint32_t out = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 192;
        const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (uint32_t i = 0; i < 7; i++)
            StoreRegister(memory, sp - 64 + 8 * i, saved[i]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(frame, sp);
        memory.Store16(out + 0, 0xFFFF);
        memory.Store16(out + 2, 0xFFFF);
        if (ctx.r6.u32 == 0xFFFFFFFF)
            return out;
        uint32_t iterator = frame + 96;
        memory.Store32(frame + 84, 0xFFFFFFFF);
        memory.Store32(frame + 88, 0xFFFFFFFF);
        memory.Store32(frame + 92, 0xFFFFFFFF);
        memory.Store32(iterator + 0, ctx.r4.u32);
        memory.Store32(iterator + 4, ctx.r5.u32);
        memory.Store32(iterator + 16, 0);
        memory.Store32(iterator + 20, 0);
        memory.Store32(iterator + 24, 0);
        memory.Store32(iterator + 8, ctx.r6.u32);
        memory.Store32(iterator + 12, ctx.r7.u32);
        uint64_t iteratorRegister = uint64_t(frame) + 96;
        uint64_t first[8];
        registers(first, uint64_t(0), true);
        std::optional<uint32_t> entry =
            GraphSearchNext(memory, frame, firstLr, first, iteratorRegister, frame + 84, frame + 88, frame + 92);
        if (!entry)
            return std::nullopt;
        for (uint32_t steps = 0; memory.Load16(out + 2) >= 0x8000 && *entry != 0; steps++)
        {
            if (steps > 0x10000)
                return std::nullopt;
            memory.Store16(frame + 80, 0xFFFF);
            memory.Store16(frame + 82, 0xFFFF);
            if (!inner(frame, *entry))
                return std::nullopt;
            memory.Store32(out + 0, memory.Load32(frame + 80));
            if (memory.Load16(out + 2) >= 0x8000)
            {
                uint64_t next[8];
                registers(next, uint64_t(*entry), false);
                entry = GraphSearchNext(memory, frame, nextLr, next, iteratorRegister, frame + 84, frame + 88, frame + 92);
                if (!entry)
                    return std::nullopt;
            }
        }
        // Rule 10: the halfwords stored first are recorded again with what
        // the out +0 / frame +80 words left in them.
        memory.Store16(out + 0, memory.Load16(out + 0));
        memory.Store16(out + 2, memory.Load16(out + 2));
        memory.Store16(frame + 80, memory.Load16(frame + 80));
        memory.Store16(frame + 82, memory.Load16(frame + 82));
        return out;
    }
}

H3_REPLACE_STORES(820E8A20, animation_graph_search_next, {
    StoreOverlay memory(stores);
    const uint64_t saved[8] = { ctx.r24.u64, ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64,
        ctx.r31.u64 };
    return GraphSearchNext(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u64, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
})

// animation_graph_lookup_8(r3 u16 pair out, r4 graph, r5 / r6 / r7 keys,
// r8 key, r9 / r10 / stack +84 key outs) -> r3 (out): GraphLookup with
// GraphSearchNext at LR 0x820E895C / 0x820E89C4. Per entry: 820E8850
// (inlined, its std r31 = -1) by r8 in the entry +4 table (8-byte
// entries) -> frame +80 = its +4 word. Then r9 / r10 / the caller's
// stack word at +84 (each when not 0) = frame +84 / +88 / +92. Saved
// registers at the bl: r24, r25 = r10, r26 = r9, r27 = r8, r28 = r5, r29
// = r4 (then the last entry), r30 = r3, r31 = -1 (name unconfirmed).
H3_REPLACE_STORES(820E88E0, animation_graph_lookup_8, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    auto registers = [&](uint64_t (&saved)[8], uint64_t entry, bool first) {
        const uint64_t values[8] = { ctx.r24.u64, ctx.r10.u64, ctx.r9.u64, ctx.r8.u64, ctx.r5.u64, first ? ctx.r4.u64 : entry,
            ctx.r3.u64, 0xFFFFFFFFFFFFFFFFull };
        for (uint32_t i = 0; i < 8; i++)
            saved[i] = values[i];
    };
    auto inner = [&](uint32_t frame, uint32_t entry) {
        std::optional<uint32_t> found = BinarySearch(memory, frame, 0xFFFFFFFFFFFFFFFFull, entry + 4, int32_t(ctx.r8.u32), 8);
        if (!found)
            return false;
        if (*found != 0)
            memory.Store32(frame + 80, memory.Load32(*found + 4));
        return true;
    };
    std::optional<uint32_t> out = GraphLookup(memory, ctx, 0x820E895C, 0x820E89C4, registers, inner);
    if (!out || ctx.r6.u32 == 0xFFFFFFFF)
        return out;
    uint32_t frame = sp - 192;
    if (ctx.r9.u32 != 0)
        memory.Store32(ctx.r9.u32, memory.Load32(frame + 84));
    if (ctx.r10.u32 != 0)
        memory.Store32(ctx.r10.u32, memory.Load32(frame + 88));
    uint32_t third = memory.Load32(sp + 84);
    if (third != 0)
        memory.Store32(third, memory.Load32(frame + 92));
    return out;
})

// animation_graph_lookup_16(r3 u16 pair out, r4 graph, r5 / r6 / r7
// keys, r8 key, r9 / r10 indices, stack +84 / +92 / +100 key outs) -> r3
// (out): GraphLookup with GraphSearchNext at LR 0x822FC544 / 0x822FC5F0.
// Per entry: 820E8850 (inlined, its std r31 = the entry) by r8 in the
// entry +28 table (16-byte entries); found, 0 <= r9 < its +4 and 0 <= r10
// < the +8 row r9 (12 bytes) +0 count -> frame +80 = the row's +4 words
// [r10]. Then the caller's stack words at +84 / +92 / +100 (each when not
// 0) = frame +84 / +88 / +92. Saved registers at the bl: r24, r25 = r8,
// r26 = r3, r27 = r9, r28 = r10, r29 = -1, r30 = r5, r31 = r4 (then the
// last entry) (name unconfirmed).
H3_REPLACE_STORES(822FC4C8, animation_graph_lookup_16, {
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32;
    auto registers = [&](uint64_t (&saved)[8], uint64_t entry, bool first) {
        const uint64_t values[8] = { ctx.r24.u64, ctx.r8.u64, ctx.r3.u64, ctx.r9.u64, ctx.r10.u64, 0xFFFFFFFFFFFFFFFFull,
            ctx.r5.u64, first ? ctx.r4.u64 : entry };
        for (uint32_t i = 0; i < 8; i++)
            saved[i] = values[i];
    };
    int32_t row = int32_t(ctx.r9.u32), column = int32_t(ctx.r10.u32);
    auto inner = [&](uint32_t frame, uint32_t entry) {
        std::optional<uint32_t> found = BinarySearch(memory, frame, entry, entry + 28, int32_t(ctx.r8.u32), 16);
        if (!found)
            return false;
        if (*found == 0 || row < 0 || row >= int32_t(memory.Load32(*found + 4)))
            return true;
        uint32_t rowAt = memory.Load32(*found + 8) + uint32_t(row) * 12;
        if (column < 0 || column >= int32_t(memory.Load32(rowAt)))
            return true;
        memory.Store32(frame + 80, memory.Load32(memory.Load32(rowAt + 4) + uint32_t(column) * 4));
        return true;
    };
    std::optional<uint32_t> out = GraphLookup(memory, ctx, 0x822FC544, 0x822FC5F0, registers, inner);
    if (!out || ctx.r6.u32 == 0xFFFFFFFF)
        return out;
    uint32_t frame = sp - 192;
    for (uint32_t i = 0; i < 3; i++)
    {
        uint32_t target = memory.Load32(sp + 84 + 8 * i);
        if (target != 0)
            memory.Store32(target, memory.Load32(frame + 84 + 4 * i));
    }
    return out;
})
