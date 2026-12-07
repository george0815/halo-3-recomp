// Animation cursor writers (docs/ROADMAP.md 6.4 simulation, animation): a
// fraction quantized into a cursor's u16 (lazy global scale, as
// 820F0868's) and a two-pass event cursor over binary-searched tables,
// decompiled as H3_REPLACE_STORES(_DOUBLE) (replace.h). 8210F2F8 calls the
// pure leaf 820E8850 (binary search by word key), inlined here with its
// red-zone save; no body calls anything. 822FD460 declines when the host
// is in flush mode (ppc::FlushModeOn). Reads that follow a store go
// through a StoreOverlay; known stack writes are recorded. Names are
// guesses ("name unconfirmed").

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
    using h3::native::GuestStores;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    // lis -32254 (0x82020000) + 8700: 1.0; + 9500: 0.0.
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    // lis -32131 (0x827D0000) - 30568 / - 30572: the lazy scale's guard
    // word (bit 0) and value; lis -32256 (0x82000000) + 2460: its initial
    // value (8192.0).
    constexpr uint32_t kScaleGuard = 0x827C8898;
    constexpr uint32_t kScaleValue = 0x827C8894;
    constexpr uint32_t kScaleInitial = 0x8200099C;

    // Bounds for loops the originals don't bound (garbage counts).
    constexpr uint32_t kMaxSearchSteps = 64;
    constexpr uint32_t kMaxCursorSteps = 1u << 17;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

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

    // 820E8850: table +0 s32 count, +4 entries (stride bytes, s32 key at
    // +0); binary search (signed keys, mid = (low + high) >> 1, the last
    // step when high == low) -> the entry or 0. nullopt past the step cap.
    std::optional<uint32_t> SearchByKey(const StoreOverlay& memory, uint32_t table, int32_t key, uint32_t stride)
    {
        uint32_t found = 0;
        int32_t low = 0;
        int32_t high = int32_t(memory.Load32(table) - 1);
        bool last = false;
        for (uint32_t steps = 0; !last && !(high < low); steps++)
        {
            if (steps >= kMaxSearchSteps)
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
}

// animation_cursor_set_fraction(r3 cursor, f1 fraction) -> f1 clamped:
// u16 +2 = u16 +0, u16 +4 / +6 = 0, byte +9 = 0; f1 clamped to [0.0, 1.0]
// (NaN -> 0.0); u16 +0 = the low half of fctiwz(single(scale x f1)), the
// scale lazily set from 8192.0 (guard 0x827C8898 bit 0, value
// 0x827C8894). The fctiwz double goes through -16(r1): recorded. f1 is
// returned clamped as the original leaves it (name unconfirmed).
H3_REPLACE_STORES_DOUBLE(822FD460, animation_cursor_set_fraction, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t cursor = ctx.r3.u32;
    stores.Store16(cursor + 2, objects::Load16(cursor + 0));
    stores.Store16(cursor + 4, 0);
    stores.Store16(cursor + 6, 0);
    stores.Store8(cursor + 9, 0);
    double f1 = ctx.f1.f64;
    double low = Real(kRealZero);
    if (f1 > low)
    {
        double high = Real(kRealOne);
        if (!(f1 < high))
            f1 = high;
    }
    else
        f1 = low;
    uint32_t guard = objects::Load32(kScaleGuard);
    double scale;
    if ((guard & 1) == 0)
    {
        stores.Store32(kScaleGuard, guard | 1);
        stores.Store32(kScaleValue, objects::FloatRegisterBits(objects::Load32(kScaleInitial)));
        scale = Real(kScaleInitial);
    }
    else
        scale = Real(kScaleValue);
    int32_t quantized = ppc::Fctiwz(Single(scale * f1));
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(quantized)));
    stores.Store16(cursor + 0, uint16_t(uint32_t(quantized)));
    return f1;
})

// animation_event_cursor_next(r3 owner, r4 cursor) -> r3 0 / 1: cursor
// +8 s16 index, +10 s16 pass (0: key cursor +12, 1: key 200, searched in
// the owner's +92 table, 40-byte entries, by 820E8850), +0 / +4 the
// result. index + 1 (or 0 after a pass change) below the found entry's +16
// count -> +0 / +4 = the words of its +20 list's 8-byte item, u16 +8 =
// the index, r3 = 1; otherwise the pass advances (a failed search or a
// pass other than 0 / 1 resets the index to 0, a spent entry keeps it)
// until it reaches 2 -> r3 = 0. Frame of 128: __savegprlr_27 and back
// chain, plus 820E8850's std r31 (= r4) at -136 per search (recorded)
// (name unconfirmed).
H3_REPLACE_STORES(8210F2F8, animation_event_cursor_next, {
    uint32_t owner = ctx.r3.u32, cursor = ctx.r4.u32, sp = ctx.r1.u32;
    SaveGprLr(stores, ctx, 27);
    stores.Store32(sp - 128, sp);
    StoreOverlay memory(stores);
    auto pass = [&] { return int32_t(int16_t(memory.Load16(cursor + 10))); };
    int32_t index = int32_t(int16_t(memory.Load16(cursor + 8))) + 1;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps >= kMaxCursorSteps)
            return std::nullopt;
        if (pass() >= 2)
            return 0;
        uint32_t entry = 0;
        for (;;)
        {
            int32_t kind = pass();
            if (uint32_t(kind) <= 1)
            {
                int32_t key = kind == 0 ? int32_t(memory.Load32(cursor + 12)) : 200;
                memory.Store32(sp - 136, uint32_t(ctx.r4.u64 >> 32));  // std r31,-8(r1) in 820E8850
                memory.Store32(sp - 132, ctx.r4.u32);
                std::optional<uint32_t> found = SearchByKey(memory, owner + 92, key, 40);
                if (!found)
                    return std::nullopt;
                entry = *found;
            }
            if (entry != 0)
                break;
            memory.Store16(cursor + 10, uint16_t(uint32_t(kind + 1)));
            index = 0;
            if (pass() >= 2)
                return 0;
            if (++steps >= kMaxCursorSteps)
                return std::nullopt;
        }
        if (index < int32_t(memory.Load32(entry + 16)))
        {
            uint32_t item = memory.Load32(entry + 20) + uint32_t(index) * 8;
            memory.Store32(cursor + 0, memory.Load32(item + 0));
            uint32_t second = memory.Load32(item + 4);
            memory.Store16(cursor + 8, uint16_t(uint32_t(index)));
            memory.Store32(cursor + 4, second);
            return 1;
        }
        memory.Store16(cursor + 10, uint16_t(memory.Load16(cursor + 10) + 1));
    }
})
