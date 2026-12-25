// Animations of the menus and the display, and two lists.
//
// An animation here is a list of "keys": at this time, that value. In between it goes from one to the next, either evenly
// or softly (slow, faster, slow again).
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82081428);  // cosine

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kHalfTurn = 0x82024F00;  // pi, half a turn
    constexpr uint32_t kDoubleOne = 0x82000C88;  // 1 (64 bits)
    constexpr uint32_t kPriorityList = 0x827D1D90;  // a list in the order of importance
    constexpr uint32_t kOrderedCallback = 0x821EF0F8;  // the function that marks an entry that is drawn in order

    struct KeyValue
    {
        uint32_t result;  // r3
        uint32_t bits[3];
    };

    // The value of an animation at a time: it has values for some times ("keys"), and between two of them it
    // takes a part of each. No value: let the original function handle it
    std::optional<KeyValue> KeyEvaluate(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t keys,
        uint32_t time, bool smooth, uint32_t components = 2)
    {
        uint32_t stride = 4 + components * 4;
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        int32_t count = int32_t(memory.Load32(keys)), i = 0;
        uint32_t key = memory.Load32(keys + 4);
        if (count > 0x10000)
            return std::nullopt;
        // Find the first key after this time
        while (i < count && memory.Load32(key + uint32_t(i) * stride) < time)
            i++;
        // Before the first or after the last one
        if (i <= 0 || i == count)
            return KeyValue{ 0, {} };
        key += uint32_t(i) * stride;
        // How long is it from one key to the next, and how much of it has passed?
        uint32_t before = memory.Load32(key - stride), span = memory.Load32(key) - before;
        // They are next to each other
        if (int32_t(span) <= 1)
            return KeyValue{ 1, { memory.Load32(key + 4), memory.Load32(key + 8), components > 2 ? memory.Load32(key + 12) : 0 } };
        uint32_t passed = time - before;
        Store64(memory, frame + 80, span);
        Store64(memory, frame + 88, passed);
        double part = Single(Single(double(passed)) / Single(double(span)));
        // Softly: a cosine goes from 1 to -1 in half a turn; make that 0 to 1
        if (smooth)
        {
            ctx.f1.f64 = Single(part * real(kHalfTurn));
            Call(ctx, base, sub_82081428);
            double cosine = Single(Single(Single(ctx.f1.f64) + real(kRealOne)) * real(kRealHalf)), one;
            uint64_t bits = uint64_t(memory.Load32(kDoubleOne)) << 32 | memory.Load32(kDoubleOne + 4);
            std::memcpy(&one, &bits, sizeof(one));
            part = Single(one - cosine);
        }
        KeyValue value{ 1, {} };
        for (uint32_t c = 0; c < components; c++)
        {
            // That part of the way from one value to the other
            double from = real(key - stride + 4 + c * 4), at = Single(Single(real(key + 4 + c * 4) - from) * part + from);
            if (std::isnan(at))
                return std::nullopt;
            value.bits[c] = SingleBits(at);
        }
        return value;
    }

    // Whether the new entry goes before this one: the more important first; then those that are drawn in order;
    // and between two of these, by that order
    bool GoesBefore(StoreOverlay& memory, uint32_t state, uint32_t entry, uint32_t current)
    {
        // Higher ones come first
        int32_t a = int32_t(memory.Load32(entry)), b = int32_t(memory.Load32(current));
        bool entryOrdered = memory.Load32(entry + 300) == kOrderedCallback, ordered = memory.Load32(current + 300) == kOrderedCallback;
        bool before = false;
        if (a != b)
            before = a > b;
        else if (entryOrdered && !ordered)
            // Of the same height: those in order come before the others
            before = true;
        // Both in order: compare two numbers
        else if (entryOrdered && memory.Load8(state + 8) != 0)
        {
            uint32_t first = memory.Load32(state), second = memory.Load32(state + 4);
            uint32_t x = memory.Load32(entry + 8) - first, y = memory.Load32(current + 8) - first;
            before = x != y ? x < y : memory.Load32(entry + 20) - second < memory.Load32(current + 20) - second;
        }
        // Note the last one that was in order; the next one is compared with it
        if (ordered)
        {
            uint32_t second = memory.Load32(current + 20);
            memory.Store32(state, memory.Load32(current + 8));
            memory.Store32(state + 4, second);
            memory.Store32(state + 8, 0x01000000 | (memory.Load32(state + 8) & 0xFFFFFF));
        }
        return before;
    }

    // Which group has something to do. The original calls a function for this, which leaves some registers on the
    // stack; so do we
    std::optional<uint32_t> GroupActivity(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[6],
        uint32_t group, uint32_t depth)
    {
        // Can't be right: let the original function handle it
        if (depth == 32)
            return std::nullopt;
        // What the original function leaves on the stack
        for (uint32_t i = 0; i < 6; i++)
            Store64(memory, sp - 56 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 144, sp);
        uint32_t groups = memory.Load32(objects::TlsSlot(ctx, tls::kSquadGroups) + 68), offset = (group & 0xFFFF) * 36;
        uint32_t element = groups + offset, active = 0, result = group, steps = 0;
        // First the groups that are in this one
        for (uint32_t child = memory.Load32(element + 4); child != kNone;)
        {
            const uint64_t inner[6] = { offset, element, 324, objects::Load32(ctx.r13.u32), active, child };
            std::optional<uint32_t> left = GroupActivity(memory, ctx, sp - 144, 0x8254C528, inner, child, depth + 1);
            if (!left || ++steps > 0x1000)
                return std::nullopt;
            result = *left;
            uint32_t at = groups + (child & 0xFFFF) * 36;
            child = memory.Load32(at + 12);
            active = memory.Load8(at + 20) | (active & 0xFF);
        }
        // Then its own squads
        uint32_t squads = memory.Load32(objects::TlsSlot(ctx, tls::kSquads) + 68);
        for (int32_t squad = int32_t(memory.Load32(element + 8)); squad != -1;)
        {
            if (++steps > 0x2000)
                return std::nullopt;
            uint32_t at = squads + (uint32_t(squad) & 0xFFFF) * 176;
            squad = int16_t(memory.Load16(at + 120));
            active = ((memory.Load16(at + 2) >> 7) & 1) | (active & 0xFF);
        }
        // One of them was there: note it
        if ((active & 0xFF) != 0 && memory.Load8(element + 20) == 0)
            memory.Store8(element + 20, 1);
        return result;
    }
}

// Gives the value of an animation of two numbers (a place on the screen, for example) at a time.
//   In:  r3 keys {how many, address: {time, x, y}}; r4 time; r5 1 softly; r6 where to put x and y
//   Out: r3 = 1, or 0 before the first and after the last key
// (name unconfirmed)
H3_REPLACE_STORES(824E42A0, hud_animation_key_evaluate, {
    // Our calculation is only right in the usual mode for very small numbers
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r6.u32;
    bool smooth = (ctx.r5.u32 & 0xFF) != 0;
    // Find the two keys around the time, and mix them
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame, keys, time, smooth);
    if (!value)
        return std::nullopt;
    // Hand it out
    if (value->result != 0)
        for (uint32_t i = 0; i < 2; i++)
            memory.Store32(out + i * 4, value->bits[i]);
    return value->result;
})

// Gives the value of an animation of three numbers at a time.
//   In:  r3 keys {how many, address: {time, x, y, z}}; r4 time; r5 1 softly; r6 where to put x, y and z
//   Out: r3 = 1, or 0 before the first and after the last key
// (name unconfirmed)
H3_REPLACE_STORES(824E44B8, hud_animation_vector_key_evaluate, {
    // Our calculation is only right in the usual mode for very small numbers
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r6.u32;
    bool smooth = (ctx.r5.u32 & 0xFF) != 0;
    // Find the two keys around the time, and mix them
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame, keys, time, smooth, 3);
    if (!value)
        return std::nullopt;
    // Hand it out
    if (value->result != 0)
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + i * 4, value->bits[i]);
    return value->result;
})

namespace
{
    // Where something is now: its own place plus what the animation adds. There is one kind with two numbers and one
    // with three
    std::optional<uint32_t> PositionGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t components, uint32_t lr,
        // What the original function leaves on the stack
        uint32_t frameBytes)
    {
        uint32_t animation = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r5.u32, result = animation, bytes = components * 4;
        uint32_t keys = animation + 16 + bytes;
        const uint32_t to[2] = { ctx.r6.u32, ctx.r7.u32 }, from[2] = { animation + 4, animation + 28 + bytes };
        const uint64_t inner[3] = { ctx.r6.u64, ctx.r5.u64, ctx.r3.u64 };
        uint32_t frame = PushFrame(memory, ctx, 28, frameBytes);
        // Begin with the usual value
        for (uint32_t i = 0; i < bytes; i += 4)
            memory.Store32(out + i, memory.Load32(animation + 16 + i));
        // And add what the keys say
        if (memory.Load32(keys) != 0)
        {
            // What the original leaves on the stack before it calls the next function
            for (uint32_t i = 0; i < 3; i++)
                Store64(memory, frame - 32 + i * 8, inner[i]);
            memory.Store32(frame - 8, lr);
            memory.Store32(frame - 128, frame);
            // What do the keys say for this moment?
            std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame - 128, memory.Load32(keys + 4), time,
                (memory.Load32(animation) & 1) != 0, components);
            if (!value)
                return std::nullopt;
            result = value->result;
            double sums[3] = {};
            // Add it to what is there: first work out all of the sums, so that nothing is changed when one of them
            // isn't valid
            for (uint32_t i = 0; i < components && result != 0; i++)
            {
                memory.Store32(frame + 80 + i * 4, value->bits[i]);
                sums[i] = Single(double(memory.LoadFloat(out + i * 4)) + double(memory.LoadFloat(frame + 80 + i * 4)));
                if (std::isnan(sums[i]))
                    return std::nullopt;
            }
            for (uint32_t i = 0; i < components && result != 0; i++)
                memory.Store32(out + i * 4, SingleBits(sums[i]));
        }
        // Two more vectors that don't change, if somebody wants them
        for (uint32_t v = 0; v < 2; v++)
            for (uint32_t i = 0; i < 12 && to[v] != 0; i += 4)
                memory.Store32(to[v] + i, memory.Load32(from[v] + i));
        return result;
    }
}

// Gives where an element of the menu is at a time: its place, and what its animation adds.
//   In:  r3 animation {+0 flags, +16 place, +24 keys}; r4 time; r5 where to put x and y; r6 and r7 where to put two
//        more vectors, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(824E43E8, hud_animation_position_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return PositionGet(memory, ctx, base, 2, 0x824E4438, 128);
})

// Gives a value of three numbers of an element of the menu at a time (its size, for example): the usual one, and what
// its animation adds.
//   In:  r3 animation {+0 flags, +16 value, +28 keys}; r4 time; r5 where to put it; r6 and r7 where to put two more
//        vectors, or 0
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(824E4618, hud_animation_vector_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return PositionGet(memory, ctx, base, 3, 0x824E4670, 144);
})

// Notes for a group of squads, and for the groups in it, whether one of its squads has ever been there.
//   In:  r3 group {+4 first group in it, +8 first squad, +12 next group, +20 the note}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8254C4E0, squad_group_activity_update, {
    StoreOverlay memory(stores);
    const uint64_t saved[6] = { ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return GroupActivity(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0);
})

// Puts an entry into a list in which the more important ones come first.
//   In:  r3 entry {+0 how important, +300 what to call, +308 next}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8219E920, priority_list_insert, {
    StoreOverlay memory(stores);
    uint32_t entry = ctx.r3.u32, frame = PushFrame(memory, ctx, 27, 144), state = frame + 80, head = memory.Load32(kPriorityList);
    Store64(memory, state, 0);
    memory.Store32(state + 8, 0);
    // The list is empty, or it is more important than the first
    if (head == 0 || int32_t(memory.Load32(entry)) > int32_t(memory.Load32(head)))
    {
        memory.Store32(entry + 308, head);
        memory.Store32(kPriorityList, entry);
        return entry;
    }
    uint32_t previous = head, result = entry;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps == 0x10000)
            return std::nullopt;
        // Go on until one comes that is less important
        uint32_t current = memory.Load32(previous + 308);
        bool before = false;
        if (current != 0)
        {
            Store64(memory, frame - 8, current);
            before = GoesBefore(memory, state, entry, current);
            result = before ? 1 : 0;
        }
        if (current == 0)  // in this order: the entry may be the last one already
        {
            memory.Store32(previous + 308, entry);
            memory.Store32(entry + 308, 0);
            return result;
        }
        // Put it in between
        if (before)
        {
            memory.Store32(entry + 308, current);
            memory.Store32(previous + 308, entry);
            return result;
        }
        previous = current;
    }
})
