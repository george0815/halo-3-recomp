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

#include <cmath>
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

// sound_slot_table_mark(r4 index) -> r3 as it came: r4 NONE or the gate
// byte 0x8293DDF2 set -> nothing; else with TLS 244's +12 descriptor d,
// +16 base and +0 stamp: the slot (word +8 of d +112's +68 entry index,
// 24 bytes, << d +60, + base) +4 = the stamp; then (d re-read) the entry
// +20 = d +68 (name unconfirmed).
H3_REPLACE_STORES(8218AEB8, sound_slot_table_mark, {
    uint32_t index = ctx.r4.u32;
    if (index == objects::kNone)
        return ctx.r3.u32;
    if (objects::Load8(kSlotWriteGate + 2) != 0)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t offset = (index & 0xFFFF) * 24;
    uint32_t descriptor = memory.Load32(table + 12);
    uint32_t base = memory.Load32(table + 16);
    uint32_t stamp = memory.Load32(table + 0);
    uint32_t entries = memory.Load32(memory.Load32(descriptor + 112) + 68);
    uint32_t shift = memory.Load32(descriptor + 60);
    uint32_t slot = Slw(memory.Load32(entries + offset + 8), shift) + base;
    memory.Store32(slot + 4, stamp);
    descriptor = memory.Load32(table + 12);
    uint32_t value = memory.Load32(descriptor + 68);
    entries = memory.Load32(memory.Load32(descriptor + 112) + 68);
    memory.Store32(entries + offset + 20, value);
    return ctx.r3.u32;
})

// sound_slot_marked_recently(r3 index) -> 1 when TLS 244's +0 stamp minus
// the slot's +4 stamp (the slot as 8218AEB8 finds it) is at most 1
// (signed), else 0 (name unconfirmed).
H3_REPLACE_INT(821F1960, sound_slot_marked_recently, {
    uint32_t table = objects::TlsSlot(ctx, kTlsSlotTable);
    uint32_t descriptor = objects::Load32(table + 12);
    uint32_t base = objects::Load32(table + 16);
    uint32_t stamp = objects::Load32(table + 0);
    uint32_t entries = objects::Load32(objects::Load32(descriptor + 112) + 68);
    uint32_t shift = objects::Load32(descriptor + 60);
    uint32_t slot = Slw(objects::Load32(entries + (ctx.r3.u32 & 0xFFFF) * 24 + 8), shift) + base;
    int32_t age = int32_t(stamp - objects::Load32(slot + 4));
    return age > 1 ? 0u : 1u;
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

// sound_permutation_pick_random(r3 sound (u16 +6 first entry), r4 s16
// offset, r5 s16 previous, r6 used mask, r7 seed, r8 out "all played"
// byte or null, r9 byte weighted) -> the permutation index (the last
// pick's low half). Sound gestalt (0x827E3640: +0 the gestalt, byte +4
// a format flag) +64 12-byte entries; count = entry +8 bits 26..31 (flag
// set) or 20..25. *r8 = 0. Loop: seed (*r7) x 0x19660D + 0x3C6EF35F,
// pick = ((seed >> 16) x count) >> 16 (16 bits); every bit of the
// mask's low count set -> mask = 0, then 1 << previous when count > 1
// and previous isn't -1, previous = -1; a pick already in the mask picks
// again (no attempt counted); else mask |= 1 << pick, *r8 = 1 when the
// low count bits are all set. Weight = the u16 at gestalt +76 + 16 (the
// entry's sign-extended low 20 bits + pick) +2, x 1/65535 (std at -128);
// r9 and weight not below 0.5 (`blt`) -> 1 - weight; a second seed step
// r (std at -120): weight > r x 1/65535 (`ble`: NaN stops) -> another
// attempt, up to 2 x count (`bne`). slw as recompiled (bit 0x20 -> 0).
// __savegprlr_20 (red zone) recorded; loops past 0x10000 steps decline
// (name unconfirmed).
H3_REPLACE_STORES(820FA4F8, sound_permutation_pick_random, {
    // lis -32130 + 13888 = 0x827E3640 (the sound gestalt pointer, byte +4
    // a format flag); lis -32254 + 8700 + 3012 = 0x82022DC0 (0.5).
    constexpr uint32_t kGestalt = 0x827E3640;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32, used = ctx.r6.u32, seedAt = ctx.r7.u32, played = ctx.r8.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r20, &ctx.r21, &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29,
        &ctx.r30, &ctx.r31 };
    for (int n = 20; n <= 31; n++)
    {
        uint64_t value = saved[n - 20]->u64;
        memory.Store32(sp - 8 * uint32_t(33 - n), uint32_t(value >> 32));
        memory.Store32(sp - 8 * uint32_t(33 - n) + 4, uint32_t(value));
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    auto slw = [](uint32_t value, uint32_t shift) { return (shift & 0x20) ? 0u : value << (shift & 0x1F); };
    auto std64 = [&](uint32_t address, uint64_t value) {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    };
    uint8_t format = memory.Load8(kGestalt + 4);
    uint32_t gestalt = memory.Load32(kGestalt + 0);
    int32_t first = int16_t(memory.Load16(ctx.r3.u32 + 6));
    uint32_t entry = uint32_t(first + int32_t(int16_t(ctx.r4.u16))) * 12 + memory.Load32(gestalt + 64);
    auto countOf = [&] {
        uint32_t word = memory.Load32(entry + 8);
        return format != 0 ? (word >> 26) & 0x3F : (word >> 20) & 0x3F;
    };
    uint32_t count = countOf();
    if (played != 0)
        memory.Store8(played, 0);
    double half = double(objects::LoadFloat(kRealHalf)), one = double(objects::LoadFloat(0x820221FC));
    double scale = double(objects::LoadFloat(kHalfwordScale));
    int32_t attempts = 0, limit = int32_t(count << 1);
    int32_t extended = int16_t(uint16_t(count));
    uint32_t previous = ctx.r5.u32;
    uint32_t pick = 0;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        uint32_t scaled = (seed >> 16) * uint32_t(extended);
        memory.Store32(seedAt, seed);
        pick = (scaled >> 16) & 0xFFFF;
        uint32_t bits = countOf();
        if (((slw(1, bits) - 1) & ~memory.Load32(used)) == 0)
        {
            memory.Store32(used, 0);
            int32_t last = int16_t(uint16_t(previous));
            if (int32_t(bits) > 1 && last != -1)
                memory.Store32(used, slw(1, uint32_t(last)));
            previous = 0xFFFFFFFF;
        }
        int32_t index = int16_t(uint16_t(pick));
        uint32_t mask = memory.Load32(used);
        uint32_t bit = slw(1, uint32_t(index));
        if ((bit & mask) != 0)
            continue;
        mask |= bit;
        memory.Store32(used, mask);
        if (played != 0 && ((slw(1, count) - 1) & ~mask) == 0)
            memory.Store8(played, 1);
        uint32_t word = memory.Load32(entry + 8);
        int32_t base = int32_t(word << 12) >> 12;
        uint32_t weightAt = (uint32_t(base + index) << 4) + memory.Load32(gestalt + 76);
        int64_t weightValue = int64_t(memory.Load16(weightAt + 2));
        std64(sp - 128, uint64_t(weightValue));
        double weight = Single(Single(double(weightValue)) * scale);
        if ((ctx.r9.u32 & 0xFF) != 0 && !(weight < half))
            weight = Single(one - weight);
        uint32_t next = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        uint32_t random = next >> 16;
        memory.Store32(seedAt, next);
        std64(sp - 120, uint64_t(random));
        double r = Single(Single(double(random)) * scale);
        if (!(weight > r))
            break;
        attempts++;
        if (attempts == limit)
            break;
    }
    return pick;
})

// sound_source_from_sound(r3 sound handle, r5 location (12 bytes, +12
// flags), r6 source) -> 1 when filled, 0 without a live sound: the sound
// (0x827E3650's array, salt-checked) missing or its byte +94 == 2 with
// location +12 bit 4 -> u16 source +0 |= 0xC000, 0. A live sound: byte
// +19's high nibble set -> source +40 .. = sound +56 .. (3 words), +24 ..
// = +40 .. (4 words), u16 +52 / +54 = +68 / +70, then u16 +0 bits 2 .. 6
// = sound u16 +16 bits 2 .. 6 one at a time with +60 / +64 = +76 / +80
// (lfs / stfs), u16 +68 / +70 = +84 / +86 and +72 = +88 between them;
// clear -> +24 .. = 0x8203AAA8 (4 words), +40 .. = 0x8203AA90 (3). Then
// source +12 .. +20 = the location's words, + sound +28 .. +36 (fadds)
// when both byte +3 (source) and +19 (sound) high nibbles are 1; location
// +12 bit 3 -> source +4 = sound +20. std r31 at -8 recorded (name
// unconfirmed).
H3_REPLACE_STORES(821F8F90, sound_source_from_sound, {
    // lis -32130 + 13904 = 0x827E3650 (the sounds array pointer); lis
    // -32252 - 21848 = 0x8203AAA8, - 24 = 0x8203AA90 (zero / identity
    // defaults).
    constexpr uint32_t kSounds = 0x827E3650;
    constexpr uint32_t kDefault24 = 0x8203AAA8;
    constexpr uint32_t kDefault40 = 0x8203AA90;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, location = ctx.r5.u32, source = ctx.r6.u32;
    StoreOverlay memory(stores);
    memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(ctx.r1.u32 - 4, uint32_t(ctx.r31.u64));
    uint32_t sound = 0;
    if (handle != 0xFFFFFFFF)
    {
        uint32_t array = memory.Load32(kSounds);
        int32_t index = int32_t(handle & 0xFFFF);
        if (index < int32_t(memory.Load32(array + 56)))
        {
            uint32_t element = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + 68);
            int32_t salt = int16_t(memory.Load16(element));
            if (salt != 0 && salt == (int32_t(handle) >> 16))
                sound = element;
        }
    }
    if (sound == 0 || memory.Load8(sound + 94) == 2)
    {
        if ((memory.Load32(location + 12) & 0x10) != 0)
        {
            memory.Store16(source + 0, uint16_t(memory.Load16(source + 0) | 0xC000));
            return 0u;
        }
    }
    if (sound == 0)
        return 0u;
    auto copyWords = [&](uint32_t to, uint32_t from, uint32_t count) {
        for (uint32_t i = 0; i < count; i++)
            memory.Store32(to + 4 * i, memory.Load32(from + 4 * i));
    };
    auto flag = [&](uint32_t bit, uint32_t mask) {
        uint32_t flags = memory.Load16(source + 0);
        flags = ((memory.Load16(sound + 16) >> bit) & 1) != 0 ? (flags | mask) : (flags & ~mask & 0xFFFF);
        memory.Store16(source + 0, uint16_t(flags));
    };
    if ((memory.Load8(sound + 19) & 0xF0) != 0)
    {
        copyWords(source + 40, sound + 56, 3);
        copyWords(source + 24, sound + 40, 4);
        memory.Store16(source + 52, memory.Load16(sound + 68));
        memory.Store16(source + 54, memory.Load16(sound + 70));
        flag(2, 4);
        memory.Store32(source + 60, objects::FloatRegisterBits(memory.Load32(sound + 76)));
        flag(3, 8);
        memory.Store32(source + 64, objects::FloatRegisterBits(memory.Load32(sound + 80)));
        flag(4, 16);
        memory.Store16(source + 68, memory.Load16(sound + 84));
        flag(5, 32);
        memory.Store16(source + 70, memory.Load16(sound + 86));
        flag(6, 64);
        memory.Store32(source + 72, memory.Load32(sound + 88));
    }
    else
    {
        copyWords(source + 24, kDefault24, 4);
        copyWords(source + 40, kDefault40, 3);
    }
    copyWords(source + 12, location, 3);
    if ((memory.Load8(source + 3) & 0xF0) == 16 && (memory.Load8(sound + 19) & 0xF0) == 16)
    {
        for (uint32_t o = 0; o < 12; o += 4)
        {
            double a = double(memory.LoadFloat(sound + 28 + o)), b = double(memory.LoadFloat(source + 12 + o));
            double sum = Single(a + b);
            if (std::isnan(sum) && std::isnan(a) == std::isnan(b))
                return std::nullopt;
            memory.Store32(source + 12 + o, objects::SingleBits(sum));
        }
    }
    if ((memory.Load32(location + 12) & 8) != 0)
        memory.Store32(source + 4, objects::FloatRegisterBits(memory.Load32(sound + 20)));
    return 1u;
})
