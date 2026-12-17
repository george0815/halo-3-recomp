// Writers around memset, sorting and marker points (docs/ROADMAP.md 6.4
// simulation; addresses 820B-822F): a script thread's stack allocation, a
// ring of frame blocks, a collision query's defaults, u32 quicksort, and
// vectors between points that may be relative to object markers,
// decompiled as H3_REPLACE_STORES (replace.h). memset (8258E5C0) is
// cseries/guest_memset.h; 820C51D0 (a marker point in world space) and
// 820CEBD8 store only to their output and stack, so they are called with
// outputs in a GuestFrame. Frames are recorded (cseries/call_frame.h).
// Float natives decline when the host is in flush mode and on NaN inputs.
// Reads that follow a store go through a StoreOverlay. Names are guesses
// ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/guest_memset.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820CEBD8);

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
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kForward = 0x8203AACC;  // lis -32252 (0x82040000) - 21816 + 4: (1, 0, 0)
    constexpr uint32_t kUp = 0x8203AAE4;       // + 28: (0, 0, 1)

    constexpr uint32_t kZeroVector = 0x8203AA90;  // - 21872
    // lis -32254 (0x82020000) + 9500: 0.0, + 8700 1.0, + 29988 from that a
    // vector; lis -32136 (0x82780000) + 13020: the default placement value;
    // lis -32141 (0x82730000) - 872 + 4: script order slots (12 bytes).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kDefaultVector = 0x82029720;
    constexpr uint32_t kDefaultPlacement = 0x827832DC;
    constexpr uint32_t kOrderSlots = 0x8272FC9C;

    // Stores smaller than a word into memory just zeroed as words: the
    // whole word again (GuestStores::Match pairs stores by address and size).
    void Merge16(StoreOverlay& memory, uint32_t address, uint16_t value)
    {
        uint32_t word = address & ~3u, shift = (address & 2) != 0 ? 0 : 16;
        memory.Store32(word, (memory.Load32(word) & ~(0xFFFFu << shift)) | uint32_t(value) << shift);
    }
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }

    // 820F6D30's stores.
    bool Record112Initialize(StoreOverlay& memory, uint32_t record)
    {
        if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 112))
            return false;
        for (uint32_t offset : { 4u, 8u, 28u, 32u, 96u, 100u })
            memory.Store32(record + offset, 0xFFFFFFFF);
        memory.Store32(record + 76, objects::FloatRegisterBits(memory.Load32(kRealOne)));
        memory.Store32(record + 80, objects::FloatRegisterBits(memory.Load32(kRealOne)));
        CopyWords(memory, record + 12, kDefaultVector);
        return true;
    }

    // 821CE2E8's stores.
    bool Record84Initialize(StoreOverlay& memory, uint32_t record)
    {
        if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 84))
            return false;
        for (uint32_t offset : { 4u, 8u, 12u, 52u, 56u })
            memory.Store32(record + offset, 0xFFFFFFFF);
        memory.Store32(record + 60, 0x00000C09);
        for (uint32_t offset : { 68u, 72u, 76u, 80u })
            memory.Store32(record + offset, objects::FloatRegisterBits(memory.Load32(kRealZero)));
        return true;
    }

    // a - b, each component rounded to single; false on NaN.
    bool Difference(StoreOverlay& memory, uint32_t out, uint32_t a, uint32_t b)
    {
        for (uint32_t i = 0; i < 12; i += 4)
        {
            double value = Single(double(memory.LoadFloat(a + i)) - double(memory.LoadFloat(b + i)));
            if (std::isnan(value))
                return false;
            memory.Store32(out + i, SingleBits(value));
        }
        return true;
    }

    // 820C51D0's point in world space, read back into words.
    struct Point
    {
        uint32_t words[3];
    };
    Point WorldPoint(PPCContext& ctx, uint8_t* base, uint32_t point)
    {
        GuestFrame buffer(ctx, base, 16);
        Call(ctx, base, sub_820C51D0, point, buffer.Address(0));
        return { { objects::Load32(buffer.Address(0)), objects::Load32(buffer.Address(4)), objects::Load32(buffer.Address(8)) } };
    }

    // 82104C08 called with the stack pointer sp: r28 .. r31 and LR saved, a
    // 128-byte frame; it recurses into the lower part and loops on the rest.
    bool Quicksort(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t values, int32_t low, int32_t high,
        uint64_t r6, uint32_t depth)
    {
        if (depth == 64 || high > 0x10000)
            return false;
        for (uint32_t i = 0; i < 4; i++)
            Store64(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 128, sp);
        auto at = [&](int32_t i) { return values + uint32_t(i) * 4; };
        for (;;)
        {
            int32_t left = low, right = high;
            uint32_t pivot = memory.Load32(at((low + high) >> 1));
            do
            {
                while (memory.Load32(at(left)) < pivot)
                    left++;
                while (pivot < memory.Load32(at(right)))
                    right--;
                if (right < left)
                    break;
                if (right != left)
                {
                    uint32_t a = memory.Load32(at(left)), b = memory.Load32(at(right));
                    memory.Store32(at(right), a);
                    memory.Store32(at(left), b);
                }
                right--;
                left++;
            } while (left <= right);
            if (low < right)
            {
                const uint64_t inner[4] = { r6, uint64_t(int64_t(high)), values, uint64_t(int64_t(left)) };
                if (!Quicksort(memory, sp - 128, 0x82104CD0, inner, values, low, right, r6, depth + 1))
                    return false;
            }
            if (left >= high)
                return true;
            low = left;
        }
    }
}

// script_thread_stack_allocate(r3 thread, r4 bytes, r5 alignment bits, r6
// optional out u16 offset) -> the block or 0: at the top (u16 +16 of the
// frame at s16 +16, +36) of the TLS 108 thread's (1316 bytes) 1280-byte
// stack; the padding and a small block's rest up to 4 bytes are zeroed.
// No room -> byte +29 gets 0x40, the offset -1. Saves r28-r31, a 128-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(8224D840, script_thread_stack_allocate, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 28, 128);
    uint32_t bytes = ctx.r4.u32, out = ctx.r6.u32, mask = objects::ShiftBit(ctx.r5.u32) - 1;
    uint32_t thread = memory.Load32(objects::TlsSlot(ctx, 108) + 68) + (ctx.r3.u32 & 0xFFFF) * 1316;
    uint32_t frameOffset = uint32_t(int32_t(int16_t(memory.Load16(thread + 16)))), frame = frameOffset + thread + 36;
    uint32_t used = uint32_t(int32_t(int16_t(memory.Load16(frame + 16)))), offset = used + frameOffset + 20;
    uint32_t top = offset + thread + 36, padding = ((top + mask) & ~mask) - top;
    offset += padding;
    uint32_t result = 0;
    if (offset + bytes > 1280)
    {
        memory.Store8(thread + 29, uint8_t(memory.Load8(thread + 29) | 0x40));
        offset = 0xFFFFFFFF;
    }
    else
    {
        result = offset + thread + 36;
        memory.Store16(frame + 16, uint16_t(used + padding + bytes));
        if (int32_t(padding) > 0 && !cseries::MemsetZero(memory, top, padding))
            return std::nullopt;
        if ((offset & 3) == 0 && bytes < 4)
            cseries::MemsetZero(memory, result + bytes, 4 - bytes);
    }
    if (out != 0)
        memory.Store16(out, uint16_t(offset));
    return result;
})

// frame_block_ring_advance(r3 ring {+0 two 8-byte {KB, address} entries,
// +20 index}) -> the new block: +24 = the current entry, the index moves
// to the other one, +28 = it, its block zeroed. LR, r30 / r31 and the
// 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(822F8BC0, frame_block_ring_advance, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t ring = ctx.r3.u32, index = memory.Load32(ring + 20);
    int32_t next = int32_t(index + 1) % 2;
    uint32_t entry = (uint32_t(next) << 3) + ring;
    memory.Store32(ring + 24, (index << 3) + ring);
    memory.Store32(ring + 28, entry);
    uint32_t block = memory.Load32(entry + 4);
    if (!cseries::MemsetZero(memory, block, memory.Load32(entry) << 10, 0x80000))
        return std::nullopt;
    memory.Store32(ring + 20, uint32_t(next));
    return block;
})

// record_48_initialize(r3 record) -> r3: zeroed, +0 = 138, +4 = 12, +24 =
// (1, 0, 0), +36 = (0, 0, 1). LR, r31 and the 96-byte frame recorded
// (name unconfirmed).
H3_REPLACE_STORES(820D3650, record_48_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    uint32_t record = ctx.r3.u32;
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 48))
        return std::nullopt;
    memory.Store32(record, 138);
    memory.Store32(record + 4, 12);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        memory.Store32(record + 24 + i, memory.Load32(kForward + i));
        memory.Store32(record + 36 + i, memory.Load32(kUp + i));
    }
    return record;
})

// point_to_marker_point_vector(r3 from, r4 point {+0 xyz, u16 +12 marker},
// r5 out) -> the point's world position (frame +80 or the point itself):
// out = it - from. LR, r30 / r31 and the 128-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(820B8188, point_to_marker_point_vector, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 30, 128);
    if (memory.Load16(point + 12) != 0xFFFF)
    {
        Point world = WorldPoint(ctx, base, point);
        point = frame + 80;
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(point + i * 4, world.words[i]);
    }
    if (!Difference(memory, out, point, from))
        return std::nullopt;
    return point;
})

// marker_points_vector(r3 from, r4 to, r5 out): out = to - from, both
// points as above. With the same marker the difference is taken in its
// space and turned (sub_820CEBD8). LR, r30 / r31 and the 144-byte frame
// recorded. Result: as the original leaves r3 (name unconfirmed).
H3_REPLACE_STORES(820C4E80, marker_points_vector, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 30, 144);
    uint16_t marker = memory.Load16(from + 12);
    if (marker == memory.Load16(to + 12))
    {
        if (!Difference(memory, out, to, from))
            return std::nullopt;
        if (marker == 0xFFFF)
            return 0xFFFF;
        GuestFrame buffer(ctx, base, 16);
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(out + i);
        uint32_t result = Call(ctx, base, sub_820CEBD8, uint32_t(marker), buffer.Address(0), buffer.Address(0));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, objects::Load32(buffer.Address(i)));
        return result;
    }
    for (uint32_t i = 0; i < 2; i++)
    {
        Point world = WorldPoint(ctx, base, i == 0 ? from : to);
        for (uint32_t j = 0; j < 3; j++)
            memory.Store32(frame + 80 + i * 16 + j * 4, world.words[j]);
    }
    if (!Difference(memory, out, frame + 96, frame + 80))
        return std::nullopt;
    return frame + 96;
})

// actor_look_point_get(r3 actor, r4 out) -> out, or r3 as it came: the
// point at actor +1856 in world space while byte +1836 is set and u16
// +1828 is 1 (a tail call of sub_820C51D0), else the head +856 (name
// unconfirmed).
H3_REPLACE_STORES(8211E1F8, actor_look_point_get, {
    StoreOverlay memory(stores);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t out = ctx.r4.u32, index = ctx.r3.u32;
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
    {
        Point world = WorldPoint(ctx, base, actor + 1856);
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + i * 4, world.words[i]);
        return out;
    }
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, memory.Load32(actor + 856 + i));
    return index;
})

// words_quicksort(r3 u32 values, r4 low, r5 high, r6 unused) -> r3: sorted
// up, in place (name unconfirmed).
H3_REPLACE_STORES(82104C08, words_quicksort, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!Quicksort(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.s32, ctx.r5.s32, ctx.r6.u64, 0))
        return std::nullopt;
    return ctx.r3.u32;
})

// record_112_initialize(r3 record) -> r3: zeroed; +4, +8, +28, +96, +100 =
// NONE, u16 +32 / +34 = 0xFFFF, +76 / +80 = 1.0, +12 a default vector. LR,
// r31 and the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820F6D30, record_112_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    if (!Record112Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// record_112_set(r3 record, r4, r5, r6, r7, r8 optional two u16, r9 kind)
// -> record: record_112_initialize, then +4, +44, +40, +108 = r4 .. r7, +0
// = 4 for kind 1, +100 the two. Saves r25-r31, a 144-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(82234120, record_112_set, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, pair = ctx.r8.u32, frame = PushFrame(memory, ctx, 25, 144);
    memory.Store32(frame - 8, 0x8223414C);
    Store64(memory, frame - 16, ctx.r3.u64);
    memory.Store32(frame - 96, frame);
    if (!Record112Initialize(memory, record))
        return std::nullopt;
    memory.Store32(record + 4, ctx.r4.u32);
    memory.Store32(record + 44, ctx.r5.u32);
    memory.Store32(record + 40, ctx.r6.u32);
    memory.Store32(record + 108, ctx.r7.u32);
    memory.Store32(record + 0, ctx.r9.u32 == 1 ? 4 : 0);
    if (pair != 0)
        memory.Store32(record + 100, uint32_t(memory.Load16(pair)) << 16 | memory.Load16(pair + 2));
    return record;
})

// object_placement_148_initialize(r3 record, r4 definition) -> r3: zeroed;
// +0 = the definition, +8 a default vector, +20, +24, +32, +120, +144 =
// NONE, +84 / +88 / +92 = 1.0, u16 +128 the default placement value, +130
// = 0xFFFF. LR, r30 / r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(820F4318, object_placement_148_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t record = ctx.r3.u32, definition = ctx.r4.u32;
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 148))
        return std::nullopt;
    memory.Store32(record, definition);
    for (uint32_t offset : { 20u, 24u, 32u, 120u, 144u })
        memory.Store32(record + offset, 0xFFFFFFFF);
    for (uint32_t offset : { 84u, 88u, 92u })
        memory.Store32(record + offset, objects::FloatRegisterBits(memory.Load32(kRealOne)));
    CopyWords(memory, record + 8, kDefaultVector);
    memory.Store32(record + 128, uint32_t(memory.Load16(kDefaultPlacement)) << 16 | 0xFFFF);
    return record;
})

// record_84_initialize(r3 record) -> r3: zeroed; +4, +8, +12, +52 = NONE,
// u16 +56 and bytes +58 / +59 = NONE, byte +62 = 12, +63 = 9. LR, r31 and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(821CE2E8, record_84_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    if (!Record84Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// record_84_construct(r3 record) -> r3: record_84_initialize (what it
// stores before that call is all overwritten by it). LR, r31 and both
// 96-byte frames recorded (name unconfirmed).
H3_REPLACE_STORES(821CE398, record_84_construct, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 31, 96);
    memory.Store32(frame - 8, 0x821CE410);
    Store64(memory, frame - 16, ctx.r3.u64);
    memory.Store32(frame - 96, frame);
    if (!Record84Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// record_140_initialize(r3 record) -> r3: zeroed; u16 +0 = 6, +8 = 4, +102
// = 4, +16, +20, +56, +60, +124 = NONE, +108 the zero vector. LR, r31 and
// the 96-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(820C8040, record_140_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    uint32_t record = ctx.r3.u32;
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 140))
        return std::nullopt;
    for (uint32_t offset : { 16u, 20u, 56u, 60u, 124u })
        memory.Store32(record + offset, 0xFFFFFFFF);
    memory.Store32(record + 64, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store32(record + 68, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    Merge16(memory, record + 8, 4);
    Merge16(memory, record + 102, 4);
    CopyWords(memory, record + 108, kZeroVector);
    Merge16(memory, record + 0, 6);
    return record;
})

// command_script_order_begin(r3 script, r4 s16 order, r5 bool) -> the
// order's 44-byte slot (script +36, TLS 148) or 0 for an order outside 0
// to 28: zeroed, byte +0 = the order, +1 = 1 (3 with r5), u16 +2 = 0xFFFF.
// Saves r29-r31, a 112-byte frame (name unconfirmed).
H3_REPLACE_STORES(824FBA58, command_script_order_begin, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    int32_t order = int16_t(uint16_t(ctx.r4.u32));
    if (order < 0 || order >= 29)
        return 0;
    uint32_t script = memory.Load32(objects::TlsSlot(ctx, tls::kCommandScripts) + 68) + (ctx.r3.u32 & 0xFFFF) * 392;
    uint32_t slot = script + memory.Load32(kOrderSlots + uint32_t(order) * 12) * 44 + 36;
    if ((slot & 3) != 0 || !cseries::MemsetZero(memory, slot, 44))
        return std::nullopt;
    memory.Store32(slot, uint32_t(order) << 24 | ((ctx.r5.u32 & 0xFF) != 0 ? 0x30000u : 0x10000u) | 0xFFFF);
    return slot;
})
