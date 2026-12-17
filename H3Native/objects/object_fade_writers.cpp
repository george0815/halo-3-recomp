// Object fade and flag writers (docs/ROADMAP.md 6.4 objects; addresses
// 820E-8238): a pair of linked flag bits, a stepped approach toward an
// occupancy-scaled target, and a timed scale written to an object's
// attachments, decompiled as H3_REPLACE_STORES (replace.h). Objects are
// TLS 168 (16-byte headers: the object at +12 of data +68 + 16 index).
// None of them calls anything (the conversions go through the red zone:
// recorded). Float natives decline when the host is in flush mode
// (ppc::FlushModeOn); their stored reals are either copies or results of
// finite operands (NaN inputs only reach compares or copies), so no NaN
// is generated. Loops whose counts are read from memory decline past a
// cap. Reads that follow a store go through a StoreOverlay. Names are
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
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kObjects = 168;
    constexpr uint32_t kGameTime = 188;  // TLS 188: +8 real, +12 game time
    constexpr uint32_t kMaximumSteps = 1u << 16;

    // lis -32254 (0x82020000) + 11708 = 0x82022DBC (0.1, the step); - 4 =
    // 0x82022DB8 (0.4, the floor); - 2208 = 0x8202251C (0.0). lis -32140
    // (0x82740000) - 24128 = 0x8273A1C0 (-0.1). 0x8202251C - 800 =
    // 0x820221FC (1.0), - 12 = 0x82022510 (0.8). lis -32116 (0x828C0000) +
    // 16988 = 0x828C425C (a data array: 144-byte elements).
    constexpr uint32_t kRealTenth = 0x82022DBC;
    constexpr uint32_t kRealFloor = 0x82022DB8;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealMinusTenth = 0x8273A1C0;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealFourFifths = 0x82022510;
    constexpr uint32_t kAttachmentSets = 0x828C425C;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Object(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        uint32_t data = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset);
        return memory.Load32(data + ((handle << 4) & 0x000FFFF0) + 12);
    }
}

// linked_flag_set(r3 record, r4 on) -> r3 as it came. A block is live
// when byte +17 != 0, word +0 != NONE and u16 +10 < 0x8000. The linked
// block at +52 (live, u16 +12 bit 0) gets byte +50 bit 0 = on; with on
// clear and that block live, nothing more; else the record's own block
// (live, bit 0 of u16 +12) gets byte +50 bit 0 = on (name unconfirmed).
H3_REPLACE_STORES(820ED108, linked_flag_set, {
    uint32_t record = ctx.r3.u32;
    bool on = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    auto live = [&](uint32_t block) {
        return memory.Load8(block + 17) != 0 && memory.Load32(block + 0) != 0xFFFFFFFF && memory.Load16(block + 10) < 32768;
    };
    auto set = [&](uint32_t block) {
        if (!live(block) || (memory.Load16(block + 12) & 1) == 0)
            return;
        uint8_t flags = memory.Load8(block + 50);
        memory.Store8(block + 50, on ? uint8_t(flags | 1) : uint8_t(flags & 0xFE));
    };
    uint32_t linked = record + 52;
    set(linked);
    if (!on && live(linked))
        return record;
    set(record);
    return record;
})

// fade_toward_occupancy(r3 owner, r4 value) -> r3 as it came. Object (r3
// +0 handle): base = max(+116, 0.4) (`bge`: NaN kept), cap = +684; fill =
// occupied / count of the definition's (r3 +4) +60 slots (bytes at r3
// +276, stride 172; std at -16 / -8, recorded) or 0.0; target =
// single(fill x base) > 0 ? it : 0.0 (`ble`); cap = target when target <
// cap (`bge`). d = single(cap - *r4): d > 0.1 -> *r4 = single(*r4 + 0.1);
// d < -0.1 -> *r4 = single(*r4 - 0.1); else *r4 = cap (copied) (name
// unconfirmed).
H3_REPLACE_STORES(82366C70, fade_toward_occupancy, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, value = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t object = Object(memory, ctx, memory.Load32(owner + 0));
    uint32_t definition = memory.Load32(owner + 4);
    double base = Real(memory, object + 116);
    uint32_t capBits = memory.Load32(object + 684);
    double cap = Real(memory, object + 684);
    double floor = Real(kRealFloor);
    if (base < floor)
        base = floor;
    int32_t count = int32_t(memory.Load32(definition + 60));
    double zero = Real(kRealZero);
    double fill = zero;
    if (count > 0)
    {
        if (uint32_t(count) > kMaximumSteps)
            return std::nullopt;
        int32_t occupied = 0;
        for (int32_t i = 0; i < count; i++)
            if (memory.Load8(owner + 276 + 172 * uint32_t(i)) != 0)
                occupied++;
        stores.Store64(sp - 16, uint64_t(int64_t(occupied)));
        stores.Store64(sp - 8, uint64_t(int64_t(count)));
        fill = Single(Single(double(int64_t(occupied))) / Single(double(int64_t(count))));
    }
    double target = Single(fill * base);
    double clamped = target > zero ? target : zero;
    if (clamped < cap)
    {
        cap = clamped;
        capBits = SingleBits(clamped);
    }
    else
    {
        capBits = FloatRegisterBits(capBits);
    }
    double current = Real(memory, value);
    double d = Single(cap - current);
    double step = Real(kRealTenth);
    if (d > step)
        memory.Store32(value, SingleBits(current + step));
    else if (d < Real(kRealMinusTenth))
        memory.Store32(value, SingleBits(current - step));
    else
        memory.Store32(value, capBits);
    return owner;
})

// attachment_scale_update(r3 object handle) -> r3 as it came. Object byte
// +1218 == 3 and +160 a handle into 0x828C425C's data (144 bytes) whose +4
// has bit 0x100: scale = 1.0, or with +1268 a tick: clamp(single(single(
// single(game time - tick) x TLS 188 +8) x 0.8)) to [0, 1] (`ble` / `bge`:
// NaN -> 0; std -16 recorded). Its +120 entries (12 bytes at +116): s8
// +1 == 1 -> (+8)'s +12 object +204 = scale; == 2 -> +268 / +288 / +308
// (name unconfirmed).
H3_REPLACE_STORES(82387330, attachment_scale_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    if (memory.Load8(object + 1218) != 3)
        return ctx.r3.u32;
    uint32_t handle = memory.Load32(object + 160);
    if (handle == 0xFFFFFFFF)
        return ctx.r3.u32;
    uint32_t set = memory.Load32(memory.Load32(kAttachmentSets) + kDataOffset) + (handle & 0xFFFF) * 144;
    if (((memory.Load32(set + 4) >> 8) & 1) == 0)
        return ctx.r3.u32;
    uint32_t tick = memory.Load32(object + 1268);
    double one = Real(kRealOne);
    double scale = one;
    if (tick != 0xFFFFFFFF)
    {
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t elapsed = int32_t(memory.Load32(time + 12) - tick);
        double rate = Real(memory, time + 8);
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(elapsed)));
        double f = Single(Single(double(int64_t(elapsed))) * rate);
        f = Single(f * Real(kRealFourFifths));
        double zero = Real(kRealZero);
        if (f > zero)
            scale = f < one ? f : one;
        else
            scale = zero;
    }
    uint32_t bits = SingleBits(scale);
    for (int32_t i = 0; i < int32_t(memory.Load32(set + 120)); i++)
    {
        if (uint32_t(i) > kMaximumSteps)
            return std::nullopt;
        uint32_t entry = memory.Load32(set + 116) + 12 * uint32_t(i);
        int32_t kind = int8_t(memory.Load8(entry + 1));
        if (kind == 1)
        {
            uint32_t target = memory.Load32(memory.Load32(entry + 8) + 12);
            memory.Store32(target + 204, bits);
        }
        else if (kind == 2)
        {
            uint32_t target = memory.Load32(memory.Load32(entry + 8) + 12);
            memory.Store32(target + 268, bits);
            memory.Store32(target + 288, bits);
            memory.Store32(target + 308, bits);
        }
    }
    return ctx.r3.u32;
})
