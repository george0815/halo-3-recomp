// Values of objects that change bit by bit, and a flag of two animations.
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
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kObjects = 168;
    constexpr uint32_t kGameTime = 188;  // TLS 188: +8 real, +12 game time
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kRealTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kRealFloor = 0x82022DB8;  // 0.4
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealMinusTenth = 0x8273A1C0;  // -0.1
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kAttachmentSets = 0x828C425C;  // the physics bodies, 144 bytes each

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }
    uint32_t Object(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle)
    {
        uint32_t data = memory.Load32(objects::TlsSlot(ctx, kObjects) + kDataOffset);
        return memory.Load32(data + ((handle << 4) & 0x000FFFF0) + 12);
    }
}

// Tells an animation to come to its end, or not to. There can be two, one that comes and one that fades out.
//   In:  r3 channel {+0 this one, +52 the other: +50 flags}; r4 1 set, 0 clear
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820ED108, linked_flag_set, {
    uint32_t record = ctx.r3.u32;
    bool on = (ctx.r4.u32 & 0xFF) != 0;
    StoreOverlay memory(stores);
    // Is there an animation that plays?
    auto live = [&](uint32_t block) {
        return memory.Load8(block + 17) != 0 && memory.Load32(block + 0) != 0xFFFFFFFF && memory.Load16(block + 10) < 32768;
    };
    // Only some animations have this flag
    auto set = [&](uint32_t block) {
        if (!live(block) || (memory.Load16(block + 12) & 1) == 0)
            return;
        uint8_t flags = memory.Load8(block + 50);
        memory.Store8(block + 50, on ? uint8_t(flags | 1) : uint8_t(flags & 0xFE));
    };
    uint32_t linked = record + 52;
    set(linked);
    // Clearing: the first one only if there is no second
    if (!on && live(linked))
        return record;
    set(record);
    return record;
})

// Lets a value go to a goal bit by bit, by at most 0.1 per tick: how strongly something hovers, by how many of its
// engines touch the ground.
//   In:  r3 record {+0 object, +4 definition, +276 a byte for each engine}; r4 where the value is, is changed
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82366C70, fade_toward_occupancy, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t owner = ctx.r3.u32, value = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    uint32_t object = Object(memory, ctx, memory.Load32(owner + 0));
    uint32_t definition = memory.Load32(owner + 4);
    // How upright is it? At least 0.4
    double base = Real(memory, object + 116);
    uint32_t capBits = memory.Load32(object + 684);
    double cap = Real(memory, object + 684);
    double floor = Real(kRealFloor);
    if (base < floor)
        base = floor;
    // Which part of the engines has something under it?
    int32_t count = int32_t(memory.Load32(definition + 60));
    double zero = Real(kRealZero);
    double fill = zero;
    if (count > 0)
    {
        if (uint32_t(count) > kMaximumSteps)
            return std::nullopt;
        // Count them; each has 172 bytes
        int32_t occupied = 0;
        for (int32_t i = 0; i < count; i++)
            if (memory.Load8(owner + 276 + 172 * uint32_t(i)) != 0)
                occupied++;
        // The original leaves its numbers on the stack; so do we
        stores.Store64(sp - 16, uint64_t(int64_t(occupied)));
        stores.Store64(sp - 8, uint64_t(int64_t(count)));
        fill = Single(Single(double(int64_t(occupied))) / Single(double(int64_t(count))));
    }
    // Both together; and not more than the object's own limit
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
    // Go nearer to it, but only by 0.1
    double d = Single(cap - current);
    double step = Real(kRealTenth);
    // Too far to do it at once, up or down
    if (d > step)
        memory.Store32(value, SingleBits(current + step));
    else if (d < Real(kRealMinusTenth))
        memory.Store32(value, SingleBits(current - step));
    else
        // Near enough: take it as it is
        memory.Store32(value, capBits);
    return owner;
})

// Lets the joints of somebody who has just died get stiff bit by bit (or loose), so that they fall softly.
//   In:  r3 biped {+160 physics body, +1218 how it moves, +1268 since when}
//   Out: r3 as it came
// (name after what it does)
H3_REPLACE_STORES(82387330, ragdoll_update_joints, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t object = Object(memory, ctx, ctx.r3.u32);
    // Only when the physics engine moves it
    if (memory.Load8(object + 1218) != 3)
        return ctx.r3.u32;
    uint32_t handle = memory.Load32(object + 160);
    if (handle == 0xFFFFFFFF)
        return ctx.r3.u32;
    uint32_t set = memory.Load32(memory.Load32(kAttachmentSets) + kDataOffset) + (handle & 0xFFFF) * 144;
    if (((memory.Load32(set + 4) >> 8) & 1) == 0)
        return ctx.r3.u32;
    // How long ago was it? 0.8 per second, from 0 to 1
    uint32_t tick = memory.Load32(object + 1268);
    double one = Real(kRealOne);
    double scale = one;
    if (tick != 0xFFFFFFFF)
    {
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t elapsed = int32_t(memory.Load32(time + 12) - tick);
        double rate = Real(memory, time + 8);
        // The original leaves its numbers on the stack; so do we
        stores.Store64(ctx.r1.u32 - 16, uint64_t(int64_t(elapsed)));
        double f = Single(Single(double(int64_t(elapsed))) * rate);
        f = Single(f * Real(kRealFourFifths));
        double zero = Real(kRealZero);
        if (f > zero)
            scale = f < one ? f : one;
        else
            scale = zero;
    }
    // The same for all its joints: one kind has one number for this, another three
    uint32_t bits = SingleBits(scale);
    for (int32_t i = 0; i < int32_t(memory.Load32(set + 120)); i++)
    {
        if (uint32_t(i) > kMaximumSteps)
            return std::nullopt;
        // The joint itself is two steps away from its entry
        uint32_t entry = memory.Load32(set + 116) + 12 * uint32_t(i);
        int32_t kind = int8_t(memory.Load8(entry + 1));
        // One number
        if (kind == 1)
        {
            uint32_t target = memory.Load32(memory.Load32(entry + 8) + 12);
            memory.Store32(target + 204, bits);
        }
        // Three numbers, one for each direction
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
