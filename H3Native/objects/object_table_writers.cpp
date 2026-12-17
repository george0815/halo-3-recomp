// Object-range table writers (docs/ROADMAP.md 6.4 objects; addresses
// 820B-824F): a keyframe value copy by track kind, the nearest circle hit
// along a direction, a definition's per-bit pair fill (popcount-indexed
// block), per-kind state slot resets through the 300-byte table at
// 0x8279D458 (and a caller resetting three more first, over SlotsReset),
// a timed flag sweep, a root-slot flag inheritance and a recent-entry
// position read, decompiled as H3_REPLACE_STORES (replace.h). Calls are
// inlined: 82348518 inlines object_state_bytes_set 82362B50
// (StateBytesSet, its std r31 below 82348518's frame), 823483B0 the
// frameless 82362810 (SlotsReset), 8232F468 / 824FB688 the frameless
// leaves 8210DF38 / 824FAD58. 820B0858 saves r28-r31 and LR with
// __savegprlr_28: recorded, as are the other originals' std saves,
// frames and red-zone conversions. Float natives with arithmetic or
// float compares decline when the host is in flush mode
// (ppc::FlushModeOn); none can meet two NaN operands in one operation.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kObjectHeaderBytes = 16;
    constexpr uint32_t kTls380Bytes = 2380;  // TLS 380's elements (8236B100)
    constexpr uint32_t kTimedFlagEntries = 64;  // 8236B100: 36-byte entries from +18

    // lis -32254 (0x82020000) + 9500 = 0x8202251C (0.0); - 3720 from it:
    // 0x82021694 (3.4028235e38). lis -32252
    // (0x82040000) - 21872 = 0x8203AA90 (0, 0, 0). lis -32253 (0x82030000)
    // - 24156 = 0x8202A1A4 (4.0), + 15296 = 0x82033BC0 (0.25).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealMax = 0x82021694;
    constexpr uint32_t kZeroVector = 0x8203AA90;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    // lis -32131 (0x827D0000) - 244 = 0x827CFF0C: the tag table (8-byte
    // entries, +4 the definition). lis -32134 (0x827A0000) - 11176 =
    // 0x8279D458: three 300-byte kind entries; - 10276 = 0x8279D7DC (its
    // u16 +2 is the reset value). lis -32140 (0x82740000) - 8716 =
    // 0x8273DDF4: the slot index words (+0 / +4 / +12).
    constexpr uint32_t kTagTable = 0x827CFF0C;
    constexpr uint32_t kKindTable = 0x8279D458;
    constexpr uint32_t kKindEntryBytes = 300;
    constexpr uint32_t kResetValue = 0x8279D7DC;
    constexpr uint32_t kSlotIndexes = 0x8273DDF4;

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Tls(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot) { return memory.Load32(memory.Load32(ctx.r13.u32) + slot); }
    // The object of a handle: TLS 168's data (+68) + 16 (index & 0xFFFF),
    // +12.
    uint32_t Object(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        return memory.Load32(memory.Load32(Tls(memory, ctx, tls::kObjects) + kDataOffset) + (handle & 0xFFFF) * kObjectHeaderBytes + 12);
    }
    uint32_t Definition(const StoreOverlay& memory, uint32_t table, uint32_t index)
    {
        return memory.Load32(table + (index & 0xFFFF) * 8 + 4);
    }

    // __savegprlr_N: rN .. r31 at -8 x (33 - N) .. -16 from the caller's
    // r1, LR (r12) at -8.
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // The kind entry (+116, unsigned; above 2: address 0, as the original
    // reads it) of 82362810 / 82362B50.
    uint32_t KindEntry(const StoreOverlay& memory, uint32_t owner)
    {
        uint32_t kind = memory.Load32(owner + 116);
        return kind > 2 ? 0 : kKindTable + kind * kKindEntryBytes;
    }

    // A halfword recorded as its two bytes (high first): the same memory
    // afterwards, and the check (GuestStores::Match, which treats only a
    // later store of the same address and size as overwriting) then sees
    // slots that overlap at odd offsets byte by byte.
    void StoreHalfBytes(StoreOverlay& memory, uint32_t address, uint16_t value)
    {
        memory.Store8(address + 0, uint8_t(value >> 8));
        memory.Store8(address + 1, uint8_t(value));
    }

    // A slot reset (82362810): u16 +2 = u16 +0, +4 / +6 = 0, byte +9 = 0
    // then 1, u16 +0 = the reset value (0x8279D7DE, read each time). The
    // four slots' offsets come from game state and can overlap.
    void SlotReset(StoreOverlay& memory, uint32_t slot)
    {
        StoreHalfBytes(memory, slot + 2, memory.Load16(slot + 0));
        StoreHalfBytes(memory, slot + 4, 0);
        StoreHalfBytes(memory, slot + 6, 0);
        memory.Store8(slot + 9, 0);
        memory.Store8(slot + 9, 1);
        StoreHalfBytes(memory, slot + 0, memory.Load16(kResetValue + 2));
    }
}

// keyframe_value_get(r3 track, r4 index (s16), r5 out vector, r6 out
// real) -> r3: *r6 = 0.0 (0x8202251C), *r5 = (0, 0, 0) (0x8203AA90). Track
// byte +9 is the kind: 3 -> 16-byte keys (three reals to r5, the fourth to
// r6), 2 -> 12 (two to r5, the third to r6), 1 -> 8 (two to r5); key =
// track +0 + header (+4) +12 + s16 +6 + s8 +1 + s8 +0 + stride x index.
// Returns what the original leaves in r3: kind 3 the header's byte +0,
// kind 2 its byte +1, else the track. std r31 at -8 recorded (name
// unconfirmed).
H3_REPLACE_STORES(820E22A8, keyframe_value_get, {
    uint32_t track = ctx.r3.u32, value = ctx.r5.u32, extra = ctx.r6.u32;
    uint32_t index = uint32_t(int32_t(int16_t(ctx.r4.u32)));
    stores.Store64(ctx.r1.u32 - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    memory.Store32(extra, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(value + o, memory.Load32(kZeroVector + o));
    uint8_t kind = memory.Load8(track + 9);
    if (kind < 1 || kind > 3)
        return track;
    uint32_t header = memory.Load32(track + 4);
    uint32_t stride = kind == 3 ? 16 : kind == 2 ? 12 : 8;
    uint32_t key = index * stride + uint32_t(int32_t(int16_t(memory.Load16(header + 6))));
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 1))));
    key += memory.Load32(header + 12);
    key += uint32_t(int32_t(int8_t(memory.Load8(header + 0))));
    key += memory.Load32(track + 0);
    uint32_t result = kind == 3 ? memory.Load8(header + 0) : kind == 2 ? memory.Load8(header + 1) : track;
    uint32_t toValue = kind == 3 ? 3 : 2;
    for (uint32_t i = 0; i < toValue; i++)
        memory.Store32(value + 4 * i, objects::FloatRegisterBits(memory.Load32(key + 4 * i)));
    if (kind != 1)
        memory.Store32(extra, objects::FloatRegisterBits(memory.Load32(key + 4 * toValue)));
    return result;
})

// circle_nearest_hit(r3 circles, r4 skip index (s16), r5 point, r6
// direction, r9 flag byte, r10 out, f1 extra radius, f2 starting distance)
// -> r3 = out u16 +4 != NONE. *out = f2, u16 +4 / +6 = NONE. Circles: s16
// +2 count, 20-byte entries from +12 (u16 +0 bit 0 skips them when the
// flag is set; +8 / +12 center, +16 radius, u16 +2 the result id). d =
// center - point, dot = single(u.x d.x) then single(u.y d.y + dot); only
// dot > 0.0 (`ble`: NaN skips): s = d.x^2 + d.y^2 (f8), c = -(r^2 - s);
// c > 0.0 -> disc = dot^2 - c, disc < 0.0 (`blt`) no hit, else t = dot -
// single(sqrt(disc)); c not above 0.0 -> t = 0.0. A hit replaces the out
// when *out > t, or *out == t and s < the last pick's s (FLT_MAX at
// 0x82021694 first): *out = t, u16 +4 = i, +6 = id. std r30 / r31 at -16
// / -8 recorded (name unconfirmed).
H3_REPLACE_STORES(820C99D8, circle_nearest_hit, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t circles = ctx.r3.u32, point = ctx.r5.u32, direction = ctx.r6.u32, out = ctx.r10.u32, sp = ctx.r1.u32;
    int32_t skip = int32_t(int16_t(ctx.r4.u32));
    bool flag = uint8_t(ctx.r9.u32) != 0;
    double extra = ctx.f1.f64;
    stores.Store64(sp - 16, ctx.r30.u64);
    stores.Store64(sp - 8, ctx.r31.u64);
    StoreOverlay memory(stores);
    int32_t count = int32_t(int16_t(memory.Load16(circles + 2)));
    memory.Store32(out + 0, SingleBits(ctx.f2.f64));
    memory.Store16(out + 4, 0xFFFF);
    memory.Store16(out + 6, 0xFFFF);
    double picked = Real(memory, kRealMax);
    double zero = Real(memory, kRealZero);
    for (int32_t i = 0; i < count; i++)
    {
        if (i == skip)
            continue;
        uint32_t entry = circles + 20 * uint32_t(i) + 12;
        if (flag && (memory.Load16(entry + 0) & 1) != 0)
            continue;
        double dx = Single(Real(memory, entry + 8) - Real(memory, point + 0));
        double dy = Single(Real(memory, entry + 12) - Real(memory, point + 4));
        double radius = Single(Real(memory, entry + 16) + extra);
        double dot = Single(Real(memory, direction + 0) * dx);
        dot = Single(Real(memory, direction + 4) * dy + dot);
        if (!(dot > zero))
            continue;
        double squared = Single(dx * dx + Single(dy * dy));
        double c = Single(-(radius * radius - squared));
        double t = zero;
        if (c > zero)
        {
            double disc = Single(dot * dot - c);
            if (disc < zero)
                continue;
            t = Single(dot - Single(std::sqrt(disc)));
        }
        double best = Real(memory, out + 0);
        if (best > t || (best == t && squared < picked))
        {
            uint16_t id = memory.Load16(entry + 2);
            memory.Store32(out + 0, SingleBits(t));
            picked = squared;
            memory.Store16(out + 4, uint16_t(i));
            memory.Store16(out + 6, id);
        }
    }
    return int32_t(int16_t(memory.Load16(out + 4))) + 1 != 0 ? 1u : 0u;
})

// definition_bit_pairs_fill(r3 tag index, r4 out, r5 element, r6 (high
// byte: bit count - 1, s8; low byte: row), r7 flag byte) -> r3 = the row
// pointer. Definition = tag table (0x827CFF0C) entry +4; element = its +88
// + 36 r5. mask = slw(1, s8 + 1) - 1 (recompiled slw: bit 0x20 -> 0);
// block = (definition +64 + 44 element +4) +24 + 84 (popcount(mask &
// element +12) - 1), + 12 with the flag; row = block +4 + 12 x low byte.
// For bits i = 0..15 of element +12 (reread): out[i] = (row +4) + 12 j
// +4 (j counts the set bits so far), out[16 + i] = the definition of tag (definition +24 + 108 i +12)'s
// +180; clear bits store 0 to both. sth r6 at +46 of the caller's frame
// and __savegprlr_28: recorded (name unconfirmed).
H3_REPLACE_STORES(820B0858, definition_bit_pairs_fill, {
    uint32_t out = ctx.r4.u32, element = ctx.r5.u32, packed = ctx.r6.u32;
    bool flag = uint8_t(ctx.r7.u32) != 0;
    SaveGprLr(stores, ctx, 28);
    stores.Store16(ctx.r1.u32 + 46, uint16_t(packed));
    StoreOverlay memory(stores);
    uint32_t table = memory.Load32(kTagTable);
    uint32_t definition = Definition(memory, table, ctx.r3.u32);
    uint32_t blocks = memory.Load32(definition + 64);
    uint32_t shift = uint32_t(int32_t(int8_t(uint8_t(packed >> 8))) + 1);
    uint32_t mask = ((shift & 0x20) ? 0u : (1u << (shift & 0x3F))) - 1;
    uint32_t record = memory.Load32(definition + 88) + element * 36;
    uint32_t block = memory.Load32(record + 4) * 44 + blocks;
    uint32_t bits = mask & memory.Load32(record + 12);
    uint32_t base = uint32_t(std::popcount(bits)) * 84 + memory.Load32(block + 24) - 84;
    if (flag)
        base += 12;
    uint32_t row = memory.Load32(base + 4) + (packed & 0xFF) * 12;
    uint32_t column = 0;  // advances on set bits only
    for (uint32_t i = 0; i < 16; i++)
    {
        if ((memory.Load32(record + 12) & (1u << i)) == 0)
        {
            memory.Store32(out + 4 * i, 0);
            memory.Store32(out + 4 * i + 64, 0);
            continue;
        }
        uint32_t tag = memory.Load32(memory.Load32(definition + 24) + 108 * i + 12);
        uint32_t first = memory.Load32(memory.Load32(row + 4) + 12 * column++ + 4);
        uint32_t second = memory.Load32(Definition(memory, table, tag) + 180);
        memory.Store32(out + 4 * i, first);
        memory.Store32(out + 4 * i + 64, second);
    }
    return row;
})

namespace
{
    // object_state_slots_reset's body (82362810, frameless): r3.
    uint32_t SlotsReset(StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        uint32_t object = Object(memory, ctx, handle);
        uint32_t block = uint32_t(int32_t(int16_t(memory.Load16(object + 336)))) + object;
        if (block == 0)
            return handle;
        uint32_t g = memory.Load32(kSlotIndexes);
        SlotReset(memory, g * 3 + memory.Load32(KindEntry(memory, block) + 20) + block + 176);
        SlotReset(memory, memory.Load32(KindEntry(memory, block) + 20) + block + 176);
        uint32_t offset = memory.Load32(KindEntry(memory, block) + 20);
        SlotReset(memory, offset + memory.Load32(kSlotIndexes) + block + 176);
        uint32_t entry = KindEntry(memory, block);
        g = memory.Load32(kSlotIndexes);
        SlotReset(memory, (g + 88) * 2 + memory.Load32(entry + 20) + block);
        return kKindTable;
    }
}

// object_state_slots_reset(r3 object handle) -> r3: object (TLS 168
// header +12) + s16 +336 is the block; 0 -> nothing, r3 as it came. Four
// slots reset (SlotReset), each offset from the kind entry (block +116;
// re-read each time) +20 word: + 3 x G0 + 176, + 176, + G0 + 176 (G0 =
// 0x8273DDF4 word), then (G0 + 88) x 2. Returns 0x8279D458 (the
// original's r3) (name unconfirmed).
H3_REPLACE_STORES(82362810, object_state_slots_reset, {
    StoreOverlay memory(stores);
    return SlotsReset(memory, ctx, ctx.r3.u32);
})

namespace
{
    // object_state_bytes_set's body (82362B50) with r1 = sp and r31 as the
    // caller holds them (its std r31 at sp - 8); r3 = the block.
    uint32_t StateBytesSet(StoreOverlay& memory, uint32_t sp, uint64_t r31, uint32_t block)
    {
        memory.Store32(sp - 8, uint32_t(r31 >> 32));
        memory.Store32(sp - 4, uint32_t(r31));
        auto word = [&](uint32_t o) { return memory.Load32(kSlotIndexes + o); };
        auto pair = [&](uint32_t at, uint32_t first, uint8_t a, uint32_t second, uint8_t b) {
            memory.Store8(at + first, a);
            memory.Store8(at + second, b);
        };
        uint32_t entry = KindEntry(memory, block);
        uint32_t at = (word(4) + 88) * 2 + memory.Load32(entry + 28) + block;
        pair(at, 16, 1, 15, 2);
        entry = KindEntry(memory, block);
        pair(memory.Load32(entry + 44) + block, 192, 2, 191, 3);
        entry = KindEntry(memory, block);
        at = memory.Load32(entry + 44);
        pair(at + word(12) + block, 192, 1, 191, 3);
        entry = KindEntry(memory, block);
        at = word(0) * 3;
        pair(memory.Load32(entry + 20) + at + block, 186, 1, 187, 0);
        entry = KindEntry(memory, block);
        at = (word(12) + 88) * 2;
        pair(at + memory.Load32(entry + 44) + block, 16, 2, 15, 4);
        entry = KindEntry(memory, block);
        at = word(12) * 3;
        pair(memory.Load32(entry + 44) + at + block, 192, 1, 191, 4);
        entry = KindEntry(memory, block);
        at = (word(0) + 44) * 4;
        pair(at + memory.Load32(entry + 20) + block, 10, 1, 11, 1);
        return block;
    }
}

// object_state_bytes_set(r3 block) -> r3 as it came: byte pairs set
// through the kind entry (block +116, re-read each time; see 82362810)
// and the index words W0 / W1 / W3 at 0x8273DDF4 +0 / +4 / +12: (W1 + 88)
// x 2 + entry +28: +16 = 1, +15 = 2; entry +44: +192 = 2, +191 = 3; +44 +
// W3: +192 = 1, +191 = 3; 3 W0 + entry +20: +186 = 1, +187 = 0; (W3 + 88)
// x 2 + entry +44: +16 = 2, +15 = 4; 3 W3 + entry +44: +192 = 1, +191 = 4;
// (W0 + 44) x 4 + entry +20: +10 = +11 = 1. std r31 at -8 recorded (name
// unconfirmed).
H3_REPLACE_STORES(82362B50, object_state_bytes_set, {
    StoreOverlay memory(stores);
    return StateBytesSet(memory, ctx.r1.u32, ctx.r31.u64, ctx.r3.u32);
})

// object_state_bytes_set_more(r3 block) -> r3 as it came:
// object_state_bytes_set (82362B50, inlined: its std r31 below our
// frame), then through the kind entry (re-read each time) and the index
// words W2 / W3 at 0x8273DDF4 +8 / +12: (W2 + 44) x 4 + entry +36: +16 =
// 1, +15 = 5; 6 W2 + entry +36: +192 = 1, +191 = 5; (W3 + 44) x 4 + entry
// +44: +16 = 1, +15 = 7. LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(82348518, object_state_bytes_set_more, {
    uint32_t block = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    StateBytesSet(memory, frame, ctx.r31.u64, block);
    auto word = [&](uint32_t o) { return memory.Load32(kSlotIndexes + o); };
    auto pair = [&](uint32_t at, uint32_t first, uint8_t a, uint32_t second, uint8_t b) {
        memory.Store8(at + first, a);
        memory.Store8(at + second, b);
    };
    uint32_t entry = KindEntry(memory, block);
    uint32_t base = memory.Load32(entry + 36);
    pair((word(8) + 44) * 4 + base + block, 16, 1, 15, 5);
    entry = KindEntry(memory, block);
    base = memory.Load32(entry + 36);
    pair(word(8) * 6 + base + block, 192, 1, 191, 5);
    entry = KindEntry(memory, block);
    uint32_t index = memory.Load32(kSlotIndexes + 12);
    base = memory.Load32(entry + 44);
    pair((index + 44) * 4 + base + block, 16, 1, 15, 7);
    return block;
})

// timed_flags_expire(r3 handle, f1 rate) -> r3 as it came: element = TLS
// 380 (2380 bytes) data + 2380 (r3 & 0xFFFF); definition = tag table entry
// of its +8, +4. 64 entries of 36 bytes from +18 with byte +0 bit 0 set:
// u16 +26 = low half of fctidz(single(single(tps) x f1) x 4.0 (0x8202A1A4)
// + single(u16 +26)) (tps = s16 TLS 188 +4), then single(single(u16 +26)
// x 0.25 (0x82033BC0)) / single(tps) not below the definition's +32
// (`blt` keeps; NaN clears) -> byte +0 &= 0xFE. Each set entry converts
// through the red zone (std -48 / -40, stfd -32, std -24 / -16):
// recorded (name unconfirmed).
H3_REPLACE_STORES(8236B100, timed_flags_expire, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t sp = ctx.r1.u32;
    double rate = ctx.f1.f64;
    StoreOverlay memory(stores);
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    uint32_t element = memory.Load32(memory.Load32(tlsBase + 380) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kTls380Bytes;
    uint32_t definition = Definition(memory, memory.Load32(kTagTable), memory.Load32(element + 8));
    double four = Real(memory, kRealFour), quarter = Real(memory, kRealQuarter);
    uint32_t entry = element + 18;
    for (uint32_t n = 0; n < kTimedFlagEntries; n++, entry += 36)
    {
        uint8_t flags = memory.Load8(entry + 0);
        if ((flags & 1) == 0)
            continue;
        uint32_t time = memory.Load32(tlsBase + tls::kGameTimeGlobals);
        int64_t start = int64_t(memory.Load16(entry + 26));
        stores.Store64(sp - 48, uint64_t(start));
        int64_t tps = int64_t(int16_t(memory.Load16(time + 4)));
        stores.Store64(sp - 40, uint64_t(tps));
        double scaled = Single(Single(double(tps)) * rate);
        double sum = Single(scaled * four + Single(double(start)));
        int64_t ticks = ppc::Fctidz(sum);
        stores.Store64(sp - 32, uint64_t(ticks));
        uint16_t low = uint16_t(uint64_t(ticks));
        memory.Store16(entry + 26, low);
        double limit = Real(memory, definition + 32);
        int64_t tps2 = int64_t(int16_t(memory.Load16(time + 4)));
        stores.Store64(sp - 24, uint64_t(low));
        stores.Store64(sp - 16, uint64_t(tps2));
        double ratio = Single(Single(Single(double(int64_t(low))) * quarter) / Single(double(tps2)));
        if (!(ratio < limit))
            memory.Store8(entry + 0, uint8_t(flags & 0xFE));
    }
    return ctx.r3.u32;
})

// object_inherit_root_slot_flags(r3 parent handle, r4 object handle) ->
// r3 the parent's root slot: LR, r30 / r31 at -24 / -16 and the 112-byte
// frame recorded. slot = 8210DF38(r3) (inlined, frameless): the last
// handle up the +16 parent chain from r3 (NONE for NONE); its data +172
// with bit 1 or bit 2 set -> the index of its +164 among TLS 264's s32
// +9856 words at +9728 (none or neither bit: -1). The object's data (TLS
// 168 header +12) +164 = NONE, +172 &= ~2, ~4, ~8 (three stores). Slot
// not -1 and TLS 264's +9728 word of the slot not NONE: +164 = the
// parent's +164, then bits 1 / 2 / 3 of +172 = the parent's (one store
// each) (name unconfirmed).
H3_REPLACE_STORES(8232F468, object_inherit_root_slot_flags, {
    constexpr uint32_t kTlsRootSlots = 264;  // TLS 264: +9728 s32 words, +9856 their count
    constexpr uint32_t kMaxChain = 0x10000;
    uint32_t parent = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(sp - 112, sp);
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    auto data = [&](uint32_t handle) {
        return memory.Load32(memory.Load32(memory.Load32(tlsBase + tls::kObjects) + kDataOffset) + ((handle << 4) & 0x000FFFF0) + 12);
    };
    uint32_t object = data(ctx.r4.u32);
    uint32_t root = 0xFFFFFFFF;
    for (uint32_t handle = parent, steps = 0; handle != 0xFFFFFFFF; steps++)
    {
        if (steps >= kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(data(handle) + 16);
    }
    uint32_t rootData = data(root);
    uint32_t slots = memory.Load32(tlsBase + kTlsRootSlots);
    uint32_t slot = 0xFFFFFFFF;
    uint32_t rootFlags = memory.Load32(rootData + 172);
    if ((rootFlags & 6) != 0)
    {
        uint32_t key = memory.Load32(rootData + 164);
        int32_t count = int32_t(memory.Load32(slots + 9856));
        if (count > int32_t(kMaxChain))
            return std::nullopt;
        for (int32_t i = 0; i < count; i++)
        {
            if (memory.Load32(slots + 9728 + uint32_t(i) * 4) == key)
            {
                slot = uint32_t(i);
                break;
            }
        }
    }
    memory.Store32(object + 164, 0xFFFFFFFF);
    uint32_t flags = memory.Load32(object + 172) & 0xFFFFFFFD;
    memory.Store32(object + 172, flags);
    flags &= 0xFFFFFFFB;
    memory.Store32(object + 172, flags);
    flags &= 0xFFFFFFF7;
    memory.Store32(object + 172, flags);
    if (slot == 0xFFFFFFFF)
        return slot;
    if (memory.Load32(memory.Load32(tlsBase + kTlsRootSlots) + (slot + 2432) * 4) == 0xFFFFFFFF)
        return slot;
    uint32_t parentData = data(parent);
    memory.Store32(object + 164, memory.Load32(parentData + 164));
    for (uint32_t bit : { 2u, 4u, 8u })
    {
        uint32_t now = memory.Load32(object + 172);
        memory.Store32(object + 172, (memory.Load32(parentData + 172) & bit) != 0 ? (now | bit) : (now & ~bit));
    }
    return slot;
})

// object_state_slots_reset_all(r3 object handle) -> r3 (82362810's):
// LR, r30 / r31 at -24 / -16 and the 112-byte frame recorded. Block =
// the object's (TLS 168 header +12) + s16 +336 (unchecked; 0 declines:
// the original resets slots at low addresses). Three slots reset
// (SlotReset) at G x 5 / 6 / 7 + the kind entry's +20 + block + 176 (G =
// 0x8273DDF4 word and the kind entry (+116) re-read each time), then
// object_state_slots_reset (82362810, frameless; SlotsReset) (name
// unconfirmed).
H3_REPLACE_STORES(823483B0, object_state_slots_reset_all, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(sp - 112, sp);
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    uint32_t block = uint32_t(int32_t(int16_t(memory.Load16(object + 336)))) + object;
    if (block == 0)
        return std::nullopt;
    for (uint32_t k = 5; k <= 7; k++)
    {
        uint32_t entry = KindEntry(memory, block);
        uint32_t offset = memory.Load32(entry + 20);
        SlotReset(memory, memory.Load32(kSlotIndexes) * k + offset + block + 176);
    }
    return SlotsReset(memory, ctx, ctx.r3.u32);
})

// object_recent_entry_position(r3 object handle, r4 out) -> bool: LR,
// r30 / r31 at -24 / -16 and the 112-byte frame recorded. The object's
// (TLS 168 header +12) +380 NONE -> 0. Else 824FAD58 (inlined, frameless):
// the first of TLS 388's four 44-byte entries whose +0 is +380; none -> 0.
// Found: limit = fctiwz(single(single(tps) x 0.1 + 0.5)) (0x82022DBC /
// 0x82022DC0; tps = s16 TLS 188 +4, std / stfiwx at frame +80); r3 = u16
// entry +14 below the limit (signed); out = the object's +424 .. +432
// words (name unconfirmed).
H3_REPLACE_STORES(824FB688, object_recent_entry_position, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealTenth = 0x82022DBC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kTlsRecentEntries = 388;  // TLS 388: four 44-byte entries (+0 key, u16 +14 a tick count)
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 24, uint32_t(ctx.r30.u64 >> 32));
    memory.Store32(sp - 20, uint32_t(ctx.r30.u64));
    memory.Store32(sp - 16, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 12, uint32_t(ctx.r31.u64));
    memory.Store32(frame, sp);
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    uint32_t key = memory.Load32(object + 380);
    if (key == 0xFFFFFFFF)
        return 0u;
    uint32_t entries = Tls(memory, ctx, kTlsRecentEntries);
    uint32_t entry = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        if (memory.Load32(entries + i * 44) == key)
        {
            entry = entries + i * 44;
            break;
        }
    }
    if (entry == 0)
        return 0u;
    int64_t tps = int16_t(memory.Load16(Tls(memory, ctx, tls::kGameTimeGlobals) + 4));
    memory.Store32(frame + 80, uint32_t(uint64_t(tps) >> 32));
    memory.Store32(frame + 84, uint32_t(uint64_t(tps)));
    double scaled = Single(Single(double(tps)) * Real(memory, kRealTenth) + Real(memory, kRealHalf));
    int32_t limit = ppc::Fctiwz(scaled);
    memory.Store32(frame + 80, uint32_t(limit));
    int32_t count = int32_t(memory.Load16(entry + 14));
    uint32_t result = count < int32_t(memory.Load32(frame + 80)) ? 1u : 0u;
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(out + 4 * i, memory.Load32(object + 424 + 4 * i));
    return result;
})
