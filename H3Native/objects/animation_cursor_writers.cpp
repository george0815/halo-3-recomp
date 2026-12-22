// Where something is in its animation, and the events of an animation (a step is heard, a shell falls out).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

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

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kScaleGuard = 0x827C8898;  // whether that factor is worked out
    constexpr uint32_t kScaleValue = 0x827C8894;  // a factor, worked out the first time
    constexpr uint32_t kScaleInitial = 0x8200099C;  // 8192.0

    // Bounds for loops the originals don't bound (garbage counts).
    constexpr uint32_t kMaxSearchSteps = 64;
    constexpr uint32_t kMaxCursorSteps = 1u << 17;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // What the original function leaves on the stack: its registers from "first" on, and the return address
    void SaveGprLr(GuestStores& stores, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            stores.Store64(ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        stores.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // Finds an entry in a sorted table: look in the middle, then go on in the half where it has to be. 0 when
    // there is none
    std::optional<uint32_t> SearchByKey(const StoreOverlay& memory, uint32_t table, int32_t key, uint32_t stride)
    {
        uint32_t found = 0;
        // The list is in order: look in the middle, and go on in the half where it must be
        int32_t low = 0;
        int32_t high = int32_t(memory.Load32(table) - 1);
        bool last = false;
        for (uint32_t steps = 0; !last && !(high < low); steps++)
        {
            if (steps >= kMaxSearchSteps)
                return std::nullopt;
            int32_t sum = int32_t(uint32_t(high) + uint32_t(low));
            uint32_t entries = memory.Load32(table + 4);
            // Only one is left
            last = uint32_t(high) - uint32_t(low) == 0;
            // Look in the middle, and go on in the half where it has to be
            int32_t mid = sum >> 1;
            uint32_t entry = uint32_t(mid) * stride + entries;
            // The list is sorted, so half of what is left can be skipped every time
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

// Sets where something is in its animation, as a part of the whole.
//   In:  r3 cursor {+0 now, +2 before, +4 and +6 rest, +9 a flag}; f1 where, 0 to 1
//   Out: f1 as it is used: kept between 0 and 1
// (name unconfirmed)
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
    // Keep it between 0 and 1
    if (f1 > low)
    {
        double high = Real(kRealOne);
        if (!(f1 < high))
            f1 = high;
    }
    else
        f1 = low;
    // It is stored as 0 to 8192. The first call sets this number up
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
    // The original leaves its numbers on the stack; so do we
    stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(quantized)));
    stores.Store16(cursor + 0, uint16_t(uint32_t(quantized)));
    return f1;
})

// Goes on to the next of the sounds (or the like) that a kind of event has. First those of this kind, then those that
// are for all (200).
//   In:  r3 owner {+92 table: for each kind a list}; r4 cursor {+0 and +4 what was found, +8 which one, +10 0 this
//        kind, 1 all, +12 kind}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(8210F2F8, animation_event_cursor_next, {
    uint32_t owner = ctx.r3.u32, cursor = ctx.r4.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    SaveGprLr(stores, ctx, 27);
    stores.Store32(sp - 128, sp);
    StoreOverlay memory(stores);
    auto pass = [&] { return int32_t(int16_t(memory.Load16(cursor + 10))); };
    int32_t index = int32_t(int16_t(memory.Load16(cursor + 8))) + 1;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps >= kMaxCursorSteps)
            return std::nullopt;
        // Both are done
        if (pass() >= 2)
            return 0;
        uint32_t entry = 0;
        for (;;)
        {
            int32_t kind = pass();
            if (uint32_t(kind) <= 1)
            {
                // Find the list
                int32_t key = kind == 0 ? int32_t(memory.Load32(cursor + 12)) : 200;
                memory.Store32(sp - 136, uint32_t(ctx.r4.u64 >> 32));
                memory.Store32(sp - 132, ctx.r4.u32);
                std::optional<uint32_t> found = SearchByKey(memory, owner + 92, key, 40);
                if (!found)
                    return std::nullopt;
                entry = *found;
            }
            if (entry != 0)
                break;
            // There is none: on to the second one, from the beginning
            memory.Store16(cursor + 10, uint16_t(uint32_t(kind + 1)));
            index = 0;
            if (pass() >= 2)
                return 0;
            if (++steps >= kMaxCursorSteps)
                return std::nullopt;
        }
        // Is there another one in the list?
        if (index < int32_t(memory.Load32(entry + 16)))
        {
            uint32_t item = memory.Load32(entry + 20) + uint32_t(index) * 8;
            memory.Store32(cursor + 0, memory.Load32(item + 0));
            uint32_t second = memory.Load32(item + 4);
            memory.Store16(cursor + 8, uint16_t(uint32_t(index)));
            memory.Store32(cursor + 4, second);
            return 1;
        }
        // No: on to the second one
        memory.Store16(cursor + 10, uint16_t(memory.Load16(cursor + 10) + 1));
    }
})
