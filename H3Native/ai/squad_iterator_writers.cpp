// How the AI moves: going through the areas where an actor may be, how fast its alertness changes, and walking along a way.
//
// The map of ways of a level consists of sectors (flat pieces of ground) with edges between them. A way is a list of
// points; five at most are worked out at once.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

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

PPC_EXTERN_FUNC(sub_8209E680);  // structure_bsp_get_pathfinding_data: structure bsp by index
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820B5108);  // exp
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820B7EB8);  // actor_get_destination_radius: how near an actor has to come
PPC_EXTERN_FUNC(sub_820C4E80);  // marker_points_vector
PPC_EXTERN_FUNC(sub_820CC0C0);  // zone_get_area: a squad's group by the two indices
PPC_EXTERN_FUNC(sub_820CC120);  // squad_group_matches: whether a group is of a kind
PPC_EXTERN_FUNC(sub_820E9A90);  // an actor kind's properties
PPC_EXTERN_FUNC(sub_8250B318);  // whether a sector is blocked
PPC_EXTERN_FUNC(sub_82528858);  // structure_bsp_find_connected_portal: a link's other side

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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kDecay = 0x82000BE4;  // -0.6931472
    constexpr uint32_t kLeastLength = 0x8202490C;  // 0.0001
    constexpr uint32_t kAheadPart = 0x8202B128;  // 1.2
    constexpr uint32_t kGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
}

// Goes on to the next area (a group of firing positions) that a squad, a task or a zone may use.
//   In:  r3 cursor {+0 kind: 1 squad, 2 task, 3 zone, +2 squad, +4 area, +6 next one, +10 zone, +12 and +14 what is
//        wanted}
//   Out: r3 = area, NONE at the end
// (name unconfirmed)
H3_REPLACE_STORES(820CBDB0, ai_group_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t iterator = ctx.r3.u32, scenario = memory.Load32(kScenario);
    auto half = [&](uint32_t address) { return int32_t(int16_t(memory.Load16(address))); };
    PushFrame(memory, ctx, 27, 128);
    int32_t kind = half(iterator), filter = half(iterator + 14);
    auto finish = [&](uint32_t group) {
        memory.Store16(iterator + 4, uint16_t(group));
        return group;
    };
    // Note the next one, or NONE after the last
    auto advance = [&](int32_t count) {
        int32_t next = int16_t(uint16_t(memory.Load16(iterator + 6) + 1));
        memory.Store16(iterator + 6, next < count ? uint16_t(next) : 0xFFFF);
    };
    for (uint32_t steps = 0; memory.Load16(iterator + 6) != 0xFFFF; steps++)
    {
        if (steps > 0x10000)
            return std::nullopt;
        int32_t index = half(iterator + 6);
        // What a script gave the squad: pairs of zone and area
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
            // Only areas of a certain kind, if that is wanted
            uint32_t flags = memory.Load32(memory.Load32(squadAt + 56) + group * 108 + 32);
            if ((filter == 1 && (flags & 1) == 0) || (filter == 2 && (flags & 8) == 0))
                continue;
            memory.Store16(iterator + 10, uint16_t(squad));
            return finish(group);
        }
        // What the level's builder gave a task
        if (kind == 2)
        {
            uint32_t list = memory.Load32(iterator + 24), entry = memory.Load32(list + 4) + uint32_t(index * 10);
            memory.Store16(iterator + 8, uint16_t(index));
            advance(int32_t(memory.Load32(list)));
            uint32_t squad = memory.Load16(entry + 6), group = memory.Load16(entry + 8), wanted = memory.Load32(iterator + 16);
            // Does it fit what is wanted? One bit for each kind, and for each character
            if ((objects::ShiftBit(uint32_t(half(entry))) & uint32_t(half(iterator + 12))) == 0)
                continue;
            uint32_t groupAt = Call(ctx, base, sub_820CC0C0, squad, group);
            if (groupAt == 0 || (Call(ctx, base, sub_820CC120, uint32_t(filter) & 0xFFFF, groupAt) & 0xFF) == 0)
                continue;
            // And the flags that are wanted
            if (wanted != kNone && (uint32_t(half(entry + 4)) & objects::ShiftBit(wanted)) == 0)
                continue;
            if (memory.Load8(iterator + 20) != 0 && (memory.Load16(entry + 2) & 1) == 0)
                continue;
            // It fits: remember where we are
            memory.Store16(iterator + 10, uint16_t(squad));
            return finish(group);
        }
        // All areas of a zone
        uint32_t squadAt = memory.Load32(scenario + 924) + memory.Load16(iterator + 10) * 64;
        uint32_t groupAt = memory.Load32(squadAt + 56) + uint32_t(index * 108);
        advance(int32_t(memory.Load32(squadAt + 52)));
        if (groupAt != 0 && (Call(ctx, base, sub_820CC120, uint32_t(filter) & 0xFFFF, groupAt) & 0xFF) != 0)
            return finish(uint32_t(index) & 0xFFFF);
    }
    return finish(kNone);
})

// Lets an actor become more alert (which one hears in the music and sees in its face) or calm down, a bit in each
// tick.
//   In:  r3 actor {+768 and +770 state, +1012 and +1016 how near and how long, +1178 what it does, +1428 goal,
//        +1432 now}
//   Out: r3 is what the original leaves there
// (name unconfirmed: +1428 may be about something else that follows the state)
H3_REPLACE_STORES(820AFBC8, actor_alertness_drift, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t result = ctx.r3.u32, actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (result & 0xFFFF) * 2700;
    uint32_t frame = PushFrame(memory, ctx, 30, 112), globals = memory.Load32(kGlobals);
    double zero = real(kRealZero);
    uint32_t level = memory.Load32(kRealZero);
    // The global definitions have a table of goals
    if (globals != 0 && int32_t(memory.Load32(globals + 200)) > 0)
    {
        uint32_t table = memory.Load32(globals + 204);
        int32_t state = int16_t(memory.Load16(actor + 1178));
        // Hurt: it depends on how badly and how long ago. The character can have its own limits
        if (state >= 13)
        {
            // A quarter, unless the character says something else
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
    // The goal, and where it is now
    double wanted = real(actor + 1428), current = real(actor + 1432);
    double rate = Single(double(int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4)))), half = real(kRealHalf);
    if (std::isnan(wanted) || std::isnan(current))
        return std::nullopt;
    // Up four times as fast as down
    int32_t ticks = objects::TruncateToInt32(wanted > current ? Single(rate * real(kRealQuarter) + half) : Single(rate + half));
    Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
    // Each tick takes away the same part of what is still missing, so it slows down near the goal
    ctx.f1.f64 = Single(real(kDecay) / Single(double(ticks)));
    Call(ctx, base, sub_820B5108, result);
    double part = Single(real(kRealOne) - Single(ctx.f1.f64)), value = Single(Single(wanted - current) * part + current);
    if (std::isnan(value))
        return std::nullopt;
    memory.Store32(actor + 1432, SingleBits(value));
    int32_t combat = int16_t(memory.Load16(actor + 770));
    // How it holds its weapon goes with its state
    memory.Store16(actor + 768, combat >= 2 ? 4 : combat >= 1 ? 3 : 1);
    return result;
})

// Goes over an edge from one sector into the next, when looking for a straight way: which sector is there, is it
// blocked, and how far is it to the edge?
//   In:  r3 map of ways; r4 edge; r5 sector; r6 what the actor can do; r7 passed on; r8 where it begins; r9
//        direction; on the stack: where to put sector and map, which side, the edge's ends, where to put the step
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820CED68, path_edge_cross, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, bsp = ctx.r3.u32, edge = ctx.r4.u32, sector = ctx.r5.u32, mask = ctx.r6.u32, other = ctx.r7.u32;
    uint32_t from = ctx.r8.u32, direction = ctx.r9.u32, result = bsp;
    uint32_t outSector = memory.Load32(sp + 84), outBsp = memory.Load32(sp + 92), step = memory.Load32(sp + 124);
    // Recordings don't hold stack arguments, replays find old words there.
    // Can't be right: let the original function handle it
    for (uint32_t pointer : { outSector, outBsp, step, memory.Load32(sp + 116), memory.Load32(sp + 108) })
        if ((pointer & 3) != 0 || pointer < 0x40000000 || pointer >= 0xE0000000)
            return std::nullopt;
    uint32_t link = memory.Load16(edge + 6), found = kNone;
    PushFrame(memory, ctx, 22, 192);
    memory.Store32(sp + 36, sector);
    // The edge leads to another part of the level
    if ((memory.Load16(edge + 4) & 0x1000) != 0)
    {
        GuestFrame buffer(ctx, base, 16);
        // Ask where it leads: which part, and which sector there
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
        // Each edge has a sector on both sides
        bool second = memory.Load8(sp + 103) == 0;
        uint32_t split = memory.Load32(bsp + 76) + uint32_t(int32_t(int16_t(uint16_t(link))) * 20);
        // The edge was cut in two by something that stands there: look at the whole one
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
    // Can the actor go there? A sector has flags: is it walked on at all, and by whom
    bool blocked = true;
    if ((found & 0xFFFF) != 0xFFFF)
    {
        // The sector: {(short) its flags, +2 (short) the first of what can close it, ..}
        const uint32_t entry = memory.Load32(bsp + 4) + uint32_t(int32_t(int16_t(uint16_t(found))) * 8);
        int32_t flags = int16_t(memory.Load16(entry));
        if ((flags & 0x8001) != 0)
        {
            blocked = false;
            // A sector with this flag can be closed, by a door for example: ask whether it is now
            if ((flags & 2) != 0)
            {
                result = Call(ctx, base, sub_8250B318, found >> 16, bsp, entry);
                blocked = (result & 0xFF) != 0;
            }
            // And it has to be for this kind of actor
            blocked = blocked || (uint32_t(flags) & mask) == 0;
        }
    }
    // Write it into the step: whether it is blocked, and the sectors on both sides
    memory.Store8(step, blocked ? 1 : 0);
    memory.Store32(step + 16, sector);
    memory.Store32(step + 20, other);
    uint32_t a = memory.Load32(sp + 116), b = memory.Load32(sp + 108);
    // Where does the straight way meet the edge? Both are lines; the cross product tells how much their directions
    // differ
    double ax = real(a), ay = real(a + 4), x = Single(real(from) - ax), y = Single(real(from + 4) - ay), zero = real(kRealZero);
    double edgeX = Single(real(b) - ax), edgeY = Single(real(b + 4) - ay);
    double cross = Single(edgeY * real(direction) - Single(real(direction + 4) * edgeX));
    // They meet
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

// Whether an actor has come past the present point of its way, so that it can go on to the next one.
//   In:  r3 actor; r4 its unit or vehicle; r5 where it is; r7 1 when it flies; r8 where to put whether that is the
//        last point; r9 and r10 where to put in which direction it goes on; f1 how far to the end
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820B9DD8, actor_path_step_passed, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, object = ctx.r4.u32, position = ctx.r5.u32, outLast = ctx.r8.u32, outHas = ctx.r9.u32;
    uint32_t out = ctx.r10.u32, sp = ctx.r1.u32;
    bool flat = (ctx.r7.u32 & 0xFF) == 0;
    double left = ctx.f1.f64, zero = real(kRealZero);
    // The original puts these two registers on the stack; so do we
    Store64(memory, sp - 144, ctx.f30.u64);
    Store64(memory, sp - 136, ctx.f31.u64);
    PushFrame(memory, ctx, 17, 256);
    // Find the actor, its path and the object that moves
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (index & 0xFFFF) * 2700, path = actor + 1836;
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68);
    uint32_t tag = memory.Load32(memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12));
    // A path has several steps; which one is it on? Each step has 28 bytes
    int32_t current = int8_t(memory.Load8(path + 63));
    uint32_t step = path + uint32_t(current * 28) + 76, targetFlags = memory.Load16(actor + 1726);
    // Is there a point after this one?
    bool last = current + 1 >= int8_t(memory.Load8(path + 62)), has = false, known = false, passed = false;
    GuestFrame buffer(ctx, base, 32);
    uint32_t direction = buffer.Address(0), along = buffer.Address(16);
    // Make a vector 1 long. On the ground the height doesn't count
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
        // The direction from this point to the next
        Call(ctx, base, sub_820C4E80, step, step + 28, direction);
        has = normalize(direction) > real(kLeastLength);
        known = true;
    }
    else
    {
        // At the end: is there a direction in which to arrive?
        if ((targetFlags & 3) != 0)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                h3::GuestRef<uint32_t>(direction + i) = memory.Load32(actor + 1768 + i);
            has = normalize(direction) != zero;
            known = true;
        }
        // And how near is near enough?
        Call(ctx, base, sub_820B7EB8, index);
        passed = left < ctx.f1.f64;
    }
    // Else: is it beyond the line across the way at this point?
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
            // A large vehicle turns earlier
            double size = real(objects::RawTagAddress(tag) + 4);
            uint32_t properties = Call(ctx, base, sub_820B6668, index, tag);
            if (properties != 0)
                size = real(properties + 36) > real(properties + 40) ? real(properties + 40) : real(properties + 36);
            const double w[3] = { at(way), at(way + 4), at(way + 8) };
            // How far along the direction is it, and how far is the point?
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
    // The original gives back what happened to be on its stack: let it do that itself
    if (!known)
        return std::nullopt;  // the original hands out what its stack held
    memory.Store8(outHas, has ? 1 : 0);
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, objects::Load32(direction + i));
    return passed ? 1 : 0;
})
