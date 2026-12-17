// Object activation (docs/ROADMAP.md 6.4 simulation, objects; addresses
// 820E-8233): an object, its parents and its children marked active, a
// projectile's impact time, and an object tree gathered into lists,
// decompiled as H3_REPLACE_STORES (replace.h). 8231D4E0 and 8220E208 call
// themselves: the recursion is followed with each level's frame recorded.
// 820E2C20 (object_wake, a verified native) is inlined (frameless);
// 820DC770 and 820EDF58, which only read, are called. Reads that follow a
// store go through a StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820DC770);
PPC_EXTERN_FUNC(sub_820EDF58);
PPC_EXTERN_FUNC(sub_82351028);  // unit_seat_entry_match
PPC_EXTERN_FUNC(sub_8234BB00);  // the unit that holds a weapon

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
    constexpr uint32_t kByteScale = 0x82000A2C;  // lis -32256 (0x82000000) + 2604
    constexpr uint32_t kMaximumDepth = 32;
    constexpr uint32_t kMaximumObjects = 2048;

    uint32_t Header(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }

    // 820E2C20: header flag 0x2 for the object and its parents (data +16),
    // unless the object has it. false: a chain too long to be real.
    bool Wake(StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        if ((memory.Load8(Header(memory, ctx, object) + 2) & 2) != 0)
            return true;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps == kMaximumObjects)
                return false;
            uint32_t header = Header(memory, ctx, object);
            memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 2));
            object = memory.Load32(memory.Load32(header + 12) + 16);
        }
        return true;
    }

    // 8231D4E0 called with the stack pointer sp, return address lr and the
    // caller's r29 .. r31.
    bool WakeTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3], uint32_t object,
        uint32_t depth, uint32_t& visited)
    {
        if (depth == kMaximumDepth || ++visited > kMaximumObjects)
            return false;
        for (uint32_t i = 0; i < 3; i++)
            Store64(memory, sp - 32 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        uint32_t header = Header(memory, ctx, object);
        if ((objects::ShiftBit(memory.Load8(header + 3)) & 0x1803) != 0 && !Wake(memory, ctx, object))
            return false;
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

    // 820E3070 called with the stack pointer sp: its 96-byte frame, then
    // WakeTree's below.
    bool WakeFamily(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3], uint32_t object)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t header = Header(memory, ctx, object);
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
        if ((memory.Load8(header + 2) & 1) != 0)
        {
            if (!Wake(memory, ctx, object))
                return false;
            memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 4));
        }
        uint32_t visited = 0;
        return WakeTree(memory, ctx, sp - 96, 0x820E310C, saved, object, 0, visited);
    }

    // 8220E208 called with the stack pointer sp: r24 .. r31 saved, a
    // 160-byte frame.
    bool GatherTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[8], uint32_t lists,
        uint32_t object, uint32_t depth, uint32_t& visited)
    {
        if (depth == kMaximumDepth)
            return false;
        for (uint32_t i = 0; i < 8; i++)
            Store64(memory, sp - 72 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 160, sp);
        while (object != kNone)
        {
            if (++visited > kMaximumObjects)
                return false;
            uint32_t data = memory.Load32(Header(memory, ctx, object) + 12), index = object & 0xFFFF;
            uint32_t count = memory.Load32(lists + 8452);
            memory.Store32(lists + 8452, count + 1);
            memory.Store32(lists + 260 + count * 4, object);
            count = memory.Load32(lists + 16648);
            memory.Store32(lists + 16648, count + 1);
            memory.Store32(lists + 8456 + count * 4, memory.Load32(data));
            uint32_t word = lists + 4 + (index >> 5) * 4;
            memory.Store32(word, memory.Load32(word) | (1u << (index & 31)));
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

// object_tree_wake(r3 object) -> NONE: object_wake for the object and its
// children (data +12, next +8), each when it is a biped, vehicle, crate or
// creature (types 0, 1, 11, 12) (name unconfirmed).
H3_REPLACE_STORES(8231D4E0, object_tree_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    uint32_t visited = 0;
    if (!WakeTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0, visited))
        return std::nullopt;
    return kNone;
})

// object_family_wake(r3 object) -> NONE: a child (header flag 0x80) stands
// for its root; with header flag 0x1 the root wakes and gets flag 0x4;
// then object_tree_wake (name unconfirmed).
H3_REPLACE_STORES(820E3070, object_family_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!WakeFamily(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32))
        return std::nullopt;
    return kNone;
})

// object_motion_time_stamp(r3 object) -> bool: an object with a body
// (data +160) that isn't flagged (+172 bit 9), or whose animation block
// (s16 +336) is playing (sub_820DC770) without u16 +128 bit 0 and not at
// its end (sub_820EDF58): +168 = the game time, object_family_wake. Saves
// r27-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(8233E7B8, object_motion_time_stamp, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 27, 128), object = ctx.r3.u32;
    uint32_t data = memory.Load32(Header(memory, ctx, object) + 12);
    if (memory.Load32(data + 160) == kNone)
        return 0;
    uint64_t r30 = ctx.r30.u64;  // the animation block once the original has it there
    if (((memory.Load32(data + 172) >> 9) & 1) != 0)
    {
        uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 336))));
        if (block == 0 || (Call(ctx, base, sub_820DC770, block) & 0xFF) == 0 || (memory.Load16(block + 128) & 1) != 0 ||
            (Call(ctx, base, sub_820EDF58, block) & 0xFF) != 0)
            return 0;
        r30 = block;
    }
    memory.Store32(data + 168, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    const uint64_t saved[3] = { 1, r30, data };
    if (!WakeFamily(memory, ctx, frame, 0x8233E878, saved, object))
        return std::nullopt;
    return 1;
})

// object_tree_gather(r3 lists {+4 bits by index, +260 objects, +8452
// count, +8456 definitions, +16648 count}, r4 object) -> the lists: the
// object, its children (data +8) and siblings (+12) appended (name
// unconfirmed).
H3_REPLACE_STORES(8220E208, object_tree_gather, {
    StoreOverlay memory(stores);
    const uint64_t saved[8] = { ctx.r24.u64, ctx.r25.u64, ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64,
        ctx.r31.u64 };
    uint32_t visited = 0;
    if (ctx.r4.u32 == kNone)
        return std::nullopt;  // the original reads element 0xFFFF
    if (!GatherTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u32, 0, visited))
        return std::nullopt;
    return ctx.r3.u32;
})

namespace
{
    // 82358CF8 called with the stack pointer sp: r29 .. r31 and LR saved, a
    // 112-byte frame. Returns the r3 it leaves.
    std::optional<uint32_t> FlagTree(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[3],
        uint32_t object, uint32_t depth, uint32_t& visited)
    {
        if (depth == kMaximumDepth || ++visited > kMaximumObjects)
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
            Store64(memory, sp - 32 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 112, sp);
        uint32_t header = Header(memory, ctx, object), data = memory.Load32(header + 12), result = object;
        if ((objects::ShiftBit(uint32_t(int32_t(int8_t(memory.Load8(data + 154))))) & 0x190) != 0)
        {
            memory.Store32(data + 352, memory.Load32(data + 352) | 4);
            result = (memory.Load8(header + 2) & 2) != 0 ? object : kNone;
            if (!Wake(memory, ctx, object))
                return std::nullopt;
        }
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

// object_tree_devices_wake(r3 object) -> the r3 the last call leaves: the
// object and its children: types 4, 7 and 8 get data +352 bit 2 and
// object_wake (name unconfirmed).
H3_REPLACE_STORES(82358CF8, object_tree_devices_wake, {
    StoreOverlay memory(stores);
    const uint64_t saved[3] = { ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    uint32_t visited = 0;
    return FlagTree(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0, visited);
})

// weapon_set_input(r3 weapon, r4 u16 flags, f1 amount) -> the r3 the last
// call leaves: data +374 = the flags, byte +376 = the amount x
// [0x82000A2C]. With a trigger (+1104, the first's u16 +6): kind 5 asks
// its holder's seat for a target (unit_seat_entry_match: +420, byte +382,
// the time +620), kind 1 with a held parent wakes the weapon
// (object_wake); so do the flags 0x19F. Saves r25-r31, a 160-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(820D8248, weapon_set_input, {
    StoreOverlay memory(stores);
    uint32_t weapon = ctx.r3.u32, flags = ctx.r4.u32, result = weapon, frame = PushFrame(memory, ctx, 25, 160);
    uint32_t header = Header(memory, ctx, weapon), data = memory.Load32(header + 12);
    auto dataOf = [&](uint32_t object) { return memory.Load32(Header(memory, ctx, object) + 12); };
    auto wake = [&] {
        result = (memory.Load8(header + 2) & 2) != 0 ? weapon : kNone;
        return Wake(memory, ctx, weapon);
    };
    double amount = objects::Single(ctx.f1.f64 * double(memory.LoadFloat(kByteScale)));
    if (!(amount > -9.0e18 && amount < 9.0e18))
        return std::nullopt;
    int64_t whole = int64_t(amount);
    Store64(memory, frame + 88, uint64_t(whole));
    uint32_t definition = objects::RawTagAddress(memory.Load32(data));
    memory.Store16(data + 374, uint16_t(flags));
    memory.Store8(data + 376, uint8_t(whole));
    if (int32_t(memory.Load32(definition + 1104)) > 0)
    {
        uint32_t trigger = memory.Load32(definition + 1108);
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
                if ((result & 0xFF) != 0)
                {
                    memory.Store32(data + 420, target);
                    memory.Store8(data + 382, entry);
                    memory.Store32(data + 620, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
                }
            }
        }
        if (memory.Load16(definition + 1032) == 1 && memory.Load16(trigger + 6) == 1)
        {
            result = Call(ctx, base, sub_8234BB00, weapon);
            if (result != kNone && memory.Load32(dataOf(result) + 380) != kNone && !wake())
                return std::nullopt;
        }
    }
    if ((flags & 415) != 0 && !wake())
        return std::nullopt;
    return result;
})
