// Different small functions that look something up in a table or change an entry of it. Among them: a relation between two
// teams, and a fade that scripts can make.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kRealSixty = 0x82035AD0;  // 60.0

    constexpr uint32_t kGameGlobalsMode = 20;  // TLS 128 byte +20 (4: 82223918's test)
    constexpr uint32_t kPairTable = 276;       // TLS 276: s16 count, 20-byte entries from +4
    constexpr uint32_t kSlotPicks = 412;       // TLS 412: 136-byte elements

    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Tls(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot) { return memory.Load32(memory.Load32(ctx.r13.u32) + slot); }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }
}

// Finds an animation for one object playing on another (such as jumping onto a vehicle) by four words.
//   In:  r3 where to put the handle, or NONE; r4 table; r5 first word; r8 and r9 second and third; on the stack: a
//        number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82120A90, keyed_pair_find, {
    uint32_t out = ctx.r3.u32, owner = ctx.r4.u32, sp = ctx.r1.u32;
    int32_t key = ctx.r5.s32, first = ctx.r8.s32, second = ctx.r9.s32;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 28);
    stores.Store16(sp - 48, 0xFFFF);
    stores.Store16(sp - 46, 0xFFFF);
    StoreOverlay memory(stores);
    // Go over the owner's list (24 bytes each)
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
            // The first word leads to a list...
            if (int32_t(memory.Load32(entry + 4)) != key || memory.Load8(entry + 10) != 255 || memory.Load8(entry + 11) != 255)
                continue;
            int32_t subCount = int32_t(memory.Load32(entry + 12));
            uint32_t sub = memory.Load32(entry + 16);
            for (int32_t j = 0; j < subCount; j++, sub += 20)
            {
                if (++steps > kMaximumSteps)
                    return std::nullopt;
                // ... in which the other two and the number have to fit. The two numbers don't fit
                if (int32_t(memory.Load32(sub + 4)) != first || int32_t(memory.Load32(sub + 8)) != second)
                    continue;
                if (memory.Load8(sub + 14) != 255 || memory.Load8(sub + 15) != 255)
                    continue;
                // The kind doesn't fit
                if (int32_t(int8_t(memory.Load8(sub + 12))) != tag)
                    continue;
                // This is it: give out its two numbers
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

// Goes on to the next one in a list of lists: when one list is at its end, the next begins.
//   In:  r3 cursor {+1 the first part is over, +4 which list, +8 which place in it, +12 owner, +16 which parts}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(82106D08, block_cursor_advance, {
    uint32_t cursor = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t result = 0;
    // The first call: begin at the beginning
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
    // Look for the next list that has something at this place
    auto pass = [&](uint32_t list, uint32_t countOffset) -> std::optional<uint32_t> {
        // Is the cursor already past the last list?
        uint32_t owner = memory.Load32(cursor + 12);
        if (!(int32_t(memory.Load32(cursor + 4)) < int32_t(memory.Load32(owner + countOffset))))
            return 0u;
        for (uint32_t steps = 0;; steps++)
        {
            if (steps > kMaximumSteps)
                return std::nullopt;
            // Has this list something at the cursor's place? Then that is the next one
            uint32_t index = memory.Load32(cursor + 4);
            uint32_t block = memory.Load32(memory.Load32(owner + list) + index * 4);
            if (int32_t(memory.Load32(cursor + 8)) < int32_t(memory.Load32(block + 80)))
                return 1u;
            // No: go to the beginning of the list after it
            memory.Store32(cursor + 8, 0);
            memory.Store32(cursor + 4, index + 1);
            uint32_t current = memory.Load32(cursor + 12);
            if (!(int32_t(memory.Load32(cursor + 4)) < int32_t(memory.Load32(current + countOffset))))
                return 0u;
        }
    };
    // The first part
    if (memory.Load8(cursor + 1) == 0)
    {
        std::optional<uint32_t> found = pass(40, 44);
        if (!found)
            return std::nullopt;
        result = *found;
        // Nothing is left in it: go on to the second part, from its beginning
        if (result == 0)
        {
            memory.Store8(cursor + 1, 1);
            memory.Store32(cursor + 4, 0);
            memory.Store32(cursor + 8, 0);
        }
    }
    // Something was found in the first part
    if (memory.Load8(cursor + 1) == 0)
        return result;
    // Then the second, if it is wanted
    int32_t mode = int32_t(memory.Load32(cursor + 16));
    if (mode != 2 && mode != 1)
        return result;
    std::optional<uint32_t> found = pass(52, 56);
    if (!found)
        return std::nullopt;
    return *found == 1 ? 1u : result;
})

// Makes an entry of 96 bytes ready to be used again, together with the 256 or 512 bytes of memory that belong to
// it.
//   In:  r3 owner {+8 entries}; r4 number
//   Out: r3 = 0
// (name unconfirmed: this is from a library, for sound probably)
H3_REPLACE_STORES(82138F38, slot_clear, {
    uint32_t sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t slot = ctx.r4.u32 * 96 + memory.Load32(ctx.r3.u32 + 8);
    // The original leaves its numbers on the stack; so do we
    stores.Store32(sp - 16, 0);
    uint32_t size = ((ppc::Rotl32(memory.Load32(slot + 4), 3) & 1) + 1) << 8;
    stores.Store32(sp - 12, slot);
    stores.Store32(sp - 4, slot);
    stores.Store32(sp - 8, size);
    // The processor has an instruction that clears 128 bytes at once. The recompiled code only clears 32 of them; we
    // do the same, so that both can be compared
    for (uint32_t k = 0; k < size; k += 128)
    {
        uint32_t line = (memory.Load32(slot + 72) + k) & ~31u;
        for (uint32_t o = 0; o < 32; o += 4)
            memory.Store32(line + o, 0);
        stores.Store32(sp - 16, k + 128);
    }
    // Turn off what says how it is used The words are made of several values with a few bits each. "& 0x7FFFFFFF"
    // clears the highest bit and leaves the rest; "| 0x80000000" sets it
    uint32_t w16 = memory.Load32(slot + 16) & 0x7FFFFFFF;
    uint32_t w4 = (memory.Load32(slot + 4) & 0x7FFFF000) | 0x80000000;
    uint32_t w0 = memory.Load32(slot + 0) & 0x07FFF000 & 0xFFCFFFFF;
    uint32_t w12 = memory.Load32(slot + 12);
    uint32_t w36 = memory.Load32(slot + 36) & 0xFFFFFFE0;
    // Write them all back, and clear the rest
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
    // Of this one the lowest 26 bits stay
    memory.Store32(slot + 12, w12 & 0x03FFFFFF);
    return 0;
})

// Adds one list of bits (256 of them) to another, and tells whether that changed anything.
//   In:  r3 list; r4 what to add
//   Out: r3 = 1 when one of the first 128 changed, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82223C78, mask_merge_256, {
    uint32_t mask = ctx.r3.u32, other = ctx.r4.u32;
    StoreOverlay memory(stores);
    // Each word of 32 bits: whatever is on in one of the two is on in the result
    uint32_t b0 = memory.Load32(other + 0), a0 = memory.Load32(mask + 0), a1 = memory.Load32(mask + 4);
    uint32_t m0 = a0 | b0;
    memory.Store32(mask + 0, m0);
    uint32_t m1 = memory.Load32(other + 4) | a1;
    memory.Store32(mask + 4, m1);
    uint32_t b2 = memory.Load32(other + 8), a2 = memory.Load32(mask + 8), a3 = memory.Load32(mask + 12);
    uint32_t m2 = b2 | a2;
    memory.Store32(mask + 8, m2);
    // The same for the fourth word
    uint32_t m3 = memory.Load32(other + 12) | a3;
    memory.Store32(mask + 12, m3);
    // The original only looks at the first four words
    uint32_t changed = (a0 != m0 || a1 != m1 || a2 != m2 || a3 != m3) ? 1 : 0;
    uint32_t b4 = memory.Load32(other + 16), a7 = memory.Load32(mask + 28), a4 = memory.Load32(mask + 16), a5 = memory.Load32(mask + 20);
    uint32_t m4 = b4 | a4;
    uint32_t a6 = memory.Load32(mask + 24);
    // The other four aren't part of the answer
    memory.Store32(mask + 16, m4);
    memory.Store32(mask + 20, memory.Load32(other + 20) | a5);
    memory.Store32(mask + 24, memory.Load32(other + 24) | a6);
    memory.Store32(mask + 28, memory.Load32(other + 28) | a7);
    return changed;
})

// Sets the relation between two teams back to what it was in the beginning, after a betrayal for example.
//   In:  r3 and r4 teams
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82223918, pair_link_copy, {
    int32_t a = ctx.r3.s32, b = ctx.r4.s32;
    StoreOverlay memory(stores);
    // Not in this kind of game
    if (memory.Load8(Tls(memory, ctx, tls::kGameGlobals) + kGameGlobalsMode) == 4)
        return ctx.r3.u32;
    uint32_t table = Tls(memory, ctx, kPairTable);
    int32_t count = int32_t(int16_t(memory.Load16(table + 0)));
    uint32_t entry = table + 4;
    for (int32_t i = 0; i < count; i++, entry += 20)
    {
        int32_t first = int32_t(int16_t(memory.Load16(entry + 0)));
        int32_t second = int32_t(int16_t(memory.Load16(entry + 2)));
        // A pair is in the list only once, so look both ways
        bool found = (first == a && second == b && memory.Load8(entry + 9) != 0) ||
                     (second == a && first == b && memory.Load8(entry + 8) != 0);
        if (!found)
            continue;
        if (int32_t(int16_t(memory.Load16(entry + 12))) <= 0)
            return ctx.r3.u32;
        // Is there something to go back to?
        uint16_t link = memory.Load16(entry + 6);
        if (link == 0xFFFF)
            return ctx.r3.u32;
        memory.Store16(entry + 14, link);
        return ctx.r3.u32;
    }
    return ctx.r3.u32;
})

// Notes a new entry in one of eight places: the one that was not used for the longest time.
//   In:  r3 which player; r4 and r5 what, NONE for nothing; f1 how strong
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82217148, slot_pick_replace, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    if (ctx.r4.s32 == -1 || ctx.r5.s32 == -1)
        return ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t element = Tls(memory, ctx, kSlotPicks) + ctx.r3.u32 * 136;
    // +96: how long ago each was used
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
    // Fill it in
    uint32_t entry = element + 12 * pick;
    memory.Store32(entry + 8, SingleBits(ctx.f1.f64));
    memory.Store32(entry + 0, ctx.r4.u32);
    memory.Store32(entry + 4, ctx.r5.u32);
    memory.Store32(element + (pick + 24) * 4, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    return ctx.r3.u32;
})

// Sets by how much a script slows down or holds back the players' controls, at once or bit by bit.
//   In:  f1 how much is left, 0 to 1; f2 in how many seconds, 0 at once
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82216A40, player_control_set_blend, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    double zero = Real(memory, kRealZero), one = Real(memory, kRealOne);
    double f = ctx.f1.f64, time = ctx.f2.f64;
    // Keep it between 0 and 1
    if (f > zero && !(f < one))
        f = one;
    else if (!(f > zero))
        f = zero;
    uint32_t globals = Tls(memory, ctx, tls::kPlayerControlGlobals);
    memory.Store32(globals + 1400, SingleBits(f));
    // Bit by bit: note the goal and the time, 60 seconds at most
    if (time > zero)
    {
        // Not less than almost nothing, or dividing by it goes wrong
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
        // How long it takes, and that it is running
        memory.Store32(globals + 1404, SingleBits(time));
        memory.Store8(globals + 1392, 1);
        return ctx.r3.u32;
    }
    // At once. There is only something to do when it isn't 1
    double difference = ppc::Abs(objects::Single(f - one));
    memory.Store32(globals + 1396, SingleBits(f));
    memory.Store32(globals + 1404, SingleBits(zero));
    double epsilon = Real(memory, kRealEpsilon);
    memory.Store8(globals + 1392, (difference < epsilon) ? 0 : 1);
    return ctx.r3.u32;
})
