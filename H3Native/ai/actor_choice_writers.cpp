// Actor choice writers (docs/ROADMAP.md 6.4 simulation, AI; addresses
// 8250-8257): a firing mode pick from a prop reference's range and the
// unit's kind, and a weighted point table's hit-or-add, decompiled as
// H3_REPLACE_STORES (replace.h). Actors are TLS 92 (2700 bytes), prop
// references TLS 104 (60 bytes). Neither calls anything; 825059D8 saves
// r31 (std -8) and converts through the red zone (-16), recorded. Both
// decline when the host is in flush mode (ppc::FlushModeOn); 825059D8
// also when any input or intermediate is NaN (Batch 30's rule). Reads
// that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActors = 92;      // TLS 92: 2700-byte actors
    constexpr uint32_t kPropReferences = 104;  // TLS 104: 60-byte prop references
    constexpr uint32_t kObjects = 168;    // TLS 168: 16-byte headers, the object at +12
    constexpr uint32_t kActorBytes = 2700;

    // lis -32252 (0x82040000) - 26652 = 0x820397E4 (6.0); lis -32253
    // (0x82030000) - 24156 = 0x8202A1A4 (4.0). lis -32254 (0x82020000) +
    // 9500 = 0x8202251C (0.0); - 800 = 0x820221FC (1.0), + 820 = 0x82022850
    // (10.0), + 7612 = 0x820242D8 (2.0), + 7608 = 0x820242D4 (3.0).
    constexpr uint32_t kRealSix = 0x820397E4;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealThree = 0x820242D4;

    // 825059D8's table: s16 count +0, 20-byte entries from +4 (u16 hits,
    // point, radius); new entries only below 32.
    constexpr int32_t kPointCapacity = 32;
}

// actor_firing_mode_from_range(r3 actor handle, r4 state) -> r3 as it
// came when the actor's prop reference (+1196) is NONE; else state byte
// +48 (read first) and: +48 = 1 when the reference's real +52 is below
// 6.0 (+48 set) or 4.0 (`bge`: NaN -> 0), else 0. The actor's unit
// (+20, TLS 168) word at its s16 +358 offset != 7 -> +1516 = 0, u16
// +1512 = 3. Else +48 set -> u16 +1512 = 4, +1516 = 2; else byte +1836
// set with u16 +1828 == 1 -> 0 / 3 as before, else +1516 = 2, u16 +1512
// = 2 (name unconfirmed).
H3_REPLACE_STORES(82572978, actor_firing_mode_from_range, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t state = ctx.r4.u32;
    StoreOverlay memory(stores);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return ctx.r3.u32;
    uint8_t previous = memory.Load8(state + 48);
    uint32_t prop = memory.Load32(objects::TlsSlot(ctx, kPropReferences) + kDataOffset) + (reference & 0xFFFF) * 60;
    double limit = double(memory.LoadFloat(previous != 0 ? kRealSix : kRealFour));
    double range = double(memory.LoadFloat(prop + 52));
    memory.Store8(state + 48, range < limit ? 1 : 0);
    uint32_t header = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset) + ((memory.Load32(actor + 20) << 4) & 0x000FFFF0);
    uint32_t unit = memory.Load32(header + 12);
    int32_t offset = int16_t(memory.Load16(unit + 358));
    auto pick = [&](uint32_t mode, uint16_t kind) {
        memory.Store32(actor + 1516, mode);
        memory.Store16(actor + 1512, kind);
    };
    if (memory.Load32(uint32_t(offset) + unit) != 7)
    {
        pick(0, 3);
        return previous;
    }
    if (memory.Load8(state + 48) != 0)
    {
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 2);
        return previous;
    }
    uint32_t again = memory.Load32(objects::TlsSlot(ctx, kActors) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kActorBytes;
    if (memory.Load8(again + 1836) != 0 && memory.Load16(again + 1828) == 1)
        pick(0, 3);
    else
        pick(2, 2);
    return previous;
})

// weighted_point_add(r3 table, r4 point, f1 radius) -> r3 as it came:
// std r31 -8 (recorded). For each entry: d = single(sqrt(dy^2 + dx^2 +
// dz^2)) (single steps, fmadds); d < 1.0 -> weight 1.0; d at or past the
// radius (+16) -> 0.0; else w = single(single(hits) / d) x 10.0 (hits
// through std -16, recorded) clamped to [0, 1] (NaN -> 0.0). The first
// entry with the largest weight above 0.0 (`ble`) gets u16 hits + 1;
// none -> count below 32: count + 1, the new entry's hits = 1, point
// copied (words), radius = min(single(f1 x 2.0), 3.0) (`ble`: NaN
// stays). Counts past 32 decline (name unconfirmed).
H3_REPLACE_STORES(825059D8, weighted_point_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t table = ctx.r3.u32, point = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint16_t countBits = memory.Load16(table);
    int32_t count = int16_t(countBits);
    if (count > kPointCapacity)
        return std::nullopt;
    double zero = real(kRealZero), best = zero;
    int32_t chosen = -1;
    if (count > 0)
    {
        double x = real(point + 0), y = real(point + 4), z = real(point + 8);
        double one = real(kRealOne), ten = real(kRealTen);
        if (std::isnan(x) || std::isnan(y) || std::isnan(z))
            return std::nullopt;
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = table + 4 + uint32_t(i) * 20;
            double dy = Single(real(entry + 8) - y);
            double dx = Single(real(entry + 4) - x);
            double dz = Single(real(entry + 12) - z);
            double sum = Single(dy * dy);
            sum = Single(dx * dx + sum);
            sum = Single(dz * dz + sum);
            double distance = Single(std::sqrt(sum));
            if (std::isnan(dx) || std::isnan(dy) || std::isnan(dz) || std::isnan(distance))
                return std::nullopt;
            double weight = zero;
            if (distance < one)
                weight = one;
            else
            {
                double radius = real(entry + 16);
                if (std::isnan(radius))
                    return std::nullopt;
                if (distance < radius)
                {
                    int64_t hits = int16_t(memory.Load16(entry));
                    memory.Store32(sp - 16, uint32_t(uint64_t(hits) >> 32));
                    memory.Store32(sp - 12, uint32_t(hits));
                    double ratio = Single(Single(double(hits)) / distance);
                    weight = Single(ratio * ten);
                    if (std::isnan(ratio) || std::isnan(weight))
                        return std::nullopt;
                    if (weight > zero && !(weight < one))
                        weight = one;
                    else if (!(weight > zero))
                        weight = zero;
                }
            }
            if (weight > best)
            {
                chosen = i;
                best = weight;
            }
        }
    }
    if (chosen != -1)
    {
        uint32_t entry = table + uint32_t(chosen) * 20;
        memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) + 1));
        return table;
    }
    if (countBits >= uint32_t(kPointCapacity))
        return table;
    double scaled = Single(ctx.f1.f64 * real(kRealTwo));
    if (std::isnan(scaled))
        return std::nullopt;
    memory.Store16(table, uint16_t(count + 1));
    uint32_t entry = table + uint32_t(count) * 20;
    memory.Store16(entry + 4, 1);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(entry + 8 + o, memory.Load32(point + o));
    uint32_t bits = scaled > real(kRealThree) ? FloatRegisterBits(memory.Load32(kRealThree)) : SingleBits(scaled);
    memory.Store32(entry + 20, bits);
    return table;
})
