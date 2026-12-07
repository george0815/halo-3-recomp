// Sound state writers (docs/ROADMAP.md 6.4 simulation, sound): a TLS 244
// slot table write, a looping sound chain iterator, a random value in a
// range (advances the seed it is given) and a pair of s16 values scaled
// into 16-bit ranges, decompiled as H3_REPLACE_STORES(_FLOAT) (replace.h).
// None of them calls anything. Float natives decline when the host is in
// flush mode (ppc::FlushModeOn). Known stack writes (red-zone spills of
// fcfid inputs and fctiwz results) are recorded. Names are guesses ("name
// unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    // lis -32108 (0x82940000) - 8720: a global whose byte +2 disables
    // 821F13C0's write (0 in the image).
    constexpr uint32_t kSlotWriteGate = 0x8293DDF0;
    constexpr uint32_t kTlsSlotTable = 244;  // +12 descriptor (+60 shift, +112 -> +68 24-byte entries), +16 base
    // lis -32131 (0x827D0000) + 7948: the looping sound data array pointer
    // (192-byte elements, +116 the next in a chain).
    constexpr uint32_t kLoopingSounds = 0x827D1F0C;
    constexpr uint32_t kDataOffset = 68;

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0. lis -32256
    // (0x82000000) + 2868: 1 / 65535.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kHalfwordScale = 0x82000B34;
    // lis -32256 (0x82000000) + 3232 / 4232 / 3216 / 3248: doubles 0.0,
    // 32767.0, 32768.0, -32768.0.
    constexpr uint32_t kDoubleZero = 0x82000CA0;
    constexpr uint32_t kDoublePositiveRange = 0x82001088;
    constexpr uint32_t kDoubleNegativeBias = 0x82000C90;
    constexpr uint32_t kDoubleNegativeRange = 0x82000CB0;

    // slw: a shift count with bit 0x20 set gives 0.
    uint32_t Slw(uint32_t value, uint32_t shift) { return (shift & 0x20) ? 0u : value << (shift & 0x1F); }
}

// sound_slot_table_set(r4 index, r5 value) -> r3 as it came: r4 NONE or
// the gate byte 0x8293DDF2 set -> nothing; else with TLS 244's +12
// descriptor d and +16 base: (word +8 of d +112's +68 table entry index
// (24 bytes) << d +60) + base, its +8 = r5 (name unconfirmed).
H3_REPLACE_STORES(821F13C0, sound_slot_table_set, {
    uint32_t index = ctx.r4.u32;
    if (index == objects::kNone)
        return ctx.r3.u32;
    if (objects::Load8(kSlotWriteGate + 2) != 0)
        return ctx.r3.u32;
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t descriptor = objects::Load32(table + 12);
    uint32_t base = objects::Load32(table + 16);
    uint32_t entries = objects::Load32(objects::Load32(descriptor + 112) + 68);
    uint32_t shift = objects::Load32(descriptor + 60);
    uint32_t offset = objects::Load32(entries + (index & 0xFFFF) * 24 + 8);
    stores.Store32(Slw(offset, shift) + base + 8, ctx.r5.u32);
    return ctx.r3.u32;
})

// looping_sound_chain_next(r3 iterator: +0 stop handle, +4 current, +8
// steps) -> r3: with +8 above 0 and +4 not NONE, +4 = the looping sound's
// +116 next, NONE when that is the stop handle; +8 += 1 always (the count
// read on entry); r3 = 1 while +4 is not NONE (name unconfirmed).
H3_REPLACE_STORES(821F7DF8, looping_sound_chain_next, {
    uint32_t it = ctx.r3.u32;
    StoreOverlay memory(stores);
    int32_t steps = int32_t(memory.Load32(it + 8));
    uint32_t current = memory.Load32(it + 4);
    if (steps > 0 && current != objects::kNone)
    {
        uint32_t stop = memory.Load32(it + 0);
        uint32_t data = memory.Load32(memory.Load32(kLoopingSounds) + kDataOffset);
        uint32_t next = memory.Load32(data + (current & 0xFFFF) * 192 + 116);
        memory.Store32(it + 4, next);
        if (next == stop)
            memory.Store32(it + 4, objects::kNone);
    }
    current = memory.Load32(it + 4);
    memory.Store32(it + 8, uint32_t(steps + 1));
    return current != objects::kNone ? 1u : 0u;
})

// seeded_random_real_in_range(r3 seed, r7 s32 low, r8 s32 count) -> f1: count 0
// -> 0.0 (seed untouched). Else seed = seed x 0x19660D + 0x3C6EF35F, f1 =
// single(single(seed >> 16) x (1 / 65535) + low) x single(1.0 / count))
// (fmadds then fmuls, each rounded). The fcfid inputs go through -8 /
// -16(r1) (count, low, then seed >> 16): recorded (name unconfirmed).
H3_REPLACE_STORES_FLOAT(821F6E10, seeded_random_real_in_range, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    if (ctx.r8.u32 == 0)
        return objects::LoadFloat(kRealZero);
    uint32_t seedAddress = ctx.r3.u32, sp = ctx.r1.u32;
    int64_t count = int32_t(ctx.r8.u32);
    int64_t low = int32_t(ctx.r7.u32);
    if (run == Run::Check && seedAddress >= 0x10000)
        stores.Watch(seedAddress, 4);
    stores.Store64(sp - 8, uint64_t(count));
    uint32_t seed = objects::Load32(seedAddress) * 0x19660Du + 0x3C6EF35Fu;
    stores.Store64(sp - 16, uint64_t(low));
    uint64_t random = seed >> 16;
    stores.Store32(seedAddress, seed);
    double f12 = Single(double(count));
    stores.Store64(sp - 16, random);
    double f11 = Single(double(low));
    double f13 = Single(double(objects::LoadFloat(kRealOne)) / f12);
    f12 = Single(double(int64_t(random)));
    double f0 = Single(f12 * double(objects::LoadFloat(kHalfwordScale)) + f11);
    return float(f0 * f13);
})

// sound_scale_short_pair(r3 byte mode, r4 out, r5 s16 a, r6 s16 b) -> r3
// as it came: center c = 7849 when the byte is set, else 8689; each value
// v (double math): above c -> (v - c) x 32767 / (32767 - c); below -c ->
// ((v + c) x -32768) / (c - 32768); else 0.0; out u16 +0 / +2 = the low
// halves of fctiwz. Spills (std of a, c, fctiwz at -16; std of b, fctiwz
// at -8) recorded (name unconfirmed).
H3_REPLACE_STORES(821F5F50, sound_scale_short_pair, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, out = ctx.r4.u32;
    int64_t a = int16_t(uint16_t(ctx.r5.u32));
    int64_t b = int16_t(uint16_t(ctx.r6.u32));
    int64_t center = int16_t(uint16_t((ctx.r3.u32 & 0xFF) != 0 ? 8689 - 840 : 8689));
    stores.Store64(sp - 16, uint64_t(a));
    double f8 = ppc::LoadDouble(kDoubleZero);
    stores.Store64(sp - 16, uint64_t(center));
    double f11 = ppc::LoadDouble(kDoublePositiveRange);
    double f0 = double(center);
    double f9 = ppc::LoadDouble(kDoubleNegativeBias);
    double f10 = ppc::LoadDouble(kDoubleNegativeRange);
    auto scale = [&](double v) {
        double result = f8;
        if (v > f0)
            result = ((v - f0) * f11) / (f11 - f0);
        if (v < ppc::Neg(f0))
            result = ((v + f0) * f10) / (f0 - f9);
        return result;
    };
    int32_t first = ppc::Fctiwz(scale(double(a)));
    stores.Store64(sp - 16, uint64_t(int64_t(first)));
    stores.Store64(sp - 8, uint64_t(b));
    stores.Store16(out + 0, uint16_t(uint32_t(first)));
    int32_t second = ppc::Fctiwz(scale(double(b)));
    stores.Store64(sp - 8, uint64_t(int64_t(second)));
    stores.Store16(out + 2, uint16_t(uint32_t(second)));
    return ctx.r3.u32;
})
