// Small changes to objects and to what the AI does with them: animations, a weapon that charges up, swarms, orders.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820EDED8);  // floor
PPC_EXTERN_FUNC(sub_820A1AD0);  // object_is_upended
PPC_EXTERN_FUNC(sub_820CB738);  // actor_get_squad_leader_relation

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0

    void Store64(StoreOverlay& memory, uint32_t address, uint64_t value)
    {
        memory.Store32(address, uint32_t(value >> 32));
        memory.Store32(address + 4, uint32_t(value));
    }

    // What the original function leaves on the stack: its registers from "first" on (32: none), the return
    // address, and where the old top of the stack was. Returns the new top
    uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        // What the original function leaves on the stack
        const PPCRegister* registers[] = { &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        // The registers that the original function would save there
        for (int n = first; n <= 31; n++)
            Store64(memory, sp - 8 * uint32_t(33 - n), registers[n - 26]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }

    // Finds an element of an array: its number is the lower half of the handle
    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    // Finds an object's data
    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0) + 12);
    }
    // Finds one of the lists in the object's data. Each is given by how far it is from the beginning
    uint32_t Block(const StoreOverlay& memory, uint32_t data, uint32_t field)
    {
        return data + uint32_t(int32_t(int16_t(memory.Load16(data + field))));
    }

    // Sets or clears a flag for both animations of an object: the one that fades out, and the one that plays
    void LinkedFlagSet(StoreOverlay& memory, uint32_t record, bool on)
    {
        // Is there an animation that plays?
        auto active = [&](uint32_t at) {
            return memory.Load8(at + 17) != 0 && memory.Load32(at) != kNone && memory.Load16(at + 10) < 0x8000;
        };
        // Only some animations have this flag
        auto set = [&](uint32_t at) {
            if (active(at) && (memory.Load16(at + 12) & 1) != 0)
                memory.Store8(at + 50, on ? uint8_t(memory.Load8(at + 50) | 1) : uint8_t(memory.Load8(at + 50) & ~1));
        };
        // There are two, one that fades out and one that comes. Clear the first one only if there is no second
        set(record + 52);
        if (on || !active(record + 52))
            set(record);
    }

    uint32_t LinkedFlagAndState(StoreOverlay& memory, const PPCContext& ctx, uint16_t state)
    {
        PushFrame(memory, ctx, 32, 96);
        // Tell the animation to come to its end, and note what comes next
        uint32_t data = ObjectData(memory, ctx, ctx.r3.u32);
        uint32_t block = Block(memory, data, 358);
        LinkedFlagSet(memory, Block(memory, data, 336), true);
        memory.Store16(block + 8, state);
        return 1;
    }
}

// A vehicle has opened: its animation may end, and it is in step 3 from now on (0 and 1 closed, 2 opening, 3 open).
//   In:  r3 vehicle
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_STORES(8238F1F0, motor_task_vehicle_open_ended, {
    StoreOverlay memory(stores);
    return LinkedFlagAndState(memory, ctx, 3);
})

// A vehicle has closed: its animation may end, and it is in step 1 from now on (0 and 1 closed, 2 opening, 3 open).
//   In:  r3 vehicle
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_STORES(8238F3F0, motor_task_vehicle_close_ended, {
    StoreOverlay memory(stores);
    return LinkedFlagAndState(memory, ctx, 1);
})

// Begins to charge a weapon's barrel or trigger, and works out how many ticks it takes.
//   In:  r3 weapon {+436 for each of its slots, 52 bytes}; r4 which slot
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8234E8B8, weapon_barrel_charge_start, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t frame = PushFrame(memory, ctx, 26, 160), object = ctx.r3.u32;
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = ObjectData(memory, ctx, object), at = data + uint32_t(slot * 52);
    int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    Store64(memory, frame + 88, uint64_t(int64_t(rate)));
    // How long does it take, and which part of that is over already?
    uint32_t entry = memory.Load32(objects::RawTagAddress(memory.Load32(data)) + 1120) + uint32_t(slot * 308);
    double seconds = real(entry + 32), share = real(entry + 36);
    if (std::isnan(seconds) || std::isnan(share))
        return std::nullopt;
    // Round down with the game's own function
    auto floorOf = [&](double value) {
        ctx.f1.f64 = value;
        h3::native::Call(ctx, base, sub_820EDED8);
        return uint32_t(objects::TruncateToInt32(Single(ctx.f1.f64)));
    };
    // Seconds times ticks per second
    uint32_t whole = floorOf(Single(Single(double(rate)) * seconds));
    double rest = Single(Single(real(kRealOne) - share) * seconds);
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    memory.Store32(frame + 88, whole);
    uint32_t start = floorOf(Single(rest * Single(double(rate))));
    memory.Store8(at + 437, 4);
    memory.Store32(frame + 80, start);
    memory.Store16(at + 438, uint16_t(whole - start));
    // It takes some time
    if (whole != start)
        return object;
    // No time at all: set all back
    memory.Store8(at + 436, 0);
    memory.Store16(at + 442, 0);
    memory.Store8(at + 437, 0);
    if (((memory.Load32(entry) >> 11) & 1) == 0 && slot != -1)
        memory.Store16(at + 440, uint16_t(memory.Load16(at + 440) & 0xFFFE));
    return object;
})

// Lets a small creature belong to a swarm. The creatures of a swarm form a list, in which each knows the next one.
//   In:  r3 swarm (52 bytes) {+4 its actor, +20 how many, +24 first creature}; r4 object
//   Out: r3 = 1, or 0 when it can't or belongs to one already
// (name unconfirmed)
H3_REPLACE_STORES(82524F48, swarm_link_object, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t object = ctx.r4.u32, owner = Element(memory, ctx, 292, ctx.r3.u32, 52);
    uint32_t data = ObjectData(memory, ctx, object);
    if (memory.Load32(data + 368) != 0)
        return 0;
    // A part of a creature's data is only for this
    uint32_t block = Block(memory, data, 374);
    if (block == 0 || memory.Load32(block + 8) != kNone)
        return 0;
    // Put it at the beginning of the list
    memory.Store32(block + 12, memory.Load32(owner + 24));
    memory.Store32(owner + 24, object);
    memory.Store32(block + 8, ctx.r3.u32);
    memory.Store32(block + 4, memory.Load32(owner + 4));
    // Flag 1: it moves by itself now, unless it is dead
    uint16_t flags = memory.Load16(data + 364);
    bool held = ((memory.Load32(data + 276) >> 2) & 1) != 0;
    memory.Store16(data + 364, held ? uint16_t(flags & ~1) : uint16_t(flags | 1));
    // A certain kind is counted
    if (((memory.Load16(data + 364) >> 9) & 1) != 0)
    {
        uint32_t count = objects::TlsSlot(ctx, 640);
        memory.Store16(count, uint16_t(memory.Load16(count) + 1));
    }
    memory.Store16(owner + 20, uint16_t(memory.Load16(owner + 20) + 1));
    return 1;
})

// Whether an actor goes on turning over a vehicle with others: until that isn't needed or can't be done any more.
//   In:  r4 the behavior's state {+36 number of the order that they share, 204 bytes: +126 how many are there, +128 state,
//        +144 vehicle, +150 how many are needed}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "vehicle_flip")
H3_REPLACE_STORES(825419C0, behavior_vehicle_flip_check, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t element = Element(memory, ctx, 180, memory.Load32(ctx.r4.u32 + 36), 204), vehicle = memory.Load32(element + 144);
    // There is no vehicle, it isn't upside down any more, or there are too few actors
    bool stop = vehicle == kNone || (h3::native::Call(ctx, base, sub_820A1AD0, vehicle) & 0xFF) == 0 ||
        (memory.Load8(element + 128) == 1 && int16_t(memory.Load16(element + 126)) < int16_t(memory.Load16(element + 150)));
    if (!stop)
        return uint32_t(-2);
    // 2: it's over, for all of them
    memory.Store8(element + 128, 2);
    return kNone;
})

// Notes for a squad's order that one of the squad has come across the enemy.
//   In:  r3 actor
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8253B018, squad_order_note_enemy_met, {
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32;
    PushFrame(memory, ctx, 31, 96);
    uint32_t relation = h3::native::Call(ctx, base, sub_820CB738, index);
    // Only for 1 and 2
    if (uint32_t(int32_t(int16_t(uint16_t(relation))) - 1) > 1)
        return relation;
    uint32_t actor = Element(memory, ctx, tls::kActors, index, 2700);
    uint32_t squad = Element(memory, ctx, tls::kSquads, memory.Load32(actor + 48), 176);
    // From the squad to its objective, and to the task in it
    uint32_t objective = Element(memory, ctx, 368, memory.Load16(squad + 96), 10);
    int32_t task = int16_t(uint16_t(memory.Load16(objective + 2) + memory.Load16(squad + 98)));
    uint32_t record = objects::TlsSlot(ctx, 732) + uint32_t(task * 56);
    uint16_t flags = memory.Load16(record + 10);
    // Unless this or the flag before it is set already
    if ((flags & 0x600) == 0)
        memory.Store16(record + 10, uint16_t(flags | 0x400));
    return relation;
})
