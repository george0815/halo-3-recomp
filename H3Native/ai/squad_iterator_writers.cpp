// The next member of a squad iterator, an actor's alertness level and the
// next sector on a path's edge (docs/ROADMAP.md 6.4 simulation, AI;
// addresses 820A-820C), decompiled as H3_REPLACE_STORES (replace.h). The
// callees store only to their stack or an output given in a GuestFrame;
// they are called (guest_call.h). Frames are recorded (cseries/
// call_frame.h). Float natives turn flush mode off. Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209E680);  // structure bsp by index
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820B5108);  // exp
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820B7EB8);  // how near an actor has to come
PPC_EXTERN_FUNC(sub_820C4E80);  // marker_points_vector
PPC_EXTERN_FUNC(sub_820CC0C0);  // a squad's group by the two indices
PPC_EXTERN_FUNC(sub_820CC120);  // whether a group is of a kind
PPC_EXTERN_FUNC(sub_820E9A90);  // an actor kind's properties
PPC_EXTERN_FUNC(sub_8250B318);  // whether a sector is blocked
PPC_EXTERN_FUNC(sub_82528858);  // a link's other side

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 11712 0.5; lis
    // -32253 + 15296 0.25; lis -32256 + 3044; lis -32131 (0x827D0000) -
    // 2556 the globals, - 248 the scenario.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealQuarter = 0x82033BC0;
    constexpr uint32_t kDecay = 0x82000BE4;
    constexpr uint32_t kLeastLength = 0x8202490C;  // + 18700: 0.0001
    constexpr uint32_t kAheadPart = 0x8202B128;    // lis -32253 - 20184
    constexpr uint32_t kGlobals = 0x827CF604;
    constexpr uint32_t kScenario = 0x827CFF08;
}

// squad_iterator_next(r3 iterator) -> the group's index, NONE at the end
// (u16 +6): kind (s16 +0) 1: the members of a TLS 132 element (u16 +2, 176
// bytes; pairs at +52, count s8 +50), 2: a task list's (+24, 10 bytes) of
// the mask s16 +12, 3: a squad's (u16 +10) groups; filtered by s16 +14. It
// leaves the group in u16 +4 and the squad in +10. Saves r27-r31, a
// 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(820CBDB0, squad_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t iterator = ctx.r3.u32, scenario = memory.Load32(kScenario);
    auto half = [&](uint32_t address) { return int32_t(int16_t(memory.Load16(address))); };
    PushFrame(memory, ctx, 27, 128);
    int32_t kind = half(iterator), filter = half(iterator + 14);
    auto finish = [&](uint32_t group) {
        memory.Store16(iterator + 4, uint16_t(group));
        return group;
    };
    auto advance = [&](int32_t count) {
        int32_t next = int16_t(uint16_t(memory.Load16(iterator + 6) + 1));
        memory.Store16(iterator + 6, next < count ? uint16_t(next) : 0xFFFF);
    };
    for (uint32_t steps = 0; memory.Load16(iterator + 6) != 0xFFFF; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        int32_t index = half(iterator + 6);
        if (kind == 1)
        {
            uint32_t element = memory.Load32(objects::TlsSlot(ctx, 132) + 68) + memory.Load16(iterator + 2) * 176;
            uint32_t group = memory.Load16(element + uint32_t(index * 4) + 54), squad = memory.Load16(element + uint32_t(index * 4) + 52);
            uint32_t squadAt = memory.Load32(scenario + 924) + squad * 64;
            if (int16_t(group) < 0 || int16_t(group) >= int32_t(memory.Load32(squadAt + 52)))
            {
                memory.Store16(iterator + 6, 0xFFFF);
                return finish(kNone);
            }
            advance(int8_t(memory.Load8(element + 50)));
            uint32_t flags = memory.Load32(memory.Load32(squadAt + 56) + group * 108 + 32);
            if ((filter == 1 && (flags & 1) == 0) || (filter == 2 && (flags & 8) == 0))
                continue;
            memory.Store16(iterator + 10, uint16_t(squad));
            return finish(group);
        }
        if (kind == 2)
        {
            uint32_t list = memory.Load32(iterator + 24), entry = memory.Load32(list + 4) + uint32_t(index * 10);
            memory.Store16(iterator + 8, uint16_t(index));
            advance(int32_t(memory.Load32(list)));
            uint32_t squad = memory.Load16(entry + 6), group = memory.Load16(entry + 8), wanted = memory.Load32(iterator + 16);
            if ((objects::ShiftBit(uint32_t(half(entry))) & uint32_t(half(iterator + 12))) == 0)
                continue;
            uint32_t groupAt = Call(ctx, base, sub_820CC0C0, squad, group);
            if (groupAt == 0 || (Call(ctx, base, sub_820CC120, uint32_t(filter) & 0xFFFF, groupAt) & 0xFF) == 0)
                continue;
            if (wanted != kNone && (uint32_t(half(entry + 4)) & objects::ShiftBit(wanted)) == 0)
                continue;
            if (memory.Load8(iterator + 20) != 0 && (memory.Load16(entry + 2) & 1) == 0)
                continue;
            memory.Store16(iterator + 10, uint16_t(squad));
            return finish(group);
        }
        uint32_t squadAt = memory.Load32(scenario + 924) + memory.Load16(iterator + 10) * 64;
        uint32_t groupAt = memory.Load32(squadAt + 56) + uint32_t(index * 108);
        advance(int32_t(memory.Load32(squadAt + 52)));
        if (groupAt != 0 && (Call(ctx, base, sub_820CC120, uint32_t(filter) & 0xFFFF, groupAt) & 0xFF) != 0)
            return finish(uint32_t(index) & 0xFFFF);
    }
    return finish(kNone);
})

// actor_alertness_update(r3 actor): the wanted level (+1428) from the
// globals' table (+204) by the actor's state (s16 +1178: 9 to 12, and 13 up
// by how near (+1012) and for how long (+1016) its target is); +1432 goes
// toward it, up in a quarter of the time; u16 +768 = 4, 3 or 1 by s16 +770.
// Saves r30 / r31, a 112-byte frame. Result: the r3 the last call leaves
// (name unconfirmed).
H3_REPLACE_STORES(820AFBC8, actor_alertness_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t result = ctx.r3.u32, actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (result & 0xFFFF) * 2700;
    uint32_t frame = PushFrame(memory, ctx, 30, 112), globals = memory.Load32(kGlobals);
    double zero = real(kRealZero);
    uint32_t level = memory.Load32(kRealZero);
    if (globals != 0 && int32_t(memory.Load32(globals + 200)) > 0)
    {
        uint32_t table = memory.Load32(globals + 204);
        int32_t state = int16_t(memory.Load16(actor + 1178));
        if (state >= 13)
        {
            double near = real(kRealQuarter), soon = near, distance = real(actor + 1012);
            result = Call(ctx, base, sub_820E9A90, memory.Load32(actor + 92));
            if (result != 0)
            {
                near = real(result + 96) > zero ? real(result + 96) : near;
                soon = real(result + 92) > zero ? real(result + 92) : soon;
            }
            level = memory.Load32(table + (distance > near ? 56 : distance > zero ? 52 : real(actor + 1016) > soon ? 48 : 44));
        }
        else if (state >= 9)
            level = memory.Load32(table + uint32_t(state - 9) * 8 + 12);
    }
    memory.Store32(actor + 1428, FloatRegisterBits(level));
    double wanted = real(actor + 1428), current = real(actor + 1432);
    double rate = Single(double(int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)))), half = real(kRealHalf);
    if (std::isnan(wanted) || std::isnan(current))
        return std::nullopt;
    int32_t ticks = objects::TruncateToInt32(wanted > current ? Single(rate * real(kRealQuarter) + half) : Single(rate + half));
    Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
    ctx.f1.f64 = Single(real(kDecay) / Single(double(ticks)));
    Call(ctx, base, sub_820B5108, result);
    double part = Single(real(kRealOne) - Single(ctx.f1.f64)), value = Single(Single(wanted - current) * part + current);
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(actor + 1432, SingleBits(value));
    int32_t combat = int16_t(memory.Load16(actor + 770));
    memory.Store16(actor + 768, combat >= 2 ? 4 : combat >= 1 ? 3 : 1);
    return result;
})

// path_edge_cross(r3 bsp, r4 edge, r5 sector, r6 blocking flags, r7, r8
// from, r9 direction; caller's +84 out sector, +92 out bsp, +103 side, +108
// / +116 the edge's ends, +124 out step): the sector on the edge's other
// side (through a link with flag 0x1000, else u16 +12 / +14 by the side the
// sector or a split's parent is on), and the step {byte blocked, +4 point
// when parallel, +16 sector, +20 r7, +24 how far along the direction the
// edge is, at least 0.0}. Saves r22-r31, a 192-byte frame. Result: the r3
// the last call leaves (name unconfirmed).
H3_REPLACE_STORES(820CED68, path_edge_cross, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, bsp = ctx.r3.u32, edge = ctx.r4.u32, sector = ctx.r5.u32, mask = ctx.r6.u32, other = ctx.r7.u32;
    uint32_t from = ctx.r8.u32, direction = ctx.r9.u32, result = bsp;
    uint32_t outSector = memory.Load32(sp + 84), outBsp = memory.Load32(sp + 92), step = memory.Load32(sp + 124);
    // Recordings don't hold stack arguments, replays find old words there.
    for (uint32_t pointer : { outSector, outBsp, step, memory.Load32(sp + 116), memory.Load32(sp + 108) })
        if ((pointer & 3) != 0 || pointer < 0x40000000 || pointer >= 0xE0000000)
            return std::nullopt;
    uint32_t link = memory.Load16(edge + 6), found = kNone;
    PushFrame(memory, ctx, 22, 192);
    memory.Store32(sp + 36, sector);
    if ((memory.Load16(edge + 4) & 0x1000) != 0)
    {
        GuestFrame buffer(ctx, base, 16);
        if (link != 0xFFFF)
        {
            result = Call(ctx, base, sub_82528858, sector >> 16, uint32_t(int32_t(int16_t(uint16_t(link)))), buffer.Address(0),
                buffer.Address(8), buffer.Address(4));
            uint32_t otherBsp = objects::Load16(buffer.Address(0)), otherSector = objects::Load32(buffer.Address(4));
            if ((result & 0xFF) != 0 && otherBsp != 0xFFFF && otherSector != kNone && otherSector != 0xFFFF)
            {
                result = bsp = Call(ctx, base, sub_8209E680, otherBsp);
                if ((otherSector & 0xFFFF) != 0xFFFF)
                    found = otherBsp << 16 | (otherSector & 0xFFFF);
            }
        }
    }
    else
    {
        bool second = memory.Load8(sp + 103) == 0;
        uint32_t split = memory.Load32(bsp + 76) + uint32_t(int32_t(int16_t(uint16_t(link))) * 20);
        if (link != 0xFFFF && memory.Load16(split) == 0)
        {
            edge = memory.Load32(bsp + 16) + memory.Load32(split + 4) * 16;
            second = memory.Load16(edge + 14) != (sector & 0xFFFF);
        }
        uint32_t next = memory.Load16(edge + (second ? 14 : 12));
        if (next != 0xFFFF)
            found = (sector & 0xFFFF0000) | next;
    }
    memory.Store32(outBsp, bsp);
    memory.Store16(outSector, uint16_t(found >> 16));
    memory.Store16(outSector + 2, uint16_t(found));
    bool blocked = true;
    if ((found & 0xFFFF) != 0xFFFF)
    {
        int32_t flags = int16_t(memory.Load16(memory.Load32(bsp + 4) + uint32_t(int32_t(int16_t(uint16_t(found))) * 8)));
        if ((flags & 0x8001) != 0)
        {
            blocked = false;
            if ((flags & 2) != 0)
            {
                result = Call(ctx, base, sub_8250B318, found >> 16, bsp);
                blocked = (result & 0xFF) != 0;
            }
            blocked = blocked || (uint32_t(flags) & mask) == 0;
        }
    }
    memory.Store8(step, blocked ? 1 : 0);
    memory.Store32(step + 16, sector);
    memory.Store32(step + 20, other);
    uint32_t a = memory.Load32(sp + 116), b = memory.Load32(sp + 108);
    double ax = real(a), ay = real(a + 4), x = Single(real(from) - ax), y = Single(real(from + 4) - ay), zero = real(kRealZero);
    double edgeX = Single(real(b) - ax), edgeY = Single(real(b + 4) - ay);
    double cross = Single(edgeY * real(direction) - Single(real(direction + 4) * edgeX));
    if (cross != zero)
    {
        double along = Single(Single(edgeX * y - Single(x * edgeY)) / cross);
        memory.Store32(step + 24, SingleBits(along > zero ? along : zero));
        return result;
    }
    memory.Store32(step + 24, SingleBits(zero));
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(step + 4 + i, memory.Load32(from + i));
    return result;
})

// actor_path_step_passed(r3 actor, r4 object, r5 position, r7 bool in 3d,
// r8 out last, r9 out has direction, r10 out direction, f1 distance left)
// -> whether its path's (+1836) current step (s8 +63, 28 bytes at +76) is
// passed: the last one when the distance is small enough
// (sub_820B7EB8), one with a direction to the next step (or the target's,
// +1768, with s16 +1726) when the position is past it, or within a part of
// the vehicle's size (+36 / +40). Saves r17-r31, f30 / f31, a 256-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(820B9DD8, actor_path_step_passed, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, object = ctx.r4.u32, position = ctx.r5.u32, outLast = ctx.r8.u32, outHas = ctx.r9.u32;
    uint32_t out = ctx.r10.u32, sp = ctx.r1.u32;
    bool flat = (ctx.r7.u32 & 0xFF) == 0;
    double left = ctx.f1.f64, zero = real(kRealZero);
    Store64(memory, sp - 144, ctx.f30.u64);
    Store64(memory, sp - 136, ctx.f31.u64);
    PushFrame(memory, ctx, 17, 256);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (index & 0xFFFF) * 2700, path = actor + 1836;
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t tag = memory.Load32(memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12));
    int32_t current = int8_t(memory.Load8(path + 63));
    uint32_t step = path + uint32_t(current * 28) + 76, targetFlags = memory.Load16(actor + 1726);
    bool last = current + 1 >= int8_t(memory.Load8(path + 62)), has = false, known = false, passed = false;
    GuestFrame buffer(ctx, base, 32);
    uint32_t direction = buffer.Address(0), along = buffer.Address(16);
    auto normalize = [&](uint32_t vector) {
        if (flat)
            h3::GuestRef<uint32_t>(vector + 8) = memory.Load32(kRealZero);
        Call(ctx, base, sub_8209B308, vector);
        return ctx.f1.f64;
    };
    if (memory.Load8(actor + 1568) != 0)
        last = true;
    else if (!last)
    {
        Call(ctx, base, sub_820C4E80, step, step + 28, direction);
        has = normalize(direction) > real(kLeastLength);
        known = true;
    }
    else
    {
        if ((targetFlags & 3) != 0)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                h3::GuestRef<uint32_t>(direction + i) = memory.Load32(actor + 1768 + i);
            has = normalize(direction) != zero;
            known = true;
        }
        Call(ctx, base, sub_820B7EB8, index);
        passed = left < ctx.f1.f64;
    }
    if (!passed && has && (!last || (targetFlags & 1) != 0))
    {
        uint32_t way = direction;
        bool check = true;
        if (!last)
        {
            Call(ctx, base, sub_820C4E80, current > 0 ? step - 28 : path + 4, step, along);
            check = normalize(along) > zero;
            way = along;
        }
        if (check)
        {
            double size = real(objects::RawTagAddress(tag) + 4);
            uint32_t properties = Call(ctx, base, sub_820B6668, index, tag);
            if (properties != 0)
                size = real(properties + 36) > real(properties + 40) ? real(properties + 40) : real(properties + 36);
            const double w[3] = { at(way), at(way + 4), at(way + 8) };
            double here = Single(real(position) * w[0] + Single(real(position + 4) * w[1] + Single(real(position + 8) * w[2])));
            double there = Single(real(step) * w[0] + Single(real(step + 4) * w[1] + Single(real(step + 8) * w[2])));
            passed = Single(there - here) < Single(size * real(kAheadPart));
        }
    }
    memory.Store8(outLast, last ? 1 : 0);
    if (last && (targetFlags & 2) == 0)
    {
        memory.Store8(outHas, 0);
        return passed ? 1 : 0;
    }
    if (!known)
        return std::nullopt;  // the original hands out what its stack held
    memory.Store8(outHas, has ? 1 : 0);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(direction + i));
    return passed ? 1 : 0;
})
