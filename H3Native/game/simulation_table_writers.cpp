// Simulation-range table writers (docs/ROADMAP.md 6.4; addresses
// 8210-8222): a two-level keyed search, a block cursor's advance, a slot
// clear with the recompiled dcbz, an eight-word mask merge, a pair entry's
// link copy, a best-of-eight slot pick and a player control real pair,
// decompiled as H3_REPLACE_STORES (replace.h). None of them calls
// anything (82120A90 saves r28-r31 and LR with __savegprlr_28; 82138F38
// keeps its loop state in the red zone: both recorded). Float natives
// decline when the host is in flush mode (ppc::FlushModeOn); they only
// compare and copy, so no NaN is generated. Loops whose counts are read
// from memory decline past a cap. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::SingleBits;

    // Loop caps (memory-read counts; past them the original runs).
    constexpr uint32_t kMaximumSteps = 1u << 20;

    // lis -32254 (0x82020000) + 8700 = 0x820221FC (1.0); + 800: 0.0; +
    // 10000: 1e-4 (0x8202490C). lis -32253 (0x82030000) + 23248 =
    // 0x82035AD0 (60.0).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealEpsilon = 0x8202490C;
    constexpr uint32_t kRealSixty = 0x82035AD0;

    constexpr uint32_t kGameGlobalsMode = 20;  // TLS 128 byte +20 (4: 82223918's test)
    constexpr uint32_t kPairTable = 276;       // TLS 276: s16 count, 20-byte entries from +4
    constexpr uint32_t kSlotPicks = 412;       // TLS 412: 136-byte elements

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Tls(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot) { return memory.Load32(memory.Load32(ctx.r13.u32) + slot); }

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
}

// keyed_pair_find(r3 out, r4 owner, r5 key, r8 / r9 sub keys; the byte
// at +95 of the caller's frame, s8) -> r3 as it came. Owner +40 count
// (signed), +44 24-byte entries: +4 == key, bytes +10 / +11 both 255, +12
// count of 20-byte sub entries at +16: +4 == r8, +8 == r9, bytes +14 /
// +15 both 255, s8 +12 == the frame byte -> u16 out +0 / +2 = sub u16 +16
// / +18. None -> out word = NONE (red-zone halves -48 / -46, read back).
// __savegprlr_28 and the halves recorded (name unconfirmed).
H3_REPLACE_STORES(82120A90, keyed_pair_find, {
    uint32_t out = ctx.r3.u32, owner = ctx.r4.u32, sp = ctx.r1.u32;
    int32_t key = ctx.r5.s32, first = ctx.r8.s32, second = ctx.r9.s32;
    SaveGprLr(stores, ctx, 28);
    stores.Store16(sp - 48, 0xFFFF);
    stores.Store16(sp - 46, 0xFFFF);
    StoreOverlay memory(stores);
    int32_t count = int32_t(memory.Load32(owner + 40));
    if (count > 0)
    {
        int32_t tag = int32_t(int8_t(memory.Load8(sp + 95)));
        uint32_t entry = memory.Load32(owner + 44);
        uint32_t steps = 0;
        for (int32_t i = 0; i < count; i++, entry += 24)
        {
            if (++steps > kMaximumSteps)
                return std::nullopt;
            if (int32_t(memory.Load32(entry + 4)) != key || memory.Load8(entry + 10) != 255 || memory.Load8(entry + 11) != 255)
                continue;
            int32_t subCount = int32_t(memory.Load32(entry + 12));
            uint32_t sub = memory.Load32(entry + 16);
            for (int32_t j = 0; j < subCount; j++, sub += 20)
            {
                if (++steps > kMaximumSteps)
                    return std::nullopt;
                if (int32_t(memory.Load32(sub + 4)) != first || int32_t(memory.Load32(sub + 8)) != second)
                    continue;
                if (memory.Load8(sub + 14) != 255 || memory.Load8(sub + 15) != 255)
                    continue;
                if (int32_t(int8_t(memory.Load8(sub + 12))) != tag)
                    continue;
                uint16_t low = memory.Load16(sub + 16), high = memory.Load16(sub + 18);
                memory.Store16(out + 0, low);
                memory.Store16(out + 2, high);
                return out;
            }
        }
    }
    memory.Store32(out + 0, 0xFFFFFFFF);
    return out;
})

// block_cursor_advance(r3 cursor) -> r3 = 1 when an item is left, else 0.
// Cursor: byte +1 done, +4 block index, +8 item index, +12 owner, +16
// mode. +4 NONE -> +4 = +8 = 0 (mode 1 sets done); else +8 + 1. Not done:
// pass over owner (as read first) +40 blocks (count owner +44, re-read
// through +12): item +8 below block +80 -> found; else +8 = 0, +4 + 1. No
// item -> done, +4 = +8 = 0. Done in mode 1 or 2: the same pass over the
// +52 blocks (count +56), found -> 1 (name unconfirmed).
H3_REPLACE_STORES(82106D08, block_cursor_advance, {
    uint32_t cursor = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t result = 0;
    if (int32_t(memory.Load32(cursor + 4)) == -1)
    {
        int32_t mode = int32_t(memory.Load32(cursor + 16));
        memory.Store32(cursor + 4, 0);
        memory.Store32(cursor + 8, 0);
        if (mode == 1)
            memory.Store8(cursor + 1, 1);
    }
    else
    {
        memory.Store32(cursor + 8, memory.Load32(cursor + 8) + 1);
    }
    // One pass: blocks at owner + list (count at owner + countOffset,
    // re-read through the cursor's +12). 1 found, 0 not, nullopt past
    // the cap.
    auto pass = [&](uint32_t list, uint32_t countOffset) -> std::optional<uint32_t> {
        uint32_t owner = memory.Load32(cursor + 12);
        if (!(int32_t(memory.Load32(cursor + 4)) < int32_t(memory.Load32(owner + countOffset))))
            return 0u;
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            uint32_t index = memory.Load32(cursor + 4);
            uint32_t block = memory.Load32(memory.Load32(owner + list) + index * 4);
            if (int32_t(memory.Load32(cursor + 8)) < int32_t(memory.Load32(block + 80)))
                return 1u;
            memory.Store32(cursor + 8, 0);
            memory.Store32(cursor + 4, index + 1);
            uint32_t current = memory.Load32(cursor + 12);
            if (!(int32_t(memory.Load32(cursor + 4)) < int32_t(memory.Load32(current + countOffset))))
                return 0u;
        }
    };
    if (memory.Load8(cursor + 1) == 0)
    {
        std::optional<uint32_t> found = pass(40, 44);
        if (!found)
            return std::nullopt;
        result = *found;
        if (result == 0)
        {
            memory.Store8(cursor + 1, 1);
            memory.Store32(cursor + 4, 0);
            memory.Store32(cursor + 8, 0);
        }
    }
    if (memory.Load8(cursor + 1) == 0)
        return result;
    int32_t mode = int32_t(memory.Load32(cursor + 16));
    if (mode != 2 && mode != 1)
        return result;
    std::optional<uint32_t> found = pass(52, 56);
    if (!found)
        return std::nullopt;
    return *found == 1 ? 1u : result;
})

// slot_clear(r3 owner, r4 index) -> r3 = 0. Slot = owner +8 + 96 index.
// Buffer (slot +72, re-read) cleared as the recompiled dcbz does: 32 bytes
// at (buffer + k) & ~31 for k = 0, 128, .. below 256 << ((slot +4 >> 29) &
// 1) (loop state in the red zone -16 / -12 / -8 / -4: recorded). Then +20
// / +24 = 0, +16 &= 0x7FFFFFFF, slot +84 / +88 / +76 = 0, +0 &= 0x07CFF000,
// +36 &= ~31, +4 = (+4 & 0x7FFFF000) | 0x80000000, u16 +82 = 0, +8 = 0, +12
// &= 0x03FFFFFF (name unconfirmed).
H3_REPLACE_STORES(82138F38, slot_clear, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t slot = ctx.r4.u32 * 96 + memory.Load32(ctx.r3.u32 + 8);
    stores.Store32(sp - 16, 0);
    uint32_t size = ((ppc::Rotl32(memory.Load32(slot + 4), 3) & 1) + 1) << 8;
    stores.Store32(sp - 12, slot);
    stores.Store32(sp - 4, slot);
    stores.Store32(sp - 8, size);
    for (uint32_t k = 0; k < size; k += 128)
    {
        uint32_t line = (memory.Load32(slot + 72) + k) & ~31u;
        for (uint32_t o = 0; o < 32; o += 4)
            memory.Store32(line + o, 0);
        stores.Store32(sp - 16, k + 128);
    }
    uint32_t w16 = memory.Load32(slot + 16) & 0x7FFFFFFF;
    uint32_t w4 = (memory.Load32(slot + 4) & 0x7FFFF000) | 0x80000000;
    uint32_t w0 = memory.Load32(slot + 0) & 0x07FFF000 & 0xFFCFFFFF;
    uint32_t w12 = memory.Load32(slot + 12);
    uint32_t w36 = memory.Load32(slot + 36) & 0xFFFFFFE0;
    memory.Store32(slot + 20, 0);
    memory.Store32(slot + 24, 0);
    memory.Store32(slot + 16, w16);
    memory.Store32(slot + 84, 0);
    memory.Store32(slot + 88, 0);
    memory.Store32(slot + 76, 0);
    memory.Store32(slot + 0, w0);
    memory.Store32(slot + 36, w36);
    memory.Store32(slot + 4, w4);
    memory.Store16(slot + 82, 0);
    memory.Store32(slot + 8, 0);
    memory.Store32(slot + 12, w12 & 0x03FFFFFF);
    return 0;
})

// mask_merge_256(r3 mask, r4 other) -> r3 = 1 when any of the first four
// words changed: each of the eight words |= the other's (loads in the
// original's order) (name unconfirmed).
H3_REPLACE_STORES(82223C78, mask_merge_256, {
    uint32_t mask = ctx.r3.u32, other = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t b0 = memory.Load32(other + 0), a0 = memory.Load32(mask + 0), a1 = memory.Load32(mask + 4);
    uint32_t m0 = a0 | b0;
    memory.Store32(mask + 0, m0);
    uint32_t m1 = memory.Load32(other + 4) | a1;
    memory.Store32(mask + 4, m1);
    uint32_t b2 = memory.Load32(other + 8), a2 = memory.Load32(mask + 8), a3 = memory.Load32(mask + 12);
    uint32_t m2 = b2 | a2;
    memory.Store32(mask + 8, m2);
    uint32_t m3 = memory.Load32(other + 12) | a3;
    memory.Store32(mask + 12, m3);
    uint32_t changed = (a0 != m0 || a1 != m1 || a2 != m2 || a3 != m3) ? 1 : 0;
    uint32_t b4 = memory.Load32(other + 16), a7 = memory.Load32(mask + 28), a4 = memory.Load32(mask + 16), a5 = memory.Load32(mask + 20);
    uint32_t m4 = b4 | a4;
    uint32_t a6 = memory.Load32(mask + 24);
    memory.Store32(mask + 16, m4);
    memory.Store32(mask + 20, memory.Load32(other + 20) | a5);
    memory.Store32(mask + 24, memory.Load32(other + 24) | a6);
    memory.Store32(mask + 28, memory.Load32(other + 28) | a7);
    return changed;
})

// pair_link_copy(r3 a, r4 b) -> r3 as it came: only when the game
// globals (TLS 128) byte +20 isn't 4. TLS 276: s16 count, 20-byte entries
// from +4 with s16 +0 / +2: the first entry with (+0, +2) == (a, b) and
// byte +9 set, or == (b, a) and byte +8 set: s16 +12 above 0 and u16 +6
// not 0xFFFF -> u16 +14 = +6 (name unconfirmed).
H3_REPLACE_STORES(82223918, pair_link_copy, {
    int32_t a = ctx.r3.s32, b = ctx.r4.s32;
    StoreOverlay memory(stores);
    if (memory.Load8(Tls(memory, ctx, tls::kGameGlobals) + kGameGlobalsMode) == 4)
        return ctx.r3.u32;
    uint32_t table = Tls(memory, ctx, kPairTable);
    int32_t count = int32_t(int16_t(memory.Load16(table + 0)));
    uint32_t entry = table + 4;
    for (int32_t i = 0; i < count; i++, entry += 20)
    {
        int32_t first = int32_t(int16_t(memory.Load16(entry + 0)));
        int32_t second = int32_t(int16_t(memory.Load16(entry + 2)));
        bool found = (first == a && second == b && memory.Load8(entry + 9) != 0) ||
                     (second == a && first == b && memory.Load8(entry + 8) != 0);
        if (!found)
            continue;
        if (int32_t(int16_t(memory.Load16(entry + 12))) <= 0)
            return ctx.r3.u32;
        uint16_t link = memory.Load16(entry + 6);
        if (link == 0xFFFF)
            return ctx.r3.u32;
        memory.Store16(entry + 14, link);
        return ctx.r3.u32;
    }
    return ctx.r3.u32;
})

// slot_pick_lowest_set(r3 index, r4, r5, f1) -> r3 as it came: r4 or r5
// NONE -> nothing. Element = TLS 412 + 136 r3; i = the first of the eight
// reals at +96..+124 strictly above every earlier one (`ble`: NaN never
// wins); entry +12 i: +8 = f1, +0 = r4, +4 = r5; +96 + 4 i = 0.0
// (0x8202251C) (name unconfirmed).
H3_REPLACE_STORES(82217148, slot_pick_replace, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    if (ctx.r4.s32 == -1 || ctx.r5.s32 == -1)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t element = Tls(memory, ctx, kSlotPicks) + ctx.r3.u32 * 136;
    uint32_t pick = 0;
    double best = Real(memory, element + 96);
    for (uint32_t i = 1; i < 8; i++)
    {
        double value = Real(memory, element + 96 + 4 * i);
        if (value > best)
        {
            pick = i;
            best = value;
        }
    }
    uint32_t entry = element + 12 * pick;
    memory.Store32(entry + 8, SingleBits(ctx.f1.f64));
    memory.Store32(entry + 0, ctx.r4.u32);
    memory.Store32(entry + 4, ctx.r5.u32);
    memory.Store32(element + (pick + 24) * 4, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    return ctx.r3.u32;
})

// player_control_set_blend(f1 fraction, f2 time) -> r3 as it came:
// player control globals (TLS 120). f = f1 clamped to [0, 1] (`ble` /
// `bge`: NaN -> 0.0); +1400 = f. f2 above 0.0: +1404 = f2 clamped to
// [1e-4 (0x8202490C), 60.0 (0x82035AD0)] (NaN can't reach it), byte +1392
// = 1. Else +1396 = f, +1404 = 0.0, byte +1392 = |f - 1.0| not below 1e-4
// (name unconfirmed).
H3_REPLACE_STORES(82216A40, player_control_set_blend, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    double zero = Real(memory, kRealZero), one = Real(memory, kRealOne);
    double f = ctx.f1.f64, time = ctx.f2.f64;
    if (f > zero && !(f < one))
        f = one;
    else if (!(f > zero))
        f = zero;
    uint32_t globals = Tls(memory, ctx, tls::kPlayerControlGlobals);
    memory.Store32(globals + 1400, SingleBits(f));
    if (time > zero)
    {
        double low = Real(memory, kRealEpsilon);
        if (time > low)
        {
            double high = Real(memory, kRealSixty);
            if (!(time < high))
                time = high;
        }
        else
        {
            time = low;
        }
        memory.Store32(globals + 1404, SingleBits(time));
        memory.Store8(globals + 1392, 1);
        return ctx.r3.u32;
    }
    double difference = ppc::Abs(objects::Single(f - one));
    memory.Store32(globals + 1396, SingleBits(f));
    memory.Store32(globals + 1404, SingleBits(zero));
    double epsilon = Real(memory, kRealEpsilon);
    memory.Store8(globals + 1392, (difference < epsilon) ? 0 : 1);
    return ctx.r3.u32;
})
