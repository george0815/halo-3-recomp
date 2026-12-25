// Functions that fill in a record before it is used (first all 0, then what isn't 0), take memory for scripts, sort numbers,
// and work out the vector between two points of the AI.
//
// A point of the AI can belong to something that moves (a ship): +12 says to what, and the point is then as seen from it.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original also leaves its
// registers on the stack (PushFrame); so do we.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/guest_memset.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820CEBD8);  // reference_frame_vector_to_world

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

    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kUp = 0x8203AAE4;  // (0, 0, 1): up

    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kDefaultVector = 0x82029720;  // what these three words are when there is nothing
    constexpr uint32_t kDefaultPlacement = 0x827832DC;  // what is taken when there is none
    constexpr uint32_t kOrderSlots = 0x8272FC9C;  // which place in a script each kind of order uses, 12 bytes for each

    // Stores smaller than a word into memory just zeroed as words: the whole word again (GuestStores::Match pairs
    // stores by address and size).
    void Merge16(StoreOverlay& memory, uint32_t address, uint16_t value)
    {
        // Which half of the word is it? Put the new half in, and keep the other
        uint32_t word = address & ~3u, shift = (address & 2) != 0 ? 0 : 16;
        memory.Store32(word, (memory.Load32(word) & ~(0xFFFFu << shift)) | uint32_t(value) << shift);
    }
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }

    // Fills in the first kind of record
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

    // Fills in the second kind of record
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

    // From b to a: the difference in x, y and z. False when a number isn't one (NaN)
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

    // Where a point is in the level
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

    // Sorts numbers (quicksort): it takes one, puts the smaller ones before it and the larger ones behind it, and
    // then does the same with both parts. The original calls itself for the first part, and leaves some registers on
    // the stack; so do we
    bool Quicksort(StoreOverlay& memory, uint32_t sp, uint32_t lr, const uint64_t saved[4], uint32_t values, int32_t low, int32_t high,
        uint64_t r6, uint32_t depth)
    {
        // Can't be right: let the original function handle it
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
            // Take the number in the middle. All smaller ones go to its left, all larger ones to its right
            uint32_t pivot = memory.Load32(at((low + high) >> 1));
            do
            {
                // From both ends, look for two that are on the wrong side, and let them change places
                // One that is too large on the left, and one that is too small on the right
                while (memory.Load32(at(left)) < pivot)
                    left++;
                while (pivot < memory.Load32(at(right)))
                    right--;
                // They have met: this part is done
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
            // Then sort the left part the same way (the function calls itself)...
            if (low < right)
            {
                const uint64_t inner[4] = { r6, uint64_t(int64_t(high)), values, uint64_t(int64_t(left)) };
                if (!Quicksort(memory, sp - 128, 0x82104CD0, inner, values, low, right, r6, depth + 1))
                    return false;
            }
            if (left >= high)
                return true;
            // ... and go on with the right part
            low = left;
        }
    }
}

// Takes memory on a script's own stack, for a function's values.
//   In:  r3 the script's thread; r4 how many bytes; r5 how it has to be aligned (2 means to 4 bytes); r6 where to put
//        its place, counted from the thread's start, or 0
//   Out: r3 = its address, or 0 when the stack is full
// (name unconfirmed)
H3_REPLACE_STORES(8224D840, script_thread_stack_allocate, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 28, 128);
    uint32_t bytes = ctx.r4.u32, out = ctx.r6.u32, mask = objects::ShiftBit(ctx.r5.u32) - 1;
    uint32_t thread = memory.Load32(objects::TlsSlot(ctx, 108) + 68) + (ctx.r3.u32 & 0xFFFF) * 1316;
    // The last frame on the stack, and how much of it is used
    uint32_t frameOffset = uint32_t(int32_t(int16_t(memory.Load16(thread + 16)))), frame = frameOffset + thread + 36;
    uint32_t used = uint32_t(int32_t(int16_t(memory.Load16(frame + 16)))), offset = used + frameOffset + 20;
    // Skip some bytes so that the address can be divided by the alignment
    uint32_t top = offset + thread + 36, padding = ((top + mask) & ~mask) - top;
    offset += padding;
    uint32_t result = 0;
    // A script has 1280 bytes. Remember that it wasn't enough
    if (offset + bytes > 1280)
    {
        memory.Store8(thread + 29, uint8_t(memory.Load8(thread + 29) | 0x40));
        offset = 0xFFFFFFFF;
    }
    else
    {
        result = offset + thread + 36;
        // Now that much more is used. Empty what was skipped, and the rest of the last word
        memory.Store16(frame + 16, uint16_t(used + padding + bytes));
        if (int32_t(padding) > 0 && !cseries::MemsetZero(memory, top, padding))
            return std::nullopt;
        if ((offset & 3) == 0 && bytes < 4)
            cseries::MemsetZero(memory, result + bytes, 4 - bytes);
    }
    // The caller may want the place as a number
    if (out != 0)
        memory.Store16(out, uint16_t(offset));
    return result;
})

// Changes over to the other one of two blocks of memory: each frame uses one while the GPU still reads the one
// before.
//   In:  r3 {+0 two blocks: size in KB and address, +20 which one is in use, +24 the last, +28 the present one}
//   Out: r3 = the new block's address
// (name unconfirmed)
H3_REPLACE_STORES(822F8BC0, frame_block_ring_advance, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t ring = ctx.r3.u32, index = memory.Load32(ring + 20);
    // 0 becomes 1, and 1 becomes 0
    int32_t next = int32_t(index + 1) % 2;
    // 8 bytes for each: << 3 multiplies by 8
    uint32_t entry = (uint32_t(next) << 3) + ring;
    memory.Store32(ring + 24, (index << 3) + ring);
    memory.Store32(ring + 28, entry);
    // Empty it. << 10 makes bytes out of KB
    uint32_t block = memory.Load32(entry + 4);
    if (!cseries::MemsetZero(memory, block, memory.Load32(entry) << 10, 0x80000))
        return std::nullopt;
    memory.Store32(ring + 20, uint32_t(next));
    return block;
})

// Fills in a record of 48 bytes: how an actor or unit is to move, with the usual directions.
//   In:  r3 record
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(820D3650, movement_order_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    uint32_t record = ctx.r3.u32;
    // All 0 first
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 48))
        return std::nullopt;
    // The names of what it does at first: it stands ("idle") in the way for fights ("combat")
    memory.Store32(record, names::kCombat);
    memory.Store32(record + 4, names::kIdle);
    // Forward is (1, 0, 0), up is (0, 0, 1)
    for (uint32_t i = 0; i < 12; i += 4)
    {
        memory.Store32(record + 24 + i, memory.Load32(kForward + i));
        memory.Store32(record + 36 + i, memory.Load32(kUp + i));
    }
    return record;
})

// Gives the vector from a plain position to a point of the AI.
//   In:  r3 from; r4 to {position, +12 what it moves along with, or NONE}; r5 where to put it
//   Out: r3 = address of the second point
// (name unconfirmed)
H3_REPLACE_STORES(820B8188, point_to_marker_point_vector, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 30, 128);
    // Work out where it is now; the original leaves this on the stack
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

// Gives the vector between two points of the AI.
//   In:  r3 from; r4 to; r5 where to put it
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820C4E80, marker_points_vector, {
    // This version only knows the maths with very small numbers kept: let the original function handle the other
    // case
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t from = ctx.r3.u32, to = ctx.r4.u32, out = ctx.r5.u32, frame = PushFrame(memory, ctx, 30, 144);
    uint16_t marker = memory.Load16(from + 12);
    // Both move along with the same thing: take the difference as seen from it, and turn it into the world
    if (marker == memory.Load16(to + 12))
    {
        if (!Difference(memory, out, to, from))
            return std::nullopt;
        if (marker == 0xFFFF)
            return 0xFFFF;
        // The function that turns it works in a buffer of our own
        GuestFrame buffer(ctx, base, 16);
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(out + i);
        uint32_t result = Call(ctx, base, sub_820CEBD8, uint32_t(marker), buffer.Address(0), buffer.Address(0));
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, objects::Load32(buffer.Address(i)));
        return result;
    }
    // Otherwise work out where both are now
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

// Gives where an actor wants to go: the end of its way while it has one, otherwise where it is itself.
//   In:  r3 actor {+856 its head, +1828 kind of path, +1836 whether it has one, +1856 where that ends}; r4 where to
//        put it
//   Out: r3 is r4, or r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8211E1F8, actor_look_point_get, {
    StoreOverlay memory(stores);
    // Where its data is: 2700 bytes for each
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + 68) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t out = ctx.r4.u32, index = ctx.r3.u32;
    // It has a way to go: give where that ends. That point may be on something that moves, so work out where it is
    // now
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
    {
        Point world = WorldPoint(ctx, base, actor + 1856);
        for (uint32_t i = 0; i < 3; i++)
            memory.Store32(out + i * 4, world.words[i]);
        return out;
    }
    // It has none: give where its head is
    for (uint32_t i = 0; i < 12; i += 4)
        memory.Store32(out + i, memory.Load32(actor + 856 + i));
    return index;
})

// Sorts numbers, the smallest first. See Quicksort above.
//   In:  r3 numbers (32 bits each); r4 the first one to sort, r5 the last one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82104C08, words_quicksort, {
    StoreOverlay memory(stores);
    // The original leaves these registers on the stack
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    if (!Quicksort(memory, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.s32, ctx.r5.s32, ctx.r6.u64, 0))
        return std::nullopt;
    return ctx.r3.u32;
})

// Fills in a record of 112 bytes that says how to start an effect.
//   In:  r3 record
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(820F6D30, effect_new_data_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    // All 0; NONE for what it belongs to; both scales 1. See above
    if (!Record112Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// Fills in such a record with what the caller knows.
//   In:  r3 record; r4 to r7 four values; r8 two more, or 0; r9 kind
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(82234120, record_112_set, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, pair = ctx.r8.u32, frame = PushFrame(memory, ctx, 25, 144);
    // The original leaves these on the stack, from the function it calls
    memory.Store32(frame - 8, 0x8223414C);
    Store64(memory, frame - 16, ctx.r3.u64);
    memory.Store32(frame - 96, frame);
    // Start with an empty record, then fill in what the caller has given
    if (!Record112Initialize(memory, record))
        return std::nullopt;
    memory.Store32(record + 4, ctx.r4.u32);
    memory.Store32(record + 44, ctx.r5.u32);
    memory.Store32(record + 40, ctx.r6.u32);
    memory.Store32(record + 108, ctx.r7.u32);
    memory.Store32(record + 0, ctx.r9.u32 == 1 ? 4 : 0);
    // Two halves of 16 bits make one word
    if (pair != 0)
        memory.Store32(record + 100, uint32_t(memory.Load16(pair)) << 16 | memory.Load16(pair + 2));
    return record;
})

// Fills in the record that says how to make a new object.
//   In:  r3 record (148 bytes); r4 the object's definition
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(820F4318, object_placement_data_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t record = ctx.r3.u32, definition = ctx.r4.u32;
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 148))
        return std::nullopt;
    memory.Store32(record, definition);
    // NONE: it belongs to nobody yet
    for (uint32_t offset : { 20u, 24u, 32u, 120u, 144u })
        memory.Store32(record + offset, 0xFFFFFFFF);
    // Its scale (or colour): 1
    for (uint32_t offset : { 84u, 88u, 92u })
        memory.Store32(record + offset, objects::FloatRegisterBits(memory.Load32(kRealOne)));
    CopyWords(memory, record + 8, kDefaultVector);
    // Two halves of 16 bits make one word
    memory.Store32(record + 128, uint32_t(memory.Load16(kDefaultPlacement)) << 16 | 0xFFFF);
    return record;
})

// Fills in a record of 84 bytes about a weapon or player.
//   In:  r3 record
//   Out: r3 = record
// (name unconfirmed; we don't know yet what the record is for)
H3_REPLACE_STORES(821CE2E8, record_84_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    if (!Record84Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// The same, as the C++ constructor of the record.
//   In:  r3 record
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(821CE398, record_84_construct, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 31, 96);
    // The original leaves these on the stack, from the function it calls
    memory.Store32(frame - 8, 0x821CE410);
    Store64(memory, frame - 16, ctx.r3.u64);
    memory.Store32(frame - 96, frame);
    if (!Record84Initialize(memory, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

// Fills in the record that says what does damage, how much, and to whom.
//   In:  r3 record (140 bytes)
//   Out: r3 = record
// (name unconfirmed)
H3_REPLACE_STORES(820C8040, damage_data_initialize, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 31, 96);
    uint32_t record = ctx.r3.u32;
    if ((record & 3) != 0 || !cseries::MemsetZero(memory, record, 140))
        return std::nullopt;
    // NONE: nobody yet
    for (uint32_t offset : { 16u, 20u, 56u, 60u, 124u })
        memory.Store32(record + offset, 0xFFFFFFFF);
    memory.Store32(record + 64, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store32(record + 68, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    // 4 is "no particular one" for these two
    Merge16(memory, record + 8, 4);
    Merge16(memory, record + 102, 4);
    CopyWords(memory, record + 108, kZeroVector);
    Merge16(memory, record + 0, 6);
    return record;
})

// Prepares the place for an order in a script that commands an actor ("go there", "shoot at that").
//   In:  r3 script; r4 which kind of order, 0 to 28; r5 1 for one that has to be finished before the next
//   Out: r3 = its address, or 0 when there is no such kind
// (name unconfirmed)
H3_REPLACE_STORES(824FBA58, command_script_order_begin, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    int32_t order = int16_t(uint16_t(ctx.r4.u32));
    if (order < 0 || order >= 29)
        return 0;
    uint32_t script = memory.Load32(objects::TlsSlot(ctx, tls::kCommandScripts) + 68) + (ctx.r3.u32 & 0xFFFF) * 392;
    // A table says which of the script's places (44 bytes each) this kind of order uses
    uint32_t slot = script + memory.Load32(kOrderSlots + uint32_t(order) * 12) * 44 + 36;
    if ((slot & 3) != 0 || !cseries::MemsetZero(memory, slot, 44))
        return std::nullopt;
    // Four values in one word: kind, 1 or 3, and NONE
    memory.Store32(slot, uint32_t(order) << 24 | ((ctx.r5.u32 & 0xFF) != 0 ? 0x30000u : 0x10000u) | 0xFFFF);
    return slot;
})
