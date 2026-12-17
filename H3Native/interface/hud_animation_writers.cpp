// HUD animation keys, squad group activity and a priority list (docs/
// ROADMAP.md 6.4 simulation / 6.6 interface; addresses 8219-8254),
// decompiled as H3_REPLACE_STORES (replace.h). The cosine (sub_82081428,
// hooked) is called (guest_call.h); the other callees are inlined with
// their frames, the recursion of 8254C4E0 too (cseries/call_frame.h).
// Float natives decline when the host is in flush mode and on NaN inputs.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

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
    // lis -32254 (0x82020000) + 11712: 0.5, - 3012 1.0, + 8512; lis -32256
    // + 3208: a double.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kHalfTurn = 0x82024F00;
    constexpr uint32_t kDoubleOne = 0x82000C88;
    // lis -32131 (0x827D0000) - 240 + 7808; lis -32225 (0x821F0000) - 3848:
    // the callback that marks a drawn-in-order entry.
    constexpr uint32_t kPriorityList = 0x827D1D90;
    constexpr uint32_t kOrderedCallback = 0x821EF0F8;

    struct KeyValue
    {
        uint32_t result;  // r3
        uint32_t bits[3];
    };

    // The value at a time of 824E42A0's keys (two reals) or 824E44B8's
    // (three), its frame's conversions recorded at frame. nullopt: decline.
    std::optional<KeyValue> KeyEvaluate(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t frame, uint32_t keys,
        uint32_t time, bool smooth, uint32_t components = 2)
    {
        uint32_t stride = 4 + components * 4;
        auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
        int32_t count = int32_t(memory.Load32(keys)), i = 0;
        uint32_t key = memory.Load32(keys + 4);
        if (count > 0x10000)
            return std::nullopt;
        while (i < count && memory.Load32(key + uint32_t(i) * stride) < time)
            i++;
        if (i <= 0 || i == count)
            return KeyValue{ 0, {} };
        key += uint32_t(i) * stride;
        uint32_t before = memory.Load32(key - stride), span = memory.Load32(key) - before;
        if (int32_t(span) <= 1)
            return KeyValue{ 1, { memory.Load32(key + 4), memory.Load32(key + 8), components > 2 ? memory.Load32(key + 12) : 0 } };
        uint32_t passed = time - before;
        Store64(memory, frame + 80, span);
        Store64(memory, frame + 88, passed);
        double part = Single(Single(double(passed)) / Single(double(span)));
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
            double from = real(key - stride + 4 + c * 4), at = Single(Single(real(key + 4 + c * 4) - from) * part + from);
            if (std::isnan(at))
                return std::nullopt;
            value.bits[c] = SingleBits(at);
        }
        return value;
    }

    // 821ED990: whether the new entry goes before the current one: the
    // higher priority, then an ordered entry before others, then, between
    // two ordered ones, the order relative to the first seen (state).
    bool GoesBefore(StoreOverlay& memory, uint32_t state, uint32_t entry, uint32_t current)
    {
        int32_t a = int32_t(memory.Load32(entry)), b = int32_t(memory.Load32(current));
        bool entryOrdered = memory.Load32(entry + 300) == kOrderedCallback, ordered = memory.Load32(current + 300) == kOrderedCallback;
        bool before = false;
        if (a != b)
            before = a > b;
        else if (entryOrdered && !ordered)
            before = true;
        else if (entryOrdered && memory.Load8(state + 8) != 0)
        {
            uint32_t first = memory.Load32(state), second = memory.Load32(state + 4);
            uint32_t x = memory.Load32(entry + 8) - first, y = memory.Load32(current + 8) - first;
            before = x != y ? x < y : memory.Load32(entry + 20) - second < memory.Load32(current + 20) - second;
        }
        if (ordered)
        {
            uint32_t second = memory.Load32(current + 20);
            memory.Store32(state, memory.Load32(current + 8));
            memory.Store32(state + 4, second);
            memory.Store32(state + 8, 0x01000000 | (memory.Load32(state + 8) & 0xFFFFFF));
        }
        return before;
    }

    // 8254C4E0 called with the stack pointer sp: r26 .. r31 and LR saved, a
    // 144-byte frame. Returns the r3 it leaves (the last group reached).
    std::optional<uint32_t> GroupActivity(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[6],
        uint32_t group, uint32_t depth)
    {
        if (depth == 32)
            return std::nullopt;
        for (uint32_t i = 0; i < 6; i++)
            Store64(memory, sp - 56 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 144, sp);
        uint32_t groups = memory.Load32(objects::TlsSlot(ctx, tls::kSquadGroups) + 68), offset = (group & 0xFFFF) * 36;
        uint32_t element = groups + offset, active = 0, result = group, steps = 0;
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
        uint32_t squads = memory.Load32(objects::TlsSlot(ctx, tls::kSquads) + 68);
        for (int32_t squad = int32_t(memory.Load32(element + 8)); squad != -1;)
        {
            if (++steps > 0x2000)
                return std::nullopt;
            uint32_t at = squads + (uint32_t(squad) & 0xFFFF) * 176;
            squad = int16_t(memory.Load16(at + 120));
            active = ((memory.Load16(at + 2) >> 7) & 1) | (active & 0xFF);
        }
        if ((active & 0xFF) != 0 && memory.Load8(element + 20) == 0)
            memory.Store8(element + 20, 1);
        return result;
    }
}

// hud_animation_key_evaluate(r3 keys {count, 12-byte {time, x, y}}, r4
// time, r5 bool smooth, r6 out xy) -> bool: the pair at that time, between
// two keys straight or along a cosine; 0 before the first or past the
// last. Saves r29-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(824E42A0, hud_animation_key_evaluate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r6.u32;
    bool smooth = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame, keys, time, smooth);
    if (!value)
        return std::nullopt;
    if (value->result != 0)
        for (uint32_t i = 0; i < 2; i++)
            memory.Store32(out + i * 4, value->bits[i]);
    return value->result;
})

// hud_animation_vector_key_evaluate(r3 keys {count, 16-byte {time, x, y,
// z}}, r4 time, r5 bool smooth, r6 out xyz) -> bool: the same with three
// reals (name unconfirmed).
H3_REPLACE_STORES(824E44B8, hud_animation_vector_key_evaluate, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t keys = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r6.u32;
    bool smooth = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame, keys, time, smooth, 3);
    if (!value)
        return std::nullopt;
    if (value->result != 0)
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + i * 4, value->bits[i]);
    return value->result;
})

namespace
{
    // 824E43E8 (two reals, keys' count at +24, +36 the second vector, a
    // 128-byte frame) and 824E4618 (three, +28, +40, 144 bytes): the base
    // at +16 plus the keys' value (their count's next word), the vectors.
    std::optional<uint32_t> PositionGet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t components, uint32_t lr,
        uint32_t frameBytes)
    {
        uint32_t animation = ctx.r3.u32, time = ctx.r4.u32, out = ctx.r5.u32, result = animation, bytes = components * 4;
        uint32_t keys = animation + 16 + bytes;
        const uint32_t to[2] = { ctx.r6.u32, ctx.r7.u32 }, from[2] = { animation + 4, animation + 28 + bytes };
        const uint64_t inner[3] = { ctx.r6.u64, ctx.r5.u64, ctx.r3.u64 };
        uint32_t frame = PushFrame(memory, ctx, 28, frameBytes);
        for (uint32_t i = 0; i < bytes; i += 4)
            memory.Store32(out + i, memory.Load32(animation + 16 + i));
        if (memory.Load32(keys) != 0)
        {
            for (uint32_t i = 0; i < 3; i++)
                Store64(memory, frame - 32 + i * 8, inner[i]);
            memory.Store32(frame - 8, lr);
            memory.Store32(frame - 128, frame);
            std::optional<KeyValue> value = KeyEvaluate(memory, ctx, base, frame - 128, memory.Load32(keys + 4), time,
                (memory.Load32(animation) & 1) != 0, components);
            if (!value)
                return std::nullopt;
            result = value->result;
            double sums[3] = {};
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
        for (uint32_t v = 0; v < 2; v++)
            for (uint32_t i = 0; i < 12 && to[v] != 0; i += 4)
                memory.Store32(to[v] + i, memory.Load32(from[v] + i));
        return result;
    }
}

// hud_animation_position_get(r3 animation, r4 time, r5 out xy, r6 / r7
// optional out vectors) -> the key's result, r3 as it came without keys
// (+24): +16 plus the keys' (+28) value; the vectors +4 and +36. Saves
// r28-r31, a 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(824E43E8, hud_animation_position_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return PositionGet(memory, ctx, base, 2, 0x824E4438, 128);
})

// hud_animation_vector_get(r3 animation, r4 time, r5 out xyz, r6 / r7
// optional out vectors) -> as above with three reals: keys at +28, the
// second vector +40, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(824E4618, hud_animation_vector_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return PositionGet(memory, ctx, base, 3, 0x824E4670, 144);
})

// squad_group_activity_update(r3 group) -> the r3 the last call leaves:
// byte +20 of the group (TLS 324, 36 bytes) and, first, of its children
// (+4, next +12) = 1 when one of their squads (+8, TLS 132, next s16 +120)
// has u16 +2 bit 7; never cleared here (name unconfirmed).
H3_REPLACE_STORES(8254C4E0, squad_group_activity_update, {
    StoreOverlay memory(stores);
    const uint64_t saved[6] = { ctx.r26.u64, ctx.r27.u64, ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return GroupActivity(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, 0);
})

// priority_list_insert(r3 entry {+0 priority, +300 callback, +308 next})
// -> r3 as it came, or the last comparison's bool: into the list at
// 0x827D1D90, highest first (821ED990, inlined: std r31 -8). Saves r27-r31,
// a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(8219E920, priority_list_insert, {
    StoreOverlay memory(stores);
    uint32_t entry = ctx.r3.u32, frame = PushFrame(memory, ctx, 27, 144), state = frame + 80, head = memory.Load32(kPriorityList);
    Store64(memory, state, 0);
    memory.Store32(state + 8, 0);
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
        if (before)
        {
            memory.Store32(entry + 308, current);
            memory.Store32(previous + 308, entry);
            return result;
        }
        previous = current;
    }
})
