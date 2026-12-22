// Waking objects up. An object that lies still "sleeps": the game doesn't work it out in each tick. When something happens
// to it, it has to wake up, with all that is on it.
//
// Objects can be on each other (a gun in a hand, a driver in a car): +16 is the one it is on, +12 the first one on it, +8
// the next one beside it. So these functions call themselves for what is on an object. The original does that as well, and
// each call leaves something on the stack; so do we, in the same places. "visited" counts, in case something isn't right.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820DC770);  // animation_state_keyframes_enabled
PPC_EXTERN_FUNC(sub_820EDF58);  // animation_layers_move_on
PPC_EXTERN_FUNC(sub_82351028);  // unit_seat_entry_match
PPC_EXTERN_FUNC(sub_8234BB00);  // unit_get_controlling_unit: the unit that holds a weapon

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::Store64;
    using h3::native::cseries::StoreOverlay;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kByteScale = 0x82000A2C;  // 255.0
    constexpr uint32_t kMaximumDepth = 32;
    constexpr uint32_t kMaximumObjects = 2048;

    uint32_t Header(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        // 16 bytes for each object. Its number is the lower half of the handle
        return memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // Wakes an object, and all that it is on. False: a list that is too long to be right
    bool Wake(StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        // It is awake already, and so are those it is on
        if ((memory.Load8(Header(memory, ctx, object) + 2) & 2) != 0)
            return true;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps == kMaximumObjects)
                return false;
            // Go up from one to the next
            uint32_t header = Header(memory, ctx, object);
            memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 2));
            object = memory.Load32(memory.Load32(header + 12) + 16);
        }
        return true;
    }

    // Wakes everything that is on an object. The original calls a function for this, which leaves some registers on
    // the stack; so do we
    bool WakeTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3], uint32_t object,
        uint32_t depth, uint32_t& visited)
    {
        // Can't be right: let the original function handle it
        if (depth == kMaximumDepth || ++visited > kMaximumObjects)
            return false;
        for (uint32_t i = 0; i < 3; i++)
            // What the original function leaves on the stack
            Store64(memory, sp - 32 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        // 0x1803 is the bits of bipeds, vehicles, creatures and giants
        uint32_t header = Header(memory, ctx, object);
        if ((objects::ShiftBit(memory.Load8(header + 3)) & 0x1803) != 0 && !Wake(memory, ctx, object))
            return false;
        // Then all that is on it
        uint32_t child = memory.Load32(memory.Load32(header + 12) + 12);
        while (child != kNone)
        {
            uint32_t childHeader = Header(memory, ctx, child);
            const uint64_t inner[3] = { objects::Load32(ctx.r13.u32), 168, childHeader };
            if (!WakeTree(memory, ctx, sp - 112, 0x8231D544, inner, child, depth + 1, visited))
                return false;
            child = memory.Load32(memory.Load32(childHeader + 12) + 8);
        }
        return true;
    }

    // Both: what it is on, and what is on it
    bool WakeFamily(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3], uint32_t object)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t header = Header(memory, ctx, object);
        // It is on something: go up to the outermost one
        if ((memory.Load8(header + 2) & 0x80) != 0)
        {
            uint32_t root = kNone;
            for (uint32_t at = object, steps = 0; at != kNone; steps++)
            {
                if (steps == kMaximumObjects)
                    return false;
                root = at;
                at = memory.Load32(memory.Load32(Header(memory, ctx, at) + 12) + 16);
            }
            object = root;
            header = Header(memory, ctx, object);
        }
        // Wake it, and note that it has to be put into the right room again
        if ((memory.Load8(header + 2) & 1) != 0)
        {
            if (!Wake(memory, ctx, object))
                return false;
            memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 4));
        }
        uint32_t visited = 0;
        return WakeTree(memory, ctx, sp - 96, 0x820E310C, saved, object, 0, visited);
    }

    // Collects an object and all that is on it. The original calls a function for this, which leaves some
    // registers on the stack; so do we
    bool GatherTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[8], uint32_t lists,
        uint32_t object, uint32_t depth, uint32_t& visited)
    {
        if (depth == kMaximumDepth)
            return false;
        // What the original function leaves on the stack
        for (uint32_t i = 0; i < 8; i++)
            Store64(memory, sp - 72 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 160, sp);
        while (object != kNone)
        {
            if (++visited > kMaximumObjects)
                return false;
            uint32_t data = memory.Load32(Header(memory, ctx, object) + 12), index = object & 0xFFFF;
            // Add it to the list of objects, and its definition to the other list
            uint32_t count = memory.Load32(lists + 8452);
            memory.Store32(lists + 8452, count + 1);
            memory.Store32(lists + 260 + count * 4, object);
            count = memory.Load32(lists + 16648);
            memory.Store32(lists + 16648, count + 1);
            memory.Store32(lists + 8456 + count * 4, memory.Load32(data));
            // And note that it is in: one bit for each object. ">> 5" picks the word (32 bits in each), & 31 the bit
            uint32_t word = lists + 4 + (index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
            // Then what is on it, and what is beside it
            uint32_t child = memory.Load32(data + 8);
            if (child != kNone)
            {
                const uint64_t inner[8] = { lists, 1, objects::Load32(ctx.r13.u32), 168, uint64_t(lists) + 4, uint64_t(lists) + 8456,
                    uint64_t(lists) + 260, data };
                if (!GatherTree(memory, ctx, sp - 160, 0x8220E2A4, inner, lists, child, depth + 1, visited))
                    return false;
            }
            object = memory.Load32(data + 12);
        }
        return true;
    }
}

// Wakes an object and all that is on it, as far as they are characters or vehicles.
//   In:  r3 object
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(8231D4E0, object_tree_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    uint32_t visited = 0;
    if (!WakeTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0, visited))
        return std::nullopt;
    return kNone;
})

// Wakes an object with all it belongs to: from the outermost one down.
//   In:  r3 object
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(820E3070, object_family_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!WakeFamily(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32))
        return std::nullopt;
    return kNone;
})

// Notes that an object has moved just now, and wakes it.
//   In:  r3 object {+160 physics body, +168 when}
//   Out: r3 = 1, or 0 when it doesn't count
// (name unconfirmed)
H3_REPLACE_STORES(8233E7B8, object_motion_time_stamp, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 27, 128), object = ctx.r3.u32;
    uint32_t data = memory.Load32(Header(memory, ctx, object) + 12);
    // Without a physics body it can't be moved
    if (memory.Load32(data + 160) == kNone)
        return 0;
    uint64_t r30 = ctx.r30.u64;  // the animation block once the original has it there
    // One that only moves by an animation: does it play now?
    if (((memory.Load32(data + 172) >> 9) & 1) != 0)
    {
        uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 336))));
        if (block == 0 || (Call(ctx, base, sub_820DC770, block) & 0xFF) == 0 || (memory.Load16(block + 128) & 1) != 0 ||
            (Call(ctx, base, sub_820EDF58, block) & 0xFF) != 0)
            return 0;
        r30 = block;
    }
    // Now
    memory.Store32(data + 168, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    const uint64_t saved[3] = { 1, r30, data };
    if (!WakeFamily(memory, ctx, frame, 0x8233E878, saved, object))
        return std::nullopt;
    return 1;
})

// Collects an object, all that is on it and all beside it in a list.
//   In:  r3 lists {+4 one bit for each object, +260 objects, +8452 how many, +8456 definitions, +16648 how many};
//        r4 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8220E208, object_tree_gather, {
    StoreOverlay memory(stores);
    // What the caller has in its registers. The original's function calls itself for each thing on the object, and
    // each call leaves these on the stack, further and further down
    const uint64_t saved[8] = { ctx.r24.u64, ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64,
        ctx.r31.u64 };
    uint32_t visited = 0;
    if (ctx.r4.u32 == kNone)
        return std::nullopt;  // the original reads element 0xFFFF
    // Go through the object and everything that belongs to it. False when that can't be right
    if (!GatherTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32, 0, visited))
        return std::nullopt;
    return ctx.r3.u32;
})

namespace
{
    // Sets a flag on an object and all that is on it. The original calls a function for this, which leaves some
    // registers on the stack; so do we
    std::optional<uint32_t> FlagTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3],
        uint32_t object, uint32_t depth, uint32_t& visited)
    {
        // Can't be right: let the original function handle it
        if (depth == kMaximumDepth || ++visited > kMaximumObjects)
            return std::nullopt;
        // What the original function leaves on the stack
        for (uint32_t i = 0; i < 3; i++)
            Store64(memory, sp - 32 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        // 0x190 is the bits of types 4, 7 and 8: machines, controls and the like
        uint32_t header = Header(memory, ctx, object), data = memory.Load32(header + 12), result = object;
        if ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & 0x190) != 0)
        {
            // Mark it, and wake it
            memory.Store32(data + 352, memory.Load32(data + 352) | 4);
            result = (memory.Load8(header + 2) & 2) != 0 ? object : kNone;
            if (!Wake(memory, ctx, object))
                return std::nullopt;
        }
        // Then all that is on it
        for (uint32_t child = memory.Load32(data + 12); child != kNone;
             child = memory.Load32(memory.Load32(Header(memory, ctx, child) + 12) + 8))
        {
            const uint64_t inner[3] = { objects::Load32(ctx.r13.u32), 168, child };
            std::optional<uint32_t> left = FlagTree(memory, ctx, sp - 112, 0x82358D60, inner, child, depth + 1, visited);
            if (!left)
                return std::nullopt;
            result = *left;
        }
        return result;
    }
}

// Wakes all machines and controls on an object, and the object itself if it is one.
//   In:  r3 object
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82358CF8, object_tree_devices_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    uint32_t visited = 0;
    return FlagTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0, visited);
})

// Tells a weapon what its owner wants: pull the trigger, reload, and so on.
//   In:  r3 weapon {+374 flags, +376 how far, +420 target}; r4 flags: one bit for each; f1 how far the trigger is
//        pulled,
//        0 to 1
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820D8248, weapon_set_input, {
    StoreOverlay memory(stores);
    uint32_t weapon = ctx.r3.u32, flags = ctx.r4.u32, result = weapon, frame = PushFrame(memory, ctx, 25, 160);
    uint32_t header = Header(memory, ctx, weapon), data = memory.Load32(header + 12);
    auto dataOf = [&](uint32_t object) { return memory.Load32(Header(memory, ctx, object) + 12); };
    // An object that sleeps wouldn't fire
    auto wake = [&] {
        result = (memory.Load8(header + 2) & 2) != 0 ? weapon : kNone;
        return Wake(memory, ctx, weapon);
    };
    // From "0 to 1" to "0 to 255", to put it in a byte
    double amount = objects::Single(ctx.f1.f64 * double(memory.LoadFloat(kByteScale)));
    if (!(amount > -9.0e18 && amount < 9.0e18))
        return std::nullopt;
    int64_t whole = int64_t(amount);
    Store64(memory, frame + 88, uint64_t(whole));
    uint32_t definition = objects::RawTagAddress(memory.Load32(data));
    memory.Store16(data + 374, uint16_t(flags));
    memory.Store8(data + 376, uint8_t(whole));
    // What does its first trigger do?
    if (int32_t(memory.Load32(definition + 1104)) > 0)
    {
        uint32_t trigger = memory.Load32(definition + 1108);
        // 5: it has to lock on to a target first. Is there one, and is it held by a player?
        if (memory.Load16(trigger + 6) == 5 && memory.Load8(data + 540) != 6 && memory.Load8(data + 353) != 0)
        {
            uint32_t holder = memory.Load32(data + 364);
            if (holder != kNone && memory.Load32(dataOf(holder) + 380) != kNone)
            {
                GuestFrame buffer(ctx, base, 16);
                result = Call(ctx, base, sub_82351028, holder, buffer.Address(8), buffer.Address(0));
                uint32_t target = objects::Load32(buffer.Address(8));
                uint8_t entry = objects::Load8(buffer.Address(0));
                memory.Store32(frame + 88, target);
                memory.Store8(frame + 80, entry);
                // Note the target, which part of it, and when
                if ((result & 0xFF) != 0)
                {
                    memory.Store32(data + 420, target);
                    memory.Store8(data + 382, entry);
                    memory.Store32(data + 620, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
                }
            }
        }
        // 1: it has to be charged. A player's weapon always stays awake then
        if (memory.Load16(definition + 1032) == 1 && memory.Load16(trigger + 6) == 1)
        {
            result = Call(ctx, base, sub_8234BB00, weapon);
            if (result != kNone && memory.Load32(dataOf(result) + 380) != kNone && !wake())
                return std::nullopt;
        }
    }
    // Anything that needs the weapon to do something
    if ((flags & 415) != 0 && !wake())
        return std::nullopt;
    return result;
})
